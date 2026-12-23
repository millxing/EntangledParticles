#include "plugin.hpp"
#include "EpUi.hpp"
#include "ScoreFacts.hpp"
#include "ScoreMidi.hpp"
#include "ScoreMidiIn.hpp"
#include <patch.hpp>
#include <osdialog.h>

#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>

// Songz: plays the arrangement of a song from a text file.
// (The name of the module was Score. The files and the code keep that name. The slug is Songz.)
//
// The file has the same name as the patch, with the extension .score, in the same folder
// (MySong.vcv -> MySong.score). The module reads the file again each time it changes.
// The text of the last good file is saved in the patch, so the patch also plays without the file.
// The language is in docs/SONGZ.md, and the reader is in ScoreCore.hpp.
//
// CLK is a steady clock (the score says how many pulses for each beat). RST goes to the start.
// The first clock pulse after a reset is the start of the song.
// With no cable in CLK, the module makes the clock from the `tempo` line of the score ("own clock"):
// Play starts and stops the song, and a section can have its own tempo.
// Outputs 1 to 48 belong to the lanes of the score. SLOT is the voltage for the SLOT input of
// each Hosking Snap. CLK passes the clock only while the song plays, so the sequencers that
// get this clock stop at the end. RST resets them on a rewind or a manual jump.
// RUN is high while the song plays. END gives one trigger at the end.
//
// The module does not save its position: the patch data changes only when the score changes.
// (RackMCP refuses an edit when the patch data changed after its last look.)
// The start bar, the loop, the mutes, the solos and Play are for listening. They are not saved,
// so a patch that you load always plays the full song, and it does not start by itself.
// The seed shifts and the lane view are settings: they are saved.

static const int SCORE_FILES = 8;
static const int SCORE_SEED_SHIFT_MAX = 99;

struct ScoreModule : EpDisplayModule {
	enum ParamId {
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT,
		RESET_INPUT,
		INPUTS_LEN
	};
	// Outputs 25 to 48 came later. Their ports are after END, so that the cables and the RackMCP
	// numbers of the old patches stay correct. Use laneOutput() for the port of an output.
	enum OutputId {
		LANE_OUTPUT,
		SLOT_OUTPUT = LANE_OUTPUT + score::OLD_OUTPUTS,
		CLOCK_OUTPUT,
		RUN_OUTPUT,
		END_OUTPUT,
		MORE_LANE_OUTPUT,
		RESET_OUTPUT = MORE_LANE_OUTPUT + score::OUTPUTS - score::OLD_OUTPUTS,
		OUTPUTS_LEN
	};
	// The port of lane output `j` (0-based), and the opposite (-1 = not a lane output).
	static int laneOutput(int j) {
		return score::rackPort(j);
	}
	static int laneOfPort(int port) {
		if (port < SLOT_OUTPUT)
			return port;
		return port >= MORE_LANE_OUTPUT && port < RESET_OUTPUT ? port - MORE_LANE_OUTPUT + score::OLD_OUTPUTS : -1;
	}
	enum LightId {
		LIGHTS_LEN
	};
	// What the display shows.
	enum Show {
		SHOW_ARMED,   // waits for the first clock pulse
		SHOW_PLAY,
		SHOW_PAUSED,  // the clock stopped
		SHOW_ENDED
	};
	enum Status {
		STATUS_NONE,   // no score
		STATUS_OK,
		STATUS_ERROR   // the file has an error. The last good score plays, if there is one.
	};

	// Name of an output in the tooltip: the lane of the score that uses it.
	struct LaneOutputInfo : PortInfo {
		std::string getName() override {
			ScoreModule* m = static_cast<ScoreModule*>(module);
			const int j = laneOfPort(portId);
			std::string name = string::f("Out %d", j + 1);
			std::shared_ptr<const score::Score> s = m ? m->view() : nullptr;
			if (!s || j < 0)
				return name;
			const score::Jack& jack = s->jacks[j];
			if (jack.role == score::ROLE_NONE)
				return name + ": not in use";
			return name + ": " + s->lanes[jack.lane].name + " " + score::roleName(jack.role);
		}
	};

	// Menu settings.
	std::atomic<int> fileNumber{1};  // 1 = <patch>.score, 2 = <patch>.2.score, ...
	std::atomic<int> startBar{1};    // the bar that a reset goes to. Not saved: a loaded patch starts at bar 1.
	std::atomic<bool> reloadRequest{false};
	// For listening. Not saved.
	std::atomic<bool> loopOn{false};       // the section that plays repeats
	std::atomic<bool> jumpRequest{false};  // go to the start bar again
	// Bit n = the lane whose first output is n + 1. Only the UI thread writes these.
	std::atomic<uint64_t> muteBits{0};
	std::atomic<uint64_t> soloBits{0};
	// The own clock (no cable in CLK). Not saved: a loaded patch does not start by itself.
	std::atomic<bool> playOn{false};
	// Each `gen` theme (or `gen` chords) line gets this number added to its seed. Saved.
	std::atomic<int> themeShift{0};
	std::atomic<int> chordShift{0};
	// The right part of the display: the notes of the lanes in place of the list with M and S. Saved.
	std::atomic<bool> laneView{false};

	// The score. `mutex` guards all of these. The audio thread only tries the lock.
	std::mutex mutex;
	std::string text;      // the text of the score that plays (as in the file: before the seed shifts)
	int usedThemeShift = 0;   // the shifts of the score that plays
	int usedChordShift = 0;
	std::atomic<int> triedThemeShift{0};  // the shifts of the last text that loadText() got
	std::atomic<int> triedChordShift{0};
	std::string fileName;  // where the text came from, for the display
	std::string message;   // the first error of the file, or empty
	int status = STATUS_NONE;
	std::shared_ptr<const score::Score> shown;    // the score that plays, for the panel
	std::shared_ptr<const score::Score> pending;  // for the audio thread. After the exchange: the old score.
	std::atomic<bool> hasPending{false};

	// Audio thread only.
	std::shared_ptr<const score::Score> current;
	score::Player player;
	score::Transport transport;
	dsp::SchmittTrigger clockTrigger;
	dsp::SchmittTrigger resetTrigger;
	dsp::PulseGenerator resetPulse;
	dsp::PulseGenerator endPulse;
	int usedStartBar = 1;
	bool usedPlay = false;
	double ownSince = 0.0;   // seconds after the last pulse of the own clock
	double ownPeriod = 0.125;
	uint64_t usedMute = 0;
	uint64_t usedSolo = 0;
	int meterCount = 0;
	float meterPeak[score::OUTPUTS] = {};

	// Written by the audio thread, read by the panel.
	std::atomic<float> shownPosition{0.f};
	std::atomic<int> shownState{SHOW_ARMED};
	std::atomic<float> shownBeatSeconds{0.f};  // the length of one beat from the clock. 0 = no clock yet.
	std::atomic<bool> shownOwn{false};         // the own clock is in use (no cable in CLK)
	std::atomic<float> activity[score::OUTPUTS];
	// A fixed position for the pictures of the manual. Negative = not in use.
	float previewBeat = -1.f;

	ScoreModule() {
		menuNumber("Start bar", startBar, 1, 9999);
		menuNumber("Score file number", fileNumber, 1, SCORE_FILES);
		menuCommand("Reload the score file", {"Reload"}, [this](ModuleWidget*, int) { reloadRequest = true; });
		menuToggle("Loop the section that plays", loopOn);
		// One lane by the number of its output. 0 = none. The panel can set more than one lane.
		menuSetting("Solo output", 0, score::OUTPUTS, [this]() { return firstBit(soloBits.load()); }, [this](int v) { setOnly(soloBits, v); });
		menuSetting("Mute output", 0, score::OUTPUTS, [this]() { return firstBit(muteBits.load()); }, [this](int v) { setOnly(muteBits, v); });
		menuToggle("Play (own clock)", playOn);
		menuNumber("Theme seed shift", themeShift, 0, SCORE_SEED_SHIFT_MAX);
		menuNumber("Chord seed shift", chordShift, 0, SCORE_SEED_SHIFT_MAX);
		menuToggle("Lane view", laneView);
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(CLOCK_INPUT, "Clock (the score gives the number of pulses for each beat). With no cable, the module makes the clock and Play starts the song");
		configInput(RESET_INPUT, "Reset to the start bar");
		for (int j = 0; j < score::OUTPUTS; ++j) {
			configOutput<LaneOutputInfo>(laneOutput(j), string::f("Out %d", j + 1));
			activity[j] = 0.f;
		}
		configOutput(SLOT_OUTPUT, "Slot voltage for the SLOT input of each Hosking Snap");
		configOutput(CLOCK_OUTPUT, "Clock, only while the song plays (the CLK input, or the own clock)");
		configOutput(RESET_OUTPUT, "Reset trigger on reset, manual jump or restart after the end");
		configOutput(RUN_OUTPUT, "Run gate (high while the song plays, low while the clock is stopped)");
		configOutput(END_OUTPUT, "End trigger");
#ifdef EP_SCREENSHOTS
		loadText(score::exampleText(), "night drive.score");
		previewBeat = 30.f * 4.f + 2.f;
#endif
	}

	~ScoreModule() {
		std::lock_guard<std::mutex> lock(mutex);
		pending.reset();
		shown.reset();
	}

	std::shared_ptr<const score::Score> view() {
		std::lock_guard<std::mutex> lock(mutex);
		return shown;
	}

	// The output number (1-based) of the first lane in `bits`. 0 = none.
	static int firstBit(uint64_t bits) {
		for (int j = 0; j < score::OUTPUTS; ++j)
			if ((bits >> j) & 1)
				return j + 1;
		return 0;
	}

	// The lane that uses output `number` (1-based), if it can be muted. NULL = none.
	static const score::Lane* muteLane(const score::Score* s, int number) {
		if (!s || number < 1 || number > score::OUTPUTS || s->jacks[number - 1].lane < 0)
			return NULL;
		const score::Lane& lane = s->lanes[s->jacks[number - 1].lane];
		return score::laneCanMute(lane) ? &lane : NULL;
	}

	// For the RackMCP parameters: only the lane of output `number` has the mute (or the solo). 0 = no lane.
	void setOnly(std::atomic<uint64_t>& bits, int number) {
		if (number <= 0) {
			bits = 0;
			return;
		}
		std::shared_ptr<const score::Score> s = view();
		const score::Lane* lane = muteLane(s.get(), number);
		if (lane)
			bits = (uint64_t) 1 << lane->out;
	}

	// For the panel: the mute (or the solo) of one lane, on or off. `out` is the first output of the lane, 0-based.
	static void flip(std::atomic<uint64_t>& bits, int out) {
		bits = bits.load() ^ ((uint64_t) 1 << out);
	}

	// A mute or a solo stays only if its output has the same lane as before.
	static uint64_t keptBits(const score::Score* before, const score::Score& after, uint64_t bits) {
		uint64_t kept = 0;
		for (int j = 0; j < score::OUTPUTS; ++j) {
			if (!((bits >> j) & 1))
				continue;
			const score::Lane* now = muteLane(&after, j + 1);
			const score::Lane* then = muteLane(before, j + 1);
			if (now && then && now->out == j && then->out == j && now->name == then->name)
				kept |= (uint64_t) 1 << j;
		}
		return kept;
	}

	// The seed shifts changed after the last text that loadText() got.
	bool shiftsChanged() const {
		return themeShift.load() != triedThemeShift.load() || chordShift.load() != triedChordShift.load();
	}

	static std::shared_ptr<score::Score> compileShifted(const std::string& fileText, int themes, int chords) {
		return std::make_shared<score::Score>(score::compile(themes || chords ? score::shiftSeeds(fileText, themes, chords) : fileText));
	}

	// The score that plays becomes `compiled`. The caller holds `mutex`.
	void install(const std::shared_ptr<score::Score>& compiled, const std::string& fileText, int themes, int chords) {
		muteBits = keptBits(shown.get(), *compiled, muteBits.load());
		soloBits = keptBits(shown.get(), *compiled, soloBits.load());
		text = fileText;
		usedThemeShift = themes;
		usedChordShift = chords;
		status = STATUS_OK;
		shown = compiled;
		pending = compiled;
		hasPending = true;
	}

	// Gives a new score text to the module. Call it from the UI thread (not from process()).
	// A text with an error does not replace the score that plays.
	// Returns true if the text is good.
	bool loadText(const std::string& newText, const std::string& name) {
		const int themes = themeShift.load();
		const int chords = chordShift.load();
		triedThemeShift = themes;
		triedChordShift = chords;
		std::string oldText;
		bool shiftOld = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			fileName = name;
			const bool sameShifts = themes == usedThemeShift && chords == usedChordShift;
			if (status == STATUS_OK && newText == text && sameShifts) {
				message.clear();
				return true;
			}
			if (status == STATUS_OK && !sameShifts) {
				shiftOld = true;
				oldText = text;
			}
		}
		std::shared_ptr<score::Score> compiled = compileShifted(newText, themes, chords);
		if (!compiled->ok()) {
			// The last good score continues to play. If the seed shifts changed, they change in it too.
			std::shared_ptr<score::Score> again;
			if (shiftOld) {
				again = compileShifted(oldText, themes, chords);
				if (!again->ok())
					again.reset();
			}
			std::lock_guard<std::mutex> lock(mutex);
			if (again && text == oldText)
				install(again, oldText, themes, chords);
			message = "the score has an error";
			for (size_t i = 0; i < compiled->messages.size(); ++i) {
				if (compiled->messages[i].error) {
					message = (compiled->messages[i].line ? string::f("line %d: ", compiled->messages[i].line) : std::string()) + compiled->messages[i].text;
					break;
				}
			}
			if (status != STATUS_OK)
				status = STATUS_ERROR;
			return false;
		}
		std::lock_guard<std::mutex> lock(mutex);
		install(compiled, newText, themes, chords);
		message.clear();
		return true;
	}

	// New seed shifts for a score that has no file (it is saved in the patch). Call it from the UI thread.
	void applySeedShifts() {
		std::string copy;
		std::string name;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (status != STATUS_OK) {
				triedThemeShift = themeShift.load();
				triedChordShift = chordShift.load();
				return;
			}
			copy = text;
			name = fileName;
		}
		loadText(copy, name);
	}

	// Removes the score. Call it from the UI thread.
	void clearScore() {
		std::lock_guard<std::mutex> lock(mutex);
		text.clear();
		message.clear();
		status = STATUS_NONE;
		shown.reset();
		pending.reset();
		hasPending = true;
	}

	// The audio thread gave back the old score. Delete it here, on the UI thread.
	void collect() {
		std::lock_guard<std::mutex> lock(mutex);
		if (!hasPending)
			pending.reset();
	}

	using EpDisplayModule::onReset;
	void onReset() override {
		EpDisplayModule::onReset();
		fileNumber = 1;
		startBar = 1;
		loopOn = false;
		muteBits = 0;
		soloBits = 0;
		playOn = false;
		themeShift = 0;
		chordShift = 0;
		laneView = false;
		clearScore();
		// The panel reads the file again, if there is one.
		reloadRequest = true;
	}

	double startBeat(const score::Score& s) const {
		double beat = (std::max(1, usedStartBar) - 1) * s.barBeats();
		return beat < s.length - score::EPS ? beat : 0.0;
	}

	// The time between two pulses of the own clock at beat `p`: from the tempo of the section there.
	static double ownPeriodAt(const score::Score& s, double p) {
		return 60.0 / s.tempoAt(p) * 4.0 / s.meterD / std::max(1, s.clock);
	}

	// A change of startBar already requests a jump. Sending both requests could
	// restart the clock twice if the audio thread runs between the two writes.
	void jumpTo(int bar) {
		if (startBar.exchange(bar) == bar)
			jumpRequest = true;
	}

	void rewind(bool sendReset) {
		if (sendReset)
			resetPulse.trigger(1e-3f);
		const score::Score& s = *current;
		double start = startBeat(s);
		transport.reset(start, s.length, s.clock, s.secondsPerBeat() / s.clock);
		player.seek(start);
		// The own clock gives its first pulse immediately.
		ownPeriod = ownPeriodAt(s, start);
		ownSince = ownPeriod;
	}

	// The own clock: true on a sample that has a pulse. Play starts it, and a second Play stops it.
	bool ownClock(const score::Score& s, float sampleTime) {
		const bool play = playOn.load(std::memory_order_relaxed);
		if (play != usedPlay) {
			usedPlay = play;
			if (play) {
				// Play after the end starts the song again.
				if (transport.state == score::Transport::ENDED)
					rewind(true);
				ownSince = ownPeriod;
			}
		}
		if (!play) {
			// A stop is immediate (a clock from a cable needs two pulses of time to show a stop).
			if (transport.state == score::Transport::RUNNING)
				transport.stalled = true;
			return false;
		}
		ownSince += sampleTime;
		if (ownSince < ownPeriod)
			return false;
		ownSince = std::min(ownSince - ownPeriod, ownPeriod);
		return true;
	}

	// The audio thread takes the new score. The position stays.
	void takePending() {
		if (!mutex.try_lock())
			return;
		std::swap(current, pending);
		hasPending = false;
		mutex.unlock();
		if (!current) {
			player.attach(NULL, 0.0);
			transport = score::Transport();
			return;
		}
		const score::Score& s = *current;
		score::laneSilence(s, usedMute, usedSolo, player.silent);
		if (transport.state == score::Transport::ARMED) {
			player.attach(&s, 0.0);
			rewind(false);
			return;
		}
		transport.end = s.length;
		transport.clock = std::max(1, s.clock);
		double position = transport.position();
		if (position >= s.length - score::EPS)
			transport.state = score::Transport::ENDED;
		player.attach(&s, std::min(position, s.length));
	}

	void process(const ProcessArgs& args) override {
		if (hasPending.load(std::memory_order_acquire))
			takePending();
		const bool resetEdge = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 2.f);
		bool clockEdge = clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 2.f);
		const bool own = !inputs[CLOCK_INPUT].isConnected();
		shownOwn = own;

		if (!current) {
			playOn = false;
			usedPlay = false;
			for (int j = 0; j < score::OUTPUTS; ++j) {
				outputs[laneOutput(j)].setChannels(1);
				outputs[laneOutput(j)].setVoltage(0.f);
			}
			outputs[SLOT_OUTPUT].setVoltage(0.f);
			outputs[CLOCK_OUTPUT].setVoltage(0.f);
			resetPulse.reset();
			outputs[RESET_OUTPUT].setVoltage(0.f);
			outputs[RUN_OUTPUT].setVoltage(0.f);
			outputs[END_OUTPUT].setVoltage(0.f);
			shownState = SHOW_ARMED;
			shownPosition = 0.f;
			shownBeatSeconds = 0.f;
			return;
		}
		const score::Score& s = *current;

		// A new start bar is also a jump to that bar.
		int wanted = startBar.load();
		bool jump = false;
		if (jumpRequest.load(std::memory_order_relaxed)) {
			jumpRequest = false;
			jump = true;
		}
		if (resetEdge || jump || wanted != usedStartBar) {
			usedStartBar = wanted;
			rewind(true);
		}
		const uint64_t mute = muteBits.load(std::memory_order_relaxed);
		const uint64_t solo = soloBits.load(std::memory_order_relaxed);
		if (mute != usedMute || solo != usedSolo) {
			usedMute = mute;
			usedSolo = solo;
			score::laneSilence(s, mute, solo, player.silent);
		}
		if (own)
			clockEdge = ownClock(s, args.sampleTime);
		else {
			// Play has a function only with the own clock.
			usedPlay = false;
			if (playOn.load(std::memory_order_relaxed))
				playOn = false;
		}
		transport.time(args.sampleTime);
		if (clockEdge) {
			// With the loop on, the pulse at the end of the section goes back to its start.
			transport.loop = false;
			if (loopOn.load(std::memory_order_relaxed)) {
				const int entry = s.entryAt(transport.position());
				if (entry >= 0) {
					transport.loop = true;
					transport.loopA = s.form[entry].start;
					transport.loopB = s.form[entry].end;
				}
			}
			if (transport.pulse()) {
				endPulse.trigger(1e-3f);
				playOn = false;
				usedPlay = false;
			}
			if (transport.wrapped)
				player.jump(transport.position());
			if (own) {
				// The tempo of the section at this pulse gives the time to the next pulse.
				ownPeriod = ownPeriodAt(s, transport.position());
				transport.period = ownPeriod;
			}
		}

		const double position = std::min(transport.position(), s.length);
		if (transport.playing())
			player.play(position, args.sampleTime);
		else
			player.idle(position);

		for (int j = 0; j < score::OUTPUTS; ++j) {
			const int channels = player.channels[j];
			Output& output = outputs[laneOutput(j)];
			output.setChannels(channels);
			for (int c = 0; c < channels; ++c)
				output.setVoltage(player.out[j][c], c);
			// For the lights of the display: the highest level of the last moments.
			const score::Role role = s.jacks[j].role;
			float level = 0.f;
			if (role == score::ROLE_TRIG || role == score::ROLE_GATE) {
				for (int c = 0; c < channels; ++c)
					level = std::max(level, player.out[j][c] * 0.1f);
				if (s.jacks[j].invert)
					level = 1.f - level;
			}
			else if (role == score::ROLE_CV || role == score::ROLE_LEVEL)
				level = std::fabs(player.out[j][0]) * 0.1f;
			meterPeak[j] = std::max(meterPeak[j], level);
		}
		if (++meterCount >= 512) {
			meterCount = 0;
			for (int j = 0; j < score::OUTPUTS; ++j) {
				activity[j] = meterPeak[j];
				meterPeak[j] = 0.f;
			}
		}
		const bool running = transport.state == score::Transport::RUNNING;
		outputs[SLOT_OUTPUT].setVoltage(player.slot);
		const bool clockHigh = own ? (transport.playing() && ownSince < 0.5 * ownPeriod) : clockTrigger.isHigh();
		// A restart during the high half of the internal clock needs one low
		// sample so a downstream sequencer sees the first rising edge after RST.
		const bool breakHigh = own && clockEdge && outputs[CLOCK_OUTPUT].getVoltage() > 0.f;
		outputs[CLOCK_OUTPUT].setVoltage(running && clockHigh && !breakHigh ? 10.f : 0.f);
		outputs[RESET_OUTPUT].setVoltage(resetPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[RUN_OUTPUT].setVoltage(transport.playing() ? 10.f : 0.f);
		outputs[END_OUTPUT].setVoltage(endPulse.process(args.sampleTime) ? 10.f : 0.f);

		shownPosition = (float) position;
		// The clock gives the real tempo after two pulses. Before that, the panel uses the tempo of the score.
		shownBeatSeconds = transport.pulses >= 2 ? (float) (transport.period * transport.clock) : 0.f;
		shownState = transport.state == score::Transport::ENDED ? SHOW_ENDED
			: transport.state == score::Transport::ARMED ? SHOW_ARMED
			: transport.stalled ? SHOW_PAUSED : SHOW_PLAY;
	}

	// The patch holds the score text and facts about it (for inspect_module of RackMCP).
	// It does not hold the position.
	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		std::lock_guard<std::mutex> lock(mutex);
		json_object_set_new(rootJ, "fileNumber", json_integer(fileNumber.load()));
		json_object_set_new(rootJ, "themeSeedShift", json_integer(themeShift.load()));
		json_object_set_new(rootJ, "chordSeedShift", json_integer(chordShift.load()));
		json_object_set_new(rootJ, "laneView", json_boolean(laneView.load()));
		json_object_set_new(rootJ, "file", json_string(fileName.c_str()));
		json_object_set_new(rootJ, "status", json_string(status == STATUS_OK ? (message.empty() ? "ok" : "error in the file, the last good score plays")
			: status == STATUS_ERROR ? "error" : "no score"));
		json_object_set_new(rootJ, "message", json_string(message.c_str()));
		json_object_set_new(rootJ, "bars", json_integer(shown ? shown->bars() : 0));
		json_object_set_new(rootJ, "seconds", json_integer(shown ? (json_int_t) std::floor(shown->seconds() + 0.5) : 0));
		json_object_set_new(rootJ, "text", json_string(text.c_str()));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		json_t* value = json_object_get(rootJ, "fileNumber");
		if (json_is_integer(value))
			fileNumber = math::clamp((int) json_integer_value(value), 1, SCORE_FILES);
		value = json_object_get(rootJ, "themeSeedShift");
		themeShift = json_is_integer(value) ? math::clamp((int) json_integer_value(value), 0, SCORE_SEED_SHIFT_MAX) : 0;
		value = json_object_get(rootJ, "chordSeedShift");
		chordShift = json_is_integer(value) ? math::clamp((int) json_integer_value(value), 0, SCORE_SEED_SHIFT_MAX) : 0;
		laneView = json_is_true(json_object_get(rootJ, "laneView"));
		json_t* textJ = json_object_get(rootJ, "text");
		json_t* fileJ = json_object_get(rootJ, "file");
		const char* saved = json_string_value(textJ);
		if (saved && *saved)
			loadText(saved, json_string_value(fileJ) ? json_string_value(fileJ) : "");
		else
			clearScore();
		reloadRequest = true;
	}
};

// ---------------------------------------------------------------------------
// Panel (40 HP)
// ---------------------------------------------------------------------------

static const int SCORE_COLUMNS = 16;
static const float SCORE_COLUMN_X = 30.f;
static const float SCORE_COLUMN_STEP = 36.f;
static const float SCORE_ROW_LABEL_Y = 172.f;
static const float SCORE_ROW_STEP = 47.f;
static const float SCORE_BOTTOM_LABEL_Y = 321.f;
static const float SCORE_JACK_DROP = 21.f;  // from the centre of a label down to the centre of its jack

static inline Vec scoreLanePos(int j) {
	return Vec(SCORE_COLUMN_X + SCORE_COLUMN_STEP * (j % SCORE_COLUMNS), SCORE_ROW_LABEL_Y + SCORE_ROW_STEP * (j / SCORE_COLUMNS) + SCORE_JACK_DROP);
}
static inline float scoreColumn(int column) {
	return SCORE_COLUMN_X + SCORE_COLUMN_STEP * column;
}

// The places of the parts of the display. The picture and the mouse use the same numbers.
// Top: the title and the sections, on the full width. Below, at the left: the text of the song.
// Below, at the right: the list of the lanes, each with a mute box (M) and a solo box (S) before its name.
static const float SCORE_D_LEFT = 8.f;
static const float SCORE_D_BAR_TOP = 25.f;
static const float SCORE_D_BAR_HEIGHT = 24.f;
static const float SCORE_D_TEXT_RIGHT = 262.f;
static const float SCORE_D_LANES_LEFT = 278.f;
static const float SCORE_D_LANES_TOP = 57.f;
static const float SCORE_D_LANE_ROW = 12.6f;
static const int SCORE_D_LANE_COLUMNS = 4;
static const int SCORE_D_LANE_CELLS = 20;
static const Rect SCORE_D_LOOP = Rect(118.f, 59.f, 40.f, 14.f);
static const Rect SCORE_D_RESET = Rect(164.f, 59.f, 40.f, 14.f);
// With the own clock, the state at the right of RESET is a box: a click starts and stops the song.
static const Rect SCORE_D_PLAY = Rect(210.f, 59.f, 52.f, 14.f);
// NOTES changes the right part of the display: the list of the lanes, or their notes.
static const Rect SCORE_D_VIEW = Rect(220.f, 106.f, 42.f, 14.f);

static inline Rect scoreLaneCell(float width, int i) {
	const float cell = (width - SCORE_D_LEFT - SCORE_D_LANES_LEFT) / SCORE_D_LANE_COLUMNS;
	return Rect(SCORE_D_LANES_LEFT + cell * (i % SCORE_D_LANE_COLUMNS), SCORE_D_LANES_TOP + SCORE_D_LANE_ROW * (i / SCORE_D_LANE_COLUMNS), cell, SCORE_D_LANE_ROW);
}
static inline Rect scoreMuteBox(Rect cell) {
	return Rect(cell.pos.x, cell.pos.y + 1.f, 11.f, cell.size.y - 2.f);
}
static inline Rect scoreSoloBox(Rect cell) {
	return Rect(cell.pos.x + 13.f, cell.pos.y + 1.f, 11.f, cell.size.y - 2.f);
}
// The number of lanes that the list shows. If there are too many, the last cell tells how many are not there.
static inline int scoreLanesShown(int lanes) {
	return lanes <= SCORE_D_LANE_CELLS ? lanes : SCORE_D_LANE_CELLS - 1;
}

// The example score, for the module browser (there is no module there).
static std::shared_ptr<const score::Score> scoreExample() {
	static std::shared_ptr<const score::Score> example = std::make_shared<score::Score>(score::compile(score::exampleText()));
	return example;
}

// What the panel shows at this moment: from the module, or the example in the module browser.
struct ScoreView {
	std::shared_ptr<const score::Score> s;
	float position = 0.f;
	int state = ScoreModule::SHOW_ARMED;
	int status = ScoreModule::STATUS_NONE;
	int startBar = 1;
	float beatSeconds = 0.f;  // from the clock. 0 = use the tempo of the score.
	bool loop = false;
	bool own = false;       // the own clock is in use
	bool laneView = false;
	int themeShift = 0;
	int chordShift = 0;
	uint64_t mute = 0;
	uint64_t solo = 0;
	std::string fileName;
	std::string message;
	float activity[score::OUTPUTS] = {};
	bool silent[score::OUTPUTS] = {};

	explicit ScoreView(ScoreModule* m) {
		if (!m || m->previewBeat >= 0.f) {
			s = m ? m->view() : scoreExample();
			position = m ? m->previewBeat : 30.f * 4.f + 2.f;
			laneView = m && m->laneView.load();
#ifdef EP_SCREENSHOTS
			// The second picture of the manual: the notes of the lanes, with the own clock.
			if (std::getenv("EP_SCREENSHOT_NOTES")) {
				laneView = true;
				own = true;
			}
#endif
			state = ScoreModule::SHOW_PLAY;
			status = ScoreModule::STATUS_OK;
			fileName = "night drive.score";
			static const int lit[] = {0, 1, 5, 6, 8, 10, 11, 12};
			for (size_t i = 0; i < sizeof(lit) / sizeof(lit[0]); ++i)
				activity[lit[i]] = i == 7 ? 0.6f : 1.f;
			return;
		}
		{
			std::lock_guard<std::mutex> lock(m->mutex);
			s = m->shown;
			status = m->status;
			fileName = m->fileName;
			message = m->message;
		}
		position = m->shownPosition.load();
		state = m->shownState.load();
		beatSeconds = m->shownBeatSeconds.load();
		startBar = m->startBar.load();
		loop = m->loopOn.load();
		own = m->shownOwn.load();
		laneView = m->laneView.load();
		themeShift = m->themeShift.load();
		chordShift = m->chordShift.load();
		mute = m->muteBits.load();
		solo = m->soloBits.load();
		for (int j = 0; j < score::OUTPUTS; ++j)
			activity[j] = m->activity[j].load();
		if (s)
			score::laneSilence(*s, mute, solo, silent);
	}
};

// A name that is safe as a file name: letters, digits, space, `-` and `_` only.
static std::string scoreFileName(const std::string& title) {
	std::string out;
	for (size_t i = 0; i < title.size(); ++i) {
		const unsigned char c = (unsigned char) title[i];
		out += (std::isalnum(c) || c == ' ' || c == '-' || c == '_') ? (char) c : '_';
	}
	return out.empty() ? "Score" : out;
}

// The file as a URL. Rack gives the URL to a shell command, so each character that
// has a function in a shell (space, quote, `$`) becomes a `%` code.
static std::string scoreFileUrl(std::string path) {
	std::string out = "file://";
#if defined ARCH_WIN
	out += "/";
#endif
	for (size_t i = 0; i < path.size(); ++i) {
		const unsigned char c = (unsigned char) path[i];
		if (c == '\\')
			out += '/';
		else if (std::isalnum(c) || c == '/' || c == '.' || c == '_' || c == '-' || c == '~' || c == ':')
			out += (char) c;
		else
			out += string::f("%%%02X", (unsigned) c);
	}
	return out;
}

static std::string scoreUpper(std::string text, size_t limit) {
	for (size_t i = 0; i < text.size(); ++i)
		text[i] = (char) std::toupper((unsigned char) text[i]);
	return text.size() > limit ? text.substr(0, limit) : text;
}

struct ScoreLabels : EpPanelArtwork {
	ScoreModule* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		NVGcontext* vg = args.vg;
		// One plate for the three rows of lane outputs, and one for the transport outputs.
		epDrawOutputPlate(vg, colors.outputPlate, scoreColumn(0), scoreColumn(SCORE_COLUMNS - 1), SCORE_ROW_LABEL_Y, 3.f * SCORE_ROW_STEP);
		epDrawOutputPlate(vg, colors.outputPlate, scoreColumn(SCORE_COLUMNS - 5), scoreColumn(SCORE_COLUMNS - 1), SCORE_BOTTOM_LABEL_Y);

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		ScoreView view(module);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);
		nvgText(vg, box.size.x / 2.f, 20, "songz", nullptr);
		nvgFontSize(vg, 10);
		nvgText(vg, scoreColumn(0), SCORE_BOTTOM_LABEL_Y, "CLK", nullptr);
		nvgText(vg, scoreColumn(1), SCORE_BOTTOM_LABEL_Y, "RST", nullptr);
		nvgText(vg, scoreColumn(SCORE_COLUMNS - 5), SCORE_BOTTOM_LABEL_Y, "SLOT", nullptr);
		nvgText(vg, scoreColumn(SCORE_COLUMNS - 4), SCORE_BOTTOM_LABEL_Y, "CLK", nullptr);
		nvgText(vg, scoreColumn(SCORE_COLUMNS - 3), SCORE_BOTTOM_LABEL_Y, "RST", nullptr);
		nvgText(vg, scoreColumn(SCORE_COLUMNS - 2), SCORE_BOTTOM_LABEL_Y, "RUN", nullptr);
		nvgText(vg, scoreColumn(SCORE_COLUMNS - 1), SCORE_BOTTOM_LABEL_Y, "END", nullptr);

		// The label of a lane output is the name of its lane. An output with no lane shows its number.
		// The label of a lane that is silent (mute or solo) is faint.
		NVGcolor faint = colors.label;
		faint.a = 0.42f;
		for (int j = 0; j < score::OUTPUTS; ++j) {
			Vec pos = scoreLanePos(j);
			const float labelY = pos.y - SCORE_JACK_DROP;
			const score::Jack* jack = view.s ? &view.s->jacks[j] : nullptr;
			if (!jack || jack->role == score::ROLE_NONE) {
				nvgFillColor(vg, faint);
				nvgText(vg, pos.x, labelY, string::f("%d", j + 1).c_str(), nullptr);
				continue;
			}
			const score::Lane& lane = view.s->lanes[jack->lane];
			const bool second = j > lane.out;
			std::string label = second ? (jack->role == score::ROLE_LEVEL ? "LEVEL" : "GATE") : scoreUpper(lane.name, 6);
			nvgFillColor(vg, second || view.silent[j] ? faint : colors.label);
			nvgText(vg, pos.x, labelY, label.c_str(), nullptr);
			// A line joins the two outputs of a drum or note lane.
			if (second && j % SCORE_COLUMNS != 0) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, pos.x - SCORE_COLUMN_STEP + 14.f, pos.y);
				nvgLineTo(vg, pos.x - 14.f, pos.y);
				nvgStrokeColor(vg, colors.label);
				nvgStrokeWidth(vg, 1.2f);
				nvgStroke(vg);
			}
		}
	}
};

// The display. A click on a section starts the song there. A click on LOOP repeats the section
// that plays. A click on M or S mutes a lane or plays it alone. A click on NOTES shows the notes
// of the lanes. With the own clock, a click on the state box starts and stops the song.
struct ScoreDisplay : Widget {
	ScoreModule* module = nullptr;
	double resetFlashUntil = 0.0;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContent(args.vg);
		Widget::drawLayer(args, layer);
	}

	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && (e.mods & RACK_MOD_MASK) == 0 && click(e.pos)) {
			e.consume(this);
			return;
		}
		Widget::onButton(e);
	}

	// Returns true if the click did something.
	bool click(Vec pos) {
		std::shared_ptr<const score::Score> s = module->view();
		if (!s || s->length <= 0.0)
			return false;
		const float left = SCORE_D_LEFT;
		const float right = box.size.x - SCORE_D_LEFT;
		if (pos.y >= SCORE_D_BAR_TOP && pos.y <= SCORE_D_BAR_TOP + SCORE_D_BAR_HEIGHT && pos.x >= left && pos.x <= right) {
			for (size_t e = 0; e < s->form.size(); ++e) {
				const float x1 = left + (right - left) * (float) (s->form[e].end / s->length);
				if (pos.x <= x1 || e + 1 == s->form.size()) {
					module->jumpTo((int) std::floor(s->form[e].start / s->barBeats() + score::EPS) + 1);
					return true;
				}
			}
			return false;
		}
		if (SCORE_D_LOOP.grow(Vec(2.f, 2.f)).contains(pos)) {
			module->loopOn = !module->loopOn.load();
			return true;
		}
		if (SCORE_D_RESET.grow(Vec(2.f, 2.f)).contains(pos)) {
			// Like clicking the first section, even when the start bar is already 1.
			module->jumpTo(1);
			resetFlashUntil = system::getTime() + 0.12;
			return true;
		}
		if (SCORE_D_PLAY.grow(Vec(2.f, 2.f)).contains(pos) && module->shownOwn.load()) {
			module->playOn = !module->playOn.load();
			return true;
		}
		if (SCORE_D_VIEW.grow(Vec(2.f, 2.f)).contains(pos)) {
			module->laneView = !module->laneView.load();
			return true;
		}
		if (module->laneView.load())
			return false;
		const std::vector<int> lanes = score::muteLanes(*s);
		const int count = scoreLanesShown((int) lanes.size());
		for (int i = 0; i < count; ++i) {
			const Rect cell = scoreLaneCell(box.size.x, i);
			const int out = s->lanes[lanes[i]].out;
			if (scoreMuteBox(cell).grow(Vec(1.f, 1.f)).contains(pos)) {
				ScoreModule::flip(module->muteBits, out);
				return true;
			}
			if (scoreSoloBox(cell).grow(Vec(1.f, 1.f)).contains(pos)) {
				ScoreModule::flip(module->soloBits, out);
				return true;
			}
		}
		return false;
	}

	// A small box with a word. Filled = on.
	static void drawBox(NVGcontext* vg, const EpDisplayInk& ink, Rect r, const char* word, bool on) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, r.pos.x + 0.5f, r.pos.y + 0.5f, r.size.x - 1.f, r.size.y - 1.f, 2.f);
		if (on) {
			nvgFillColor(vg, ink.bright);
			nvgFill(vg);
		}
		else {
			nvgStrokeColor(vg, ink.shade(0.38f));
			nvgStrokeWidth(vg, 1.f);
			nvgStroke(vg);
		}
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, on ? nvgRGB(0, 0, 0) : ink.dim);
		nvgText(vg, r.pos.x + r.size.x / 2.f, r.pos.y + r.size.y / 2.f + 0.5f, word, nullptr);
	}

	static bool hitBefore(const score::Hit& hit, double t) {
		return hit.t < t;
	}
	static bool noteBefore(const score::Note& note, double t) {
		return note.on < t;
	}
	static bool gateBefore(const score::Interval& gate, double t) {
		return gate.on < t;
	}

	// The lane view: one row for each lane, with its hits, notes and gates. The view shows some bars
	// (4 with one column of lanes, 2 with two columns) and goes to the next bars when the song gets there.
	// A high note is high in its row. A lane that is silent (mute or solo) is faint.
	void drawLaneView(NVGcontext* vg, const EpDisplayInk& ink, const ScoreView& view, const score::Score& s, double position) {
		const std::vector<int> lanes = score::muteLanes(s);
		const int count = (int) lanes.size();
		if (!count || s.length <= 0.0)
			return;
		const float x0 = SCORE_D_LANES_LEFT;
		const float x1 = box.size.x - SCORE_D_LEFT;
		const float top = SCORE_D_LANES_TOP;
		const float bottom = box.size.y - 5.f;
		const int columns = count > 8 ? 2 : 1;
		const int rows = (count + columns - 1) / columns;
		const float rowH = std::min(SCORE_D_LANE_ROW, (bottom - top) / rows);
		const float gap = 10.f;
		const float columnW = (x1 - x0 - gap * (columns - 1)) / columns;
		const bool names = rowH >= 5.f;
		const float nameW = names ? 34.f : 0.f;
		const int bars = columns == 1 ? 4 : 2;
		const double window = s.barBeats() * bars;
		const double from = std::floor(std::min(position, s.length - 1e-6) / window) * window;
		const double to = from + window;
		float bounds[4];
		nvgFontSize(vg, math::clamp(rowH * 0.95f, 5.5f, 9.5f));
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);

		for (int column = 0; column < columns; ++column) {
			const float tx = x0 + column * (columnW + gap) + nameW;
			const float tw = columnW - nameW;
			const int inColumn = std::min(rows, count - column * rows);
			// The part of the view that is after the end of the song.
			if (to > s.length + score::EPS) {
				const float endX = tx + tw * (float) ((s.length - from) / window);
				nvgBeginPath(vg);
				nvgRect(vg, endX, top, tx + tw - endX, inColumn * rowH);
				nvgFillColor(vg, ink.shade(0.07f));
				nvgFill(vg);
			}
			// The bar lines.
			for (int b = 0; b <= bars; ++b) {
				nvgBeginPath(vg);
				nvgRect(vg, tx + tw * b / bars - 0.25f, top, 0.5f, inColumn * rowH);
				nvgFillColor(vg, ink.shade(0.22f));
				nvgFill(vg);
			}
		}
		for (int i = 0; i < count; ++i) {
			const score::Lane& lane = s.lanes[lanes[i]];
			const int column = i / rows;
			const float lx = x0 + column * (columnW + gap);
			const float y = top + (i % rows) * rowH;
			const float tx = lx + nameW;
			const float tw = columnW - nameW;
			const bool off = view.silent[lane.out];
			float level = 0.f;
			for (int k = 0; k < lane.jacks() && lane.out + k < score::OUTPUTS; ++k)
				level = std::max(level, view.activity[lane.out + k]);
			if (names) {
				std::string name = scoreUpper(lane.name, 6);
				while (name.size() > 1 && nvgTextBounds(vg, 0, 0, name.c_str(), nullptr, bounds) > nameW - 3.f)
					name = name.substr(0, name.size() - 1);
				nvgFillColor(vg, off ? ink.shade(0.3f) : level > 0.3f ? ink.bright : ink.dim);
				nvgText(vg, lx, y + rowH / 2.f + 0.5f, name.c_str(), nullptr);
			}
			const NVGcolor color = off ? ink.shade(0.25f) : ink.shade(0.8f);
			const float inner = std::max(1.f, rowH - 2.f);
			nvgBeginPath(vg);
			// Hits: one mark for each hit.
			for (std::vector<score::Hit>::const_iterator hit = std::lower_bound(lane.hits.begin(), lane.hits.end(), from - score::EPS, hitBefore); hit != lane.hits.end() && hit->t < to - score::EPS; ++hit)
				nvgRect(vg, tx + tw * (float) ((hit->t - from) / window), y + 1.f, 1.6f, inner);
			// Gates: a bar while the gate is high.
			std::vector<score::Interval>::const_iterator gate = std::lower_bound(lane.gates.begin(), lane.gates.end(), from, gateBefore);
			while (gate != lane.gates.begin() && (gate - 1)->off > from)
				--gate;
			for (; gate != lane.gates.end() && gate->on < to - score::EPS; ++gate) {
				const float a = tx + tw * (float) ((std::max(gate->on, from) - from) / window);
				const float b = tx + tw * (float) ((std::min(gate->off, to) - from) / window);
				nvgRect(vg, a, y + rowH / 2.f - 1.f, std::max(1.f, b - a - 0.5f), 2.f);
			}
			// Notes: a line for each note. The lowest and the highest note of these bars give the scale.
			std::vector<score::Note>::const_iterator first = std::lower_bound(lane.notes.begin(), lane.notes.end(), from, noteBefore);
			while (first != lane.notes.begin() && (first - 1)->off > from)
				--first;
			int low = 127;
			int high = 0;
			for (std::vector<score::Note>::const_iterator note = first; note != lane.notes.end() && note->on < to - score::EPS; ++note) {
				for (size_t c = 0; c < note->midi.size(); ++c) {
					low = std::min(low, note->midi[c]);
					high = std::max(high, note->midi[c]);
				}
			}
			const float thick = math::clamp(rowH / 4.f, 1.2f, 2.5f);
			const float span = (float) std::max(7, high - low);
			for (std::vector<score::Note>::const_iterator note = first; note != lane.notes.end() && note->on < to - score::EPS; ++note) {
				const float a = tx + tw * (float) ((std::max(note->on, from) - from) / window);
				const float b = tx + tw * (float) ((std::min(note->off, to) - from) / window);
				for (size_t c = 0; c < note->midi.size(); ++c) {
					const float height = (note->midi[c] - low + (span - (high - low)) / 2.f) / span;
					nvgRect(vg, a, y + 1.f + (inner - thick) * (1.f - height), std::max(1.f, b - a - 0.5f), thick);
				}
			}
			nvgFillColor(vg, color);
			nvgFill(vg);
		}
		// The place of the song in the view.
		if (view.state != ScoreModule::SHOW_ENDED) {
			for (int column = 0; column < columns; ++column) {
				const float tx = x0 + column * (columnW + gap) + nameW;
				const float tw = columnW - nameW;
				const int inColumn = std::min(rows, count - column * rows);
				nvgBeginPath(vg);
				nvgRect(vg, tx + tw * (float) ((position - from) / window) - 0.5f, top - 1.f, 1.f, inColumn * rowH + 2.f);
				nvgFillColor(vg, ink.bright);
				nvgFill(vg);
			}
		}
	}

	void drawContent(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		const EpDisplayInk& ink = epDisplayInk(module);
		const float w = box.size.x;
		const float left = SCORE_D_LEFT;
		const float right = w - SCORE_D_LEFT;
		const float textRight = SCORE_D_TEXT_RIGHT;
		ScoreView view(module);
		nvgFontFaceId(vg, font->handle);
		nvgTextLetterSpacing(vg, 0.f);

		if (!view.s) {
			nvgFontSize(vg, 15);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.bright);
			nvgText(vg, w / 2.f, 26.f, view.status == ScoreModule::STATUS_ERROR ? "ERROR IN THE SCORE"
				: view.fileName.empty() ? "NO SCORE" : "NO SCORE FILE", nullptr);
			nvgFontSize(vg, 10.5f);
			nvgFillColor(vg, ink.dim);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgTextLineHeight(vg, 1.25f);
			std::string help = !view.message.empty() ? view.fileName + "\n" + view.message
				: view.fileName.empty() ? "Save the patch first. Songz then looks for a text file with the name of the patch and the extension .score, in the folder of the patch."
				: "Songz looks for this file in the folder of the patch:\n" + view.fileName + "\nWrite it as a text file. The manual shows the language.";
			nvgTextBox(vg, left, 46.f, w - 2.f * left, help.c_str(), nullptr);
			return;
		}
		const score::Score& s = *view.s;
		const double bar = s.barBeats();
		const double position = std::max(0.0, std::min((double) view.position, s.length));
		const int entry = view.state == ScoreModule::SHOW_ENDED ? -1 : s.entryAt(position);
		float bounds[4];

		// Title and bar counter.
		nvgFontSize(vg, 13);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.bright);
		nvgText(vg, left, 13.f, scoreUpper(s.title.empty() ? "SONG" : s.title, 40).c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		int barNow = std::min(s.bars(), (int) std::floor(position / bar + score::EPS) + 1);
		nvgText(vg, right, 13.f, string::f("BAR %d/%d", barNow, s.bars()).c_str(), nullptr);

		// The sections of the song, with the section that plays filled.
		const float top = SCORE_D_BAR_TOP;
		const float height = SCORE_D_BAR_HEIGHT;
		nvgFontSize(vg, 9.5f);
		for (size_t e = 0; e < s.form.size(); ++e) {
			float x0 = left + (right - left) * (float) (s.form[e].start / s.length);
			float x1 = left + (right - left) * (float) (s.form[e].end / s.length);
			const bool now = (int) e == entry;
			nvgBeginPath(vg);
			nvgRect(vg, x0 + 0.5f, top, std::max(1.f, x1 - x0 - 1.5f), height);
			nvgFillColor(vg, now ? ink.shade(0.55f) : ink.shade(e % 2 ? 0.16f : 0.24f));
			nvgFill(vg);
			// With the loop on, a frame shows the section that repeats.
			if (now && view.loop) {
				nvgBeginPath(vg);
				nvgRect(vg, x0 + 1.5f, top + 1.f, std::max(1.f, x1 - x0 - 3.5f), height - 2.f);
				nvgStrokeColor(vg, ink.bright);
				nvgStrokeWidth(vg, 2.f);
				nvgStroke(vg);
			}
			std::string name = scoreUpper(s.sections[s.form[e].section].name, 12);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			while (name.size() > 1 && nvgTextBounds(vg, 0, 0, name.c_str(), nullptr, bounds) > x1 - x0 - 5.f)
				name = name.substr(0, name.size() - 1);
			if (nvgTextBounds(vg, 0, 0, name.c_str(), nullptr, bounds) <= x1 - x0 - 3.f) {
				nvgFillColor(vg, now ? nvgRGB(0, 0, 0) : ink.dim);
				nvgText(vg, (x0 + x1) / 2.f, top + height / 2.f + 0.5f, name.c_str(), nullptr);
			}
		}
		float playhead = left + (right - left) * (float) (position / s.length);
		nvgBeginPath(vg);
		nvgRect(vg, playhead - 0.75f, top - 3.f, 1.5f, height + 6.f);
		nvgFillColor(vg, ink.bright);
		nvgFill(vg);

		// Playback controls and clock state.
		// (READY is not shown: before the start, the display shows the PLAY box or EXT CLOCK.
		// PAUSED shows only with the own clock.)
		static const char* const states[] = {"READY", "PLAY", "PAUSED", "END"};
		if (view.own) {
			// The own clock: the box is PLAY until the song starts. It is filled while the song plays.
			nvgFontSize(vg, 9.5f);
			drawBox(vg, ink, SCORE_D_PLAY, view.state == ScoreModule::SHOW_ARMED ? "PLAY" : states[math::clamp(view.state, 0, 3)], view.state == ScoreModule::SHOW_PLAY);
		}
		else if (view.state == ScoreModule::SHOW_ARMED || view.state == ScoreModule::SHOW_PAUSED) {
			// A cable in CLK: there is no PLAY box, because that clock starts the song. While that
			// clock is stopped, the place of the box says where the start comes from. (Not only
			// before the first pulse: a clock module that holds its outputs high while it is stopped
			// gives one pulse when the patch loads, and the state is then SHOW_PAUSED.)
			nvgFontSize(vg, 9.5f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, SCORE_D_PLAY.pos.x + SCORE_D_PLAY.size.x / 2.f, SCORE_D_PLAY.pos.y + SCORE_D_PLAY.size.y / 2.f + 0.5f, "EXT CLOCK", nullptr);
		}
		else {
			nvgFontSize(vg, 13);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, view.state == ScoreModule::SHOW_PLAY ? ink.bright : ink.dim);
			nvgText(vg, textRight, 66.f, states[math::clamp(view.state, 0, 3)], nullptr);
		}
		nvgFontSize(vg, 9.5f);
		drawBox(vg, ink, SCORE_D_LOOP, "LOOP", view.loop);
		drawBox(vg, ink, SCORE_D_RESET, "RESET", system::getTime() < resetFlashUntil);

		// The time of the song: where it is now, and its length. The clock gives the tempo while the
		// song plays. Before the first pulses, the tempo line of the score gives it.
		nvgFontSize(vg, 13);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, view.state == ScoreModule::SHOW_PLAY ? ink.bright : ink.dim);
		// The own clock uses the tempo of each section, so the score gives the times.
		const double beatSeconds = view.beatSeconds > 0.f ? (double) view.beatSeconds : s.secondsPerBeat();
		const int nowSeconds = (int) std::floor((view.own ? s.secondsAt(position) : position * beatSeconds) + 1e-6);
		const int allSeconds = (int) std::floor((view.own ? s.seconds() : s.length * beatSeconds) + 0.5);
		const std::string timeText = string::f("%d:%02d / %d:%02d", nowSeconds / 60, nowSeconds % 60, allSeconds / 60, allSeconds % 60);
		const float timeWidth = nvgTextBounds(vg, 0, 0, timeText.c_str(), nullptr, bounds);
		nvgText(vg, textRight, 82.f, timeText.c_str(), nullptr);

		// The section that plays, and what comes next.
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.bright);
		if (entry >= 0) {
			const score::Entry& e = s.form[entry];
			int barIn = (int) std::floor((position - e.start) / bar + score::EPS) + 1;
			int barsIn = std::max(1, (int) std::ceil((e.end - e.start) / bar - score::EPS));
			std::string name = scoreUpper(s.entryName(entry), 16);
			const std::string count = string::f("  %d/%d", barIn, barsIn);
			while (name.size() > 3 && nvgTextBounds(vg, 0, 0, (name + count).c_str(), nullptr, bounds) > SCORE_D_LOOP.pos.x - left - 6.f)
				name = name.substr(0, name.size() - 1);
			nvgText(vg, left, 66.f, (name + count).c_str(), nullptr);
			nvgFontSize(vg, 10.5f);
			nvgFillColor(vg, ink.dim);
			const std::string bars = score::number(std::ceil((e.end - position) / bar - score::EPS)) + " BARS";
			std::string next = view.loop ? "LOOP: AGAIN IN " + bars
				: entry + 1 < (int) s.form.size() ? "NEXT " + scoreUpper(s.entryName(entry + 1), 16) + " IN " + bars
				: "END IN " + bars;
			// The text stops before the time at the right.
			while (next.size() > 4 && nvgTextBounds(vg, 0, 0, next.c_str(), nullptr, bounds) > textRight - left - timeWidth - 8.f)
				next = next.substr(0, next.size() - 1);
			nvgText(vg, left, 82.f, next.c_str(), nullptr);
		}
		else
			nvgText(vg, left, 66.f, "END OF THE SONG", nullptr);

		// One light for each lane output.
		const float lightsTop = 93.f;
		const float cell = (textRight - left) / score::OUTPUTS;
		for (int j = 0; j < score::OUTPUTS; ++j) {
			const bool used = s.jacks[j].role != score::ROLE_NONE;
			nvgBeginPath(vg);
			nvgRect(vg, left + j * cell + 0.75f, lightsTop, cell - 1.5f, 7.f);
			nvgFillColor(vg, used ? ink.shade(0.2f + 0.8f * math::clamp(view.activity[j], 0.f, 1.f)) : ink.shade(0.07f));
			nvgFill(vg);
		}

		// The file, the tempo, and an error or the start bar.
		nvgFontSize(vg, 10.5f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		std::string info;
		if (!view.message.empty()) {
			nvgFillColor(vg, ink.bright);
			info = "FILE ERROR, " + view.message;
		}
		else if (view.startBar > 1)
			info = string::f("START BAR %d   ", view.startBar) + view.fileName;
		else
			info = view.fileName + string::f("   %s BPM", score::number(view.own ? s.tempoAt(position) : s.tempo).c_str());
		// T = the theme seed shift, C = the chord seed shift.
		if (view.message.empty() && (view.themeShift || view.chordShift))
			info = string::f("SEED T+%d C+%d   ", view.themeShift, view.chordShift) + info;
		while (info.size() > 4 && nvgTextBounds(vg, 0, 0, info.c_str(), nullptr, bounds) > SCORE_D_VIEW.pos.x - left - 5.f)
			info = info.substr(0, info.size() - 1);
		nvgText(vg, left, 113.f, info.c_str(), nullptr);
		nvgFontSize(vg, 9.5f);
		drawBox(vg, ink, SCORE_D_VIEW, "NOTES", view.laneView);

		// The lanes that can be muted: the name, M (mute) and S (solo).
		nvgBeginPath(vg);
		nvgRect(vg, (textRight + SCORE_D_LANES_LEFT) / 2.f - 0.5f, SCORE_D_LANES_TOP, 1.f, box.size.y - SCORE_D_LANES_TOP - 5.f);
		nvgFillColor(vg, ink.shade(0.2f));
		nvgFill(vg);
		if (view.laneView) {
			drawLaneView(vg, ink, view, s, position);
			return;
		}
		const std::vector<int> lanes = score::muteLanes(s);
		const int count = scoreLanesShown((int) lanes.size());
		nvgFontSize(vg, 9.5f);
		for (int i = 0; i < count; ++i) {
			const score::Lane& lane = s.lanes[lanes[i]];
			const Rect cellBox = scoreLaneCell(w, i);
			float level = 0.f;
			for (int k = 0; k < lane.jacks() && lane.out + k < score::OUTPUTS; ++k)
				level = std::max(level, view.activity[lane.out + k]);
			const bool off = view.silent[lane.out];
			std::string name = scoreUpper(lane.name, 6);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			while (name.size() > 1 && nvgTextBounds(vg, 0, 0, name.c_str(), nullptr, bounds) > cellBox.size.x - 34.f)
				name = name.substr(0, name.size() - 1);
			nvgFillColor(vg, off ? ink.shade(0.3f) : level > 0.3f ? ink.bright : ink.dim);
			nvgText(vg, cellBox.pos.x + 29.f, cellBox.pos.y + cellBox.size.y / 2.f + 0.5f, name.c_str(), nullptr);
			drawBox(vg, ink, scoreMuteBox(cellBox), "M", (view.mute >> lane.out) & 1);
			drawBox(vg, ink, scoreSoloBox(cellBox), "S", (view.solo >> lane.out) & 1);
		}
		if (count < (int) lanes.size()) {
			const Rect cellBox = scoreLaneCell(w, count);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, cellBox.pos.x, cellBox.pos.y + cellBox.size.y / 2.f + 0.5f, string::f("+%d: MENU", (int) lanes.size() - count).c_str(), nullptr);
		}
	}
};

struct ScoreWidget : EpModuleWidget {
	int frame = 0;
	bool seen = false;         // the file was read one time or more
	std::string seenPath;
	std::string seenContent;

	ScoreWidget(ScoreModule* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Score.svg")));

		// The labels and the plates first: else a plate covers its jacks.
		ScoreLabels* labels = new ScoreLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		ScoreDisplay* display = new ScoreDisplay;
		display->module = module;
		display->box.pos = Vec(10.f, 32.f);
		display->box.size = Vec(box.size.x - 20.f, 124.f);
		addChild(display);

		for (int j = 0; j < score::OUTPUTS; ++j)
			addOutput(createOutputCentered<EpOutputJack>(scoreLanePos(j), module, ScoreModule::laneOutput(j)));
		const float y = SCORE_BOTTOM_LABEL_Y + SCORE_JACK_DROP;
		addInput(createInputCentered<EpInputJack>(Vec(scoreColumn(0), y), module, ScoreModule::CLOCK_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(scoreColumn(1), y), module, ScoreModule::RESET_INPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(scoreColumn(SCORE_COLUMNS - 5), y), module, ScoreModule::SLOT_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(scoreColumn(SCORE_COLUMNS - 4), y), module, ScoreModule::CLOCK_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(scoreColumn(SCORE_COLUMNS - 3), y), module, ScoreModule::RESET_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(scoreColumn(SCORE_COLUMNS - 2), y), module, ScoreModule::RUN_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(scoreColumn(SCORE_COLUMNS - 1), y), module, ScoreModule::END_OUTPUT));
		epAddScrews(this);
	}

	// The score file of this module: next to the patch file, with the same name.
	// Empty if the patch has no file yet.
	static std::string scorePath(ScoreModule* m) {
		std::string patch = APP->patch ? APP->patch->path : std::string();
		if (patch.empty())
			return "";
		int n = m->fileNumber.load();
		return system::join(system::getDirectory(patch), system::getStem(patch) + (n > 1 ? string::f(".%d", n) : std::string()) + ".score");
	}

	static bool readText(const std::string& path, std::string& content) {
		std::ifstream file(path.c_str(), std::ios::binary);
		if (!file)
			return false;
		std::ostringstream buffer;
		buffer << file.rdbuf();
		content = buffer.str();
		return true;
	}

	// Reads the score file if it is new or changed. A score file is small, so the module
	// reads all of it some times each second and compares the text.
	void poll() {
		ScoreModule* m = static_cast<ScoreModule*>(module);
		m->collect();
		bool force = m->reloadRequest.exchange(false);
		std::string path = scorePath(m);
		std::string content;
		if (path.empty() || !readText(path, content)) {
			// No file. A score that was saved in the patch continues to play.
			std::lock_guard<std::mutex> lock(m->mutex);
			const std::string name = path.empty() ? "" : system::getFilename(path);
			if (m->status == ScoreModule::STATUS_OK)
				m->fileName = name.empty() ? "saved in the patch" : name + " (saved in the patch)";
			else {
				m->fileName = name;
				m->message.clear();
				m->status = ScoreModule::STATUS_NONE;
			}
			seen = false;
			seenPath = path;
			// New seed shifts go to the score that is saved in the patch.
			if (m->shiftsChanged())
				m->applySeedShifts();
			return;
		}
		if (seen && !force && path == seenPath && content == seenContent && !m->shiftsChanged())
			return;
		seen = true;
		seenPath = path;
		seenContent = content;
		m->loadText(content, system::getFilename(path));
	}

	void step() override {
		EpModuleWidget::step();
		// A reload request (the menu, RackMCP, Initialize) does not wait for the next poll.
		ScoreModule* m = static_cast<ScoreModule*>(module);
		if (m && (++frame % 15 == 0 || m->reloadRequest.load() || m->shiftsChanged()))
			poll();
	}

	void appendContextMenu(Menu* menu) override {
		ScoreModule* m = dynamic_cast<ScoreModule*>(module);
		if (!m)
			return;
		const std::string path = scorePath(m);
		std::shared_ptr<const score::Score> s = m->view();
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel(path.empty() ? "Save the patch to give the score file a place" : "Score file: " + system::getFilename(path)));
		menu->addChild(createMenuItem("Read the score file again", "", [=]() { m->reloadRequest = true; }, path.empty()));
		menu->addChild(createMenuItem("Open the folder of the score file", "", [=]() { system::openDirectory(system::getDirectory(path)); }, path.empty()));
		menu->addChild(createMenuItem("Copy the report of the score", "", [=]() {
			if (s)
				glfwSetClipboardString(APP->window->win, score::Report::check(*s).c_str());
		}, !s));
		// The picture is a web page next to the score file: `MySong.score.html`. The browser shows it.
		menu->addChild(createMenuItem("Save a picture of the score and show it", "", [=]() {
			if (!s)
				return;
			// A patch that is not saved has no folder: use the temporary folder and the title of the score.
			const std::string page = path.empty() ? system::join(system::getTempDirectory(), scoreFileName(s->title) + ".score.html") : path + ".html";
			std::ofstream file(page.c_str(), std::ios::binary);
			file << score::Report::view(*s);
			file.close();
			if (file)
				system::openBrowser(scoreFileUrl(page));
		}, !s));
		// One MIDI file with all lanes, and one for each lane, in a folder next to the score file.
		menu->addChild(createMenuItem("Save MIDI files of the score and show the folder", "", [=]() {
			if (!s)
				return;
			const std::string base = path.empty() ? scoreFileName(s->title) : system::getStem(path);
			const std::string folder = system::join(path.empty() ? system::getTempDirectory() : system::getDirectory(path), base + " midi");
			system::createDirectories(folder);
			const std::vector<score::MidiFile> files = score::midiFiles(*s, base);
			bool good = !files.empty();
			for (size_t i = 0; i < files.size(); ++i) {
				std::ofstream file(system::join(folder, files[i].name).c_str(), std::ios::binary);
				file << files[i].bytes;
				file.close();
				good = good && file;
			}
			if (good)
				system::openDirectory(folder);
		}, !s));
		// The own clock: only with no cable in CLK.
		const bool own = !m->inputs[ScoreModule::CLOCK_INPUT].isConnected();
		menu->addChild(createCheckMenuItem("Play (own clock)", own ? "" : "CLK has a cable", [=]() { return m->playOn.load(); }, [=]() { m->playOn = !m->playOn.load(); }, !own || !s));
		menu->addChild(createSubmenuItem("Start at", m->startBar.load() > 1 ? string::f("bar %d", m->startBar.load()) : "", [=](Menu* sub) {
			sub->addChild(createCheckMenuItem("The start of the song", "", [=]() { return m->startBar.load() == 1; }, [=]() { m->startBar = 1; }));
			if (!s)
				return;
			for (size_t e = 1; e < s->form.size(); ++e) {
				int bar = (int) std::floor(s->form[e].start / s->barBeats() + score::EPS) + 1;
				sub->addChild(createCheckMenuItem(s->entryName((int) e), string::f("bar %d", bar),
					[=]() { return m->startBar.load() == bar; }, [=]() { m->startBar = bar; }));
			}
		}));
		// For listening: repeat one section, and hear some lanes only. These are not saved in the patch.
		menu->addChild(createCheckMenuItem("Loop the section that plays", "", [=]() { return m->loopOn.load(); }, [=]() { m->loopOn = !m->loopOn.load(); }));
		const std::vector<int> lanes = s ? score::muteLanes(*s) : std::vector<int>();
		const auto laneMenu = [=](std::atomic<uint64_t>* bits) {
			return [=](Menu* sub) {
				for (size_t i = 0; i < lanes.size(); ++i) {
					const score::Lane& lane = s->lanes[lanes[i]];
					const int out = lane.out;
					sub->addChild(createCheckMenuItem(lane.name, string::f("out %d", out + 1),
						[=]() { return (bool) ((bits->load() >> out) & 1); }, [=]() { ScoreModule::flip(*bits, out); }));
				}
			};
		};
		const auto countText = [](uint64_t bits) {
			int n = 0;
			for (; bits; bits >>= 1)
				n += (int) (bits & 1);
			return n ? string::f("%d", n) : std::string();
		};
		menu->addChild(createSubmenuItem("Mute", countText(m->muteBits.load()), laneMenu(&m->muteBits), lanes.empty()));
		menu->addChild(createSubmenuItem("Solo", countText(m->soloBits.load()), laneMenu(&m->soloBits), lanes.empty()));
		menu->addChild(createMenuItem("All lanes on (no mute, no solo)", "", [=]() {
			m->muteBits = 0;
			m->soloBits = 0;
		}, !m->muteBits.load() && !m->soloBits.load()));
		menu->addChild(createCheckMenuItem("Show the notes of the lanes on the display", "", [=]() { return m->laneView.load(); }, [=]() { m->laneView = !m->laneView.load(); }));
		// Other seeds for the `gen` lines of the score: other themes or other chords, with no change of the file.
		const int themeShift = m->themeShift.load();
		const int chordShift = m->chordShift.load();
		menu->addChild(createSubmenuItem("Seeds of the themes and chords", themeShift || chordShift ? string::f("T+%d C+%d", themeShift, chordShift) : "", [=](Menu* sub) {
			int themeLines = 0;
			int chordLines = 0;
			{
				std::lock_guard<std::mutex> lock(m->mutex);
				score::countSeedLines(m->text, themeLines, chordLines);
			}
			sub->addChild(createMenuLabel(string::f("The score has %d theme lines and %d chords lines with gen", themeLines, chordLines)));
			sub->addChild(createMenuItem("Next themes (theme seed shift + 1)", string::f("%d", themeShift), [=]() { m->themeShift = std::min(SCORE_SEED_SHIFT_MAX, m->themeShift.load() + 1); }, !themeLines));
			sub->addChild(createMenuItem("Themes before (theme seed shift - 1)", "", [=]() { m->themeShift = std::max(0, m->themeShift.load() - 1); }, !themeLines || themeShift <= 0));
			sub->addChild(createMenuItem("Next chords (chord seed shift + 1)", string::f("%d", chordShift), [=]() { m->chordShift = std::min(SCORE_SEED_SHIFT_MAX, m->chordShift.load() + 1); }, !chordLines));
			sub->addChild(createMenuItem("Chords before (chord seed shift - 1)", "", [=]() { m->chordShift = std::max(0, m->chordShift.load() - 1); }, !chordLines || chordShift <= 0));
			sub->addChild(createMenuItem("The seeds of the file (no shift)", "", [=]() {
				m->themeShift = 0;
				m->chordShift = 0;
			}, !themeShift && !chordShift));
			// The file gets the seeds that play. Then the shifts are 0, and the music is the same.
			sub->addChild(createMenuItem("Write these seeds into the score file", "", [=]() {
				std::string content;
				if (path.empty() || !readText(path, content))
					return;
				const std::string changed = score::shiftSeeds(content, m->themeShift.load(), m->chordShift.load());
				std::ofstream file(path.c_str(), std::ios::binary);
				file << changed;
				file.close();
				if (!file)
					return;
				m->themeShift = 0;
				m->chordShift = 0;
				m->reloadRequest = true;
			}, path.empty() || (!themeShift && !chordShift)));
		}, !s));
		// A melody that you played becomes a theme line. The key and the meter of the score give the degrees.
		menu->addChild(createMenuItem("Make a theme line from a MIDI file", "", [=]() {
			if (!s)
				return;
			const std::string folder = path.empty() ? asset::user("") : system::getDirectory(path);
			// The name of a filter must not contain a comma or a colon: osdialog stops Rack if it does.
			osdialog_filters* filters = osdialog_filters_parse("MIDI file:mid,MID,midi,MIDI");
			char* chosen = osdialog_file(OSDIALOG_OPEN, folder.c_str(), nullptr, filters);
			osdialog_filters_free(filters);
			if (!chosen)
				return;
			const std::string midiPath = chosen;
			std::free(chosen);
			std::string bytes;
			std::string result;
			if (!readText(midiPath, bytes))
				result = "Cannot read the file.";
			else {
				const score::MidiTheme theme = score::themeFromMidi(bytes, score::themeNameFor(system::getStem(midiPath)), s->root, s->scale, s->meterN, s->meterD);
				if (!theme.ok)
					result = "No theme: " + theme.error + ".";
				else {
					glfwSetClipboardString(APP->window->win, (theme.line + "\n").c_str());
					result = "The theme line is on the clipboard. Paste it into the score file.\n\n" + theme.line;
					for (size_t i = 0; i < theme.notes.size(); ++i)
						result += "\n\nNote: " + theme.notes[i] + ".";
				}
			}
			osdialog_message(OSDIALOG_INFO, OSDIALOG_OK, result.c_str());
		}, !s));
		menu->addChild(createSubmenuItem("Score file number", string::f("%d", m->fileNumber.load()), [=](Menu* sub) {
			for (int n = 1; n <= SCORE_FILES; ++n) {
				sub->addChild(createCheckMenuItem(n == 1 ? "1 (patch name + .score)" : string::f("%d (patch name + .%d.score)", n, n), "",
					[=]() { return m->fileNumber.load() == n; }, [=]() { m->fileNumber = n; }));
			}
		}));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelScore = createModel<ScoreModule, ScoreWidget>("Songz");
