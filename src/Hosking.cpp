#include "plugin.hpp"
#include "EpUi.hpp"
#include "HoskingShared.hpp"

#include <atomic>

// Hosking: four-track melody sequencer.
// The panel has one set of ten knobs. They edit the track that is selected in the display.
// Each track has its own ten real Rack parameters, so patch save, MIDI mapping, and
// randomize work for all four tracks.
// Hosking CV expanders directly to the right can change the values of a track with voltages.
// Hosking MIDI expanders show the notes on a piano roll.
// A Hosking Snap expander saves the values in use in slots. While a slot plays, its values
// replace the knobs and the voltages (see HoskingOverride in HoskingShared.hpp).

// Tells Hosking that a track control changed. See Hosking::applyToAllTracks().
static void hoskingControlChanged(engine::Module* module, int paramId, float before);

// A track control that reports each change that comes through the control: a knob turn,
// a typed value, a reset of the knob, or a MIDI map. Hosking uses the report for ALL mode.
// Rack undo, randomize, and patch load set the value directly, so they give no report.
template <class TBase>
struct HoskingTrackQuantity : TBase {
	float current() {
		return this->module ? this->module->params[this->paramId].getValue() : 0.f;
	}
	void setValue(float value) override {
		float before = current();
		TBase::setValue(value);
		hoskingControlChanged(this->module, this->paramId, before);
	}
	void reset() override {
		float before = current();
		TBase::reset();
		hoskingControlChanged(this->module, this->paramId, before);
	}
	void setDisplayValueString(std::string s) override {
		float before = current();
		TBase::setDisplayValueString(s);
		hoskingControlChanged(this->module, this->paramId, before);
	}
};

// True if the V1 and G1 outputs carry all four tracks. See Hosking::mergedOutput.
static bool hoskingOutputsMerged(engine::Module* module);

// Name of the V1 or G1 output in the tooltip. The name changes with the output mode.
struct HoskingFirstOutputInfo : PortInfo {
	std::string mergedName;
	std::string getName() override {
		return hoskingOutputsMerged(module) ? mergedName : PortInfo::getName();
	}
};

struct Hosking : HoskingHostBase {
	typedef HoskingTrackQuantity<ParamQuantity> TrackQuantity;
	typedef HoskingTrackQuantity<SwitchQuantity> TrackSwitchQuantity;

	// The ten controls of one track, in the order of the display rows and the knobs.
	enum TrackParam {
		SEED = HOSKING_SEED,
		STEPS = HOSKING_STEPS,
		DENSITY = HOSKING_DENSITY,
		DIFFERENCE = HOSKING_DIFFERENCE,
		AR = HOSKING_AR,
		DISPERSION = HOSKING_DISPERSION,
		TEMPO = HOSKING_TEMPO,
		TRANSPOSE = HOSKING_TRANSPOSE,
		SHIFT = HOSKING_SHIFT,
		VARIATION = HOSKING_VARIATION,
		PARAMS_PER_TRACK = HOSKING_PARAMS_PER_TRACK
	};
	enum ParamId {
		// The ten controls of each track are first (see paramId()). Then one mute switch for each track.
		MUTE_PARAM = hosking::TRACK_COUNT * PARAMS_PER_TRACK,
		PARAMS_LEN = MUTE_PARAM + hosking::TRACK_COUNT
	};
	enum InputId {
		CLOCK_INPUT,
		RESET_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		VOCT_OUTPUT,                                      // 4 outputs, one for each track
		GATE_OUTPUT = VOCT_OUTPUT + hosking::TRACK_COUNT, // 4 outputs, one for each track
		OUTPUTS_LEN = GATE_OUTPUT + hosking::TRACK_COUNT
	};
	enum LightId {
		LIGHTS_LEN
	};

	// Density, difference, AR, dispersion, and variation move in steps of 0.05.
	// Their parameters hold whole numbers, and 20 units = 1.0.
	static constexpr float UNITS = 20.f;

	static int paramId(int track, int which) {
		return hoskingParamId(track, which);
	}

	// The engine is in HoskingHostBase, so the expanders can read it.
	dsp::SchmittTrigger clockTrigger;
	dsp::SchmittTrigger resetTrigger;
	dsp::ClockDivider settingsDivider;

	// Set from the menu and the display (interface thread), read in process() (audio thread).
	// The root note and the scale (root, scaleIndex) are in HoskingHostBase.
	// Poly channels of each track. 1 = mono.
	std::atomic<int> voiceCount[hosking::TRACK_COUNT];
	std::atomic<int> selectedTrack{0};
	// Menu item "Outputs". True: V1 and G1 carry all four tracks, one channel for each track,
	// and each track is mono. V2 to V4 and G2 to G4 continue to carry one track each.
	std::atomic<bool> mergedOutput{false};

	// ALL mode: a change of a value on one track makes the same change on the other tracks.
	// Set with setAllTracks().
	std::atomic<bool> allTracks{false};
	// True while Rack resets all the controls of the module. Then each track goes to its default.
	std::atomic<bool> allSuspended{false};
	// ALL mode: the value that a track would have if the knob range had no limits.
	// With this value, a track that stopped at a limit returns to its correct distance from the others.
	std::atomic<float> allTarget[hosking::TRACK_COUNT][PARAMS_PER_TRACK];
	std::atomic<bool> allTargetKnown[hosking::TRACK_COUNT][PARAMS_PER_TRACK];
	// ALL mode: the values of the other tracks before the change, for Rack undo. See takeAllUndo().
	std::atomic<float> allUndoOld[hosking::TRACK_COUNT][PARAMS_PER_TRACK];
	std::atomic<bool> allUndoLogged[hosking::TRACK_COUNT][PARAMS_PER_TRACK];
	std::atomic<bool> allUndoPending{false};

	// The values in use (inUse, modulated, and the Hosking Snap items) are in HoskingHostBase.

	// Hosking Snap (audio thread only). `wantedSlot` is what the Snap asked for, and `playedSlot`
	// is what plays. They are different while Hosking waits for the next clock.
	HoskingOverride wantedSlot;
	HoskingOverride playedSlot;
	// A clock pulse that waits for its HOSKING_SNAP_CLOCK_DELAY. 0 = none.
	int clockDelay = 0;
	// To find out if the clock runs: samples since the last clock pulse, and from the pulse before to the last pulse.
	bool clockSeen = false;
	float sinceClock = 0.f;
	float clockPeriod = 0.f;
	float sampleRate = 48000.f;

	void configureMenuCommands();

	Hosking() {
		menuChoice("Root note", root, hosking::rootNames());
		Labels scales;
		for (const auto& scale : hosking::scaleDefinitions()) scales.emplace_back(scale.name);
		menuChoice("Scale", scaleIndex, scales);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			voiceCount[t] = 1;
			menuNumber(string::f("Track %d poly channels", t + 1), voiceCount[t], 1, hosking::MAX_VOICES);
		}
		menuChoice("Outputs", mergedOutput, {"One track for each jack", "All tracks on V1 and G1"});
		menuSetting("Knobs change all tracks", 0, 1, [this]() { return allTracks.load(); },
			[this](int v) { setAllTracks(v); }, {"Off", "On"});
		menuSetting("Selected track", 1, hosking::TRACK_COUNT, [this]() { return selectedTrack.load() + 1; },
			[this](int v) { selectedTrack = v - 1; });
		configureMenuCommands();
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			std::string track = string::f("Track %d ", t + 1);
			snap(configParam<TrackQuantity>(paramId(t, SEED), hosking::MIN_SEED, hosking::MAX_SEED, 5000.f, track + "seed"));
			snap(configParam<TrackQuantity>(paramId(t, STEPS), 1.f, hosking::MAX_STEPS, 16.f, track + "steps"));
			snap(configParam<TrackQuantity>(paramId(t, DENSITY), 0.f, UNITS, hosking::DEFAULT_DENSITY * UNITS, track + "density", "", 0.f, 1.f / UNITS));
			snap(configParam<TrackQuantity>(paramId(t, DIFFERENCE), -UNITS, UNITS, 10.f, track + "difference", "", 0.f, 1.f / UNITS));
			snap(configParam<TrackQuantity>(paramId(t, AR), -18.f, 18.f, 0.f, track + "AR", "", 0.f, 1.f / UNITS));
			snap(configParam<TrackQuantity>(paramId(t, DISPERSION), 0.f, UNITS, 10.f, track + "dispersion", "", 0.f, 1.f / UNITS));
			configSwitch<TrackSwitchQuantity>(paramId(t, TEMPO), 0.f, hosking::TEMPO_COUNT - 1, 2.f, track + "tempo", {"x1/4", "x1/2", "x1", "x2", "x4"});
			snap(configParam<TrackQuantity>(paramId(t, TRANSPOSE), hosking::MIN_TRANSPOSE, hosking::MAX_TRANSPOSE, 0.f, track + "transpose", " scale degrees"));
			snap(configParam<TrackQuantity>(paramId(t, SHIFT), hosking::MIN_SHIFT, hosking::MAX_SHIFT, 0.f, track + "shift", " steps"));
			snap(configParam<TrackQuantity>(paramId(t, VARIATION), 0.f, UNITS, 0.f, track + "variation", "", 0.f, 1.f / UNITS));
			// The mute is a real parameter: Rack saves it, and you can map it to MIDI.
			// Randomize does not change it.
			configSwitch(MUTE_PARAM + t, 0.f, 1.f, 0.f, string::f("Track %d", t + 1), {"Playing (click to mute)", "Muted (click to play)"});
			getParamQuantity(MUTE_PARAM + t)->randomizeEnabled = false;
		}
		configInput(CLOCK_INPUT, "Clock");
		configInput(RESET_INPUT, "Reset");
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			configOutput(VOCT_OUTPUT + t, string::f("Track %d V/oct", t + 1));
			configOutput(GATE_OUTPUT + t, string::f("Track %d gate", t + 1));
		}
		configOutput<HoskingFirstOutputInfo>(VOCT_OUTPUT, "Track 1 V/oct")->mergedName = "Tracks 1 to 4 V/oct (channel = track)";
		configOutput<HoskingFirstOutputInfo>(GATE_OUTPUT, "Track 1 gate")->mergedName = "Tracks 1 to 4 gate (channel = track)";
		// Read the knobs and the expander 1500 times each second at 48 kHz.
		// That is fast for the hand and light for the CPU.
		settingsDivider.setDivision(32);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < PARAMS_PER_TRACK; ++i) {
				allTarget[t][i] = 0.f;
				allTargetKnown[t][i] = false;
				allUndoOld[t][i] = 0.f;
				allUndoLogged[t][i] = false;
			}
		}
		syncSettings();
	}

	void setAllTracks(bool on) {
		allTracks = on;
		forgetAllTargets();
	}

	// Use this after the values changed with no report (patch load, randomize, a mode change).
	void forgetAllTargets() {
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < PARAMS_PER_TRACK; ++i)
				allTargetKnown[t][i] = false;
		}
	}

	// ALL mode. A control of one track changed from `before` to `after`.
	// Make the same change on the other three tracks.
	// A track that comes to the end of the knob range stops there. Its target continues to
	// move, so the track starts to move again at the correct point when the change goes back.
	void applyToAllTracks(int track, int which, float before, float after) {
		if (!allTracks || allSuspended)
			return;
		float delta = std::round(after) - std::round(before);
		if (delta == 0.f)
			return;
		// This track now has a value that came from its control, so its old target is not valid.
		allTargetKnown[track][which] = false;
		ParamQuantity* quantity = paramQuantities[paramId(track, which)];
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (t == track)
				continue;
			Param& param = params[paramId(t, which)];
			float current = param.getValue();
			float target = allTarget[t][which];
			// Start from the value on the track if there is no target, or if something
			// other than ALL mode changed the value (for example Rack undo).
			if (!allTargetKnown[t][which] || math::clamp(target, quantity->minValue, quantity->maxValue) != current)
				target = current;
			target += delta;
			allTarget[t][which] = target;
			allTargetKnown[t][which] = true;
			float next = math::clamp(target, quantity->minValue, quantity->maxValue);
			if (next == current)
				continue;
			if (!allUndoLogged[t][which]) {
				allUndoOld[t][which] = current;
				allUndoLogged[t][which] = true;
			}
			allUndoPending = true;
			param.setValue(next);
		}
	}

	// For Rack undo. If ALL mode changed this value since the last call, this gives the
	// value from before the change and returns true.
	bool takeAllUndo(int track, int which, float& oldValue) {
		if (!allUndoLogged[track][which].exchange(false))
			return false;
		oldValue = allUndoOld[track][which];
		return true;
	}

	static void snap(ParamQuantity* quantity) {
		quantity->snapEnabled = true;
	}

	hosking::TrackSettings trackSettings(const int* units) {
		hosking::TrackSettings s;
		s.seed = units[SEED];
		s.steps = units[STEPS];
		s.density = units[DENSITY] / (double) UNITS;
		s.difference = units[DIFFERENCE] / (double) UNITS;
		s.ar = units[AR] / (double) UNITS;
		s.dispersion = units[DISPERSION] / (double) UNITS;
		s.tempo = units[TEMPO];
		s.transpose = units[TRANSPOSE];
		s.shift = units[SHIFT];
		s.variation = units[VARIATION] / (double) UNITS;
		return s;
	}

	// Add the voltages of the Hosking CV expanders to the right of this module.
	// 10 V moves a value through its full range. The voltage adds to the knob value.
	void readExpanders(float offset[hosking::TRACK_COUNT][PARAMS_PER_TRACK], bool active[hosking::TRACK_COUNT][PARAMS_PER_TRACK]) {
		Module* expander = rightExpander.module;
		for (int n = 0; n < HOSKING_MAX_CHAIN && hoskingIsExpander(expander); ++n, expander = expander->rightExpander.module) {
			// A Hosking MIDI expander in the row has no voltages. Continue to the next module.
			if (expander->model != modelHoskingCV)
				continue;
			HoskingCVBase* cv = static_cast<HoskingCVBase*>(expander);
			int knobTrack = hosking::clampValue((int) std::round(expander->params[HOSKING_CV_TRACK_PARAM].getValue()) - 1, 0, hosking::TRACK_COUNT - 1);
			for (int i = 0; i < PARAMS_PER_TRACK; ++i) {
				if (!expander->inputs[i].isConnected())
					continue;
				// A polyphonic cable gives channel N to track N. A mono cable goes to the track of the knob.
				int polyTracks = cv->polyTrackCount(i);
				int count = polyTracks ? polyTracks : 1;
				for (int c = 0; c < count; ++c) {
					int t = polyTracks ? c : knobTrack;
					ParamQuantity* quantity = paramQuantities[paramId(t, i)];
					offset[t][i] += expander->inputs[i].getVoltage(c) / 10.f * (quantity->maxValue - quantity->minValue);
					active[t][i] = true;
				}
			}
		}
	}

	// True if clock pulses come in at this time. If the clock stopped, a slot change of the
	// Hosking Snap must not wait for a clock.
	bool clockRuns() const {
		if (!clockSeen)
			return false;
		// With one pulse only, the rate is not known: wait 2 seconds.
		float limit = clockPeriod > 0.f ? 2.f * clockPeriod + 0.05f * sampleRate : 2.f * sampleRate;
		return sinceClock < limit;
	}

	// Read what the Hosking Snap asks for, and find out if it plays now.
	// `atClock` is true when a clock pulse is about to play.
	void readSnap(bool atClock) {
		HoskingSnapBase* snap = hoskingFindSnap(this);
		if (!snap) {
			wantedSlot = HoskingOverride();
			keptPending = false;  // only the panel of a Snap takes the undo data
		}
		else
			snap->wanted.read(wantedSlot);  // if a write is in progress, this keeps the last value
		bool same = wantedSlot == playedSlot;
		if (!same && (atClock || !wantedSlot.atClock || !clockRuns())) {
			playedSlot = wantedSlot;
			same = true;
		}
		slotWaits = !same;
	}

	// Send the knob, expander, and menu values to the engine. The engine makes a new sequence
	// only for a track that changed.
	// `atClock` is true when a clock pulse is about to play.
	// The knob value that gives `units` in use when the Hosking CV voltage adds `offset`.
	// Without a voltage, this is `units`. The result is a whole number in the range of the knob.
	static float knobFor(int units, float offset, const ParamQuantity* quantity) {
		const float nearest = math::clamp(std::round(units - offset), quantity->minValue, quantity->maxValue);
		const float tries[3] = {nearest, nearest - 1.f, nearest + 1.f};
		for (float knob : tries) {
			if (knob >= quantity->minValue && knob <= quantity->maxValue && std::round(knob + offset) == units)
				return knob;
		}
		return nearest;
	}

	// A track went from a Snap slot to live, and the Snap asks to continue from the slot
	// (HoskingOverride::keep). Set the knobs of that track to the values of the slot, so that
	// the track plays the same values as before. If no slot plays after the change, the root
	// note and the scale of the slot also go to the menu settings.
	// `before` is what played until now. `offset` is the Hosking CV voltage for each knob.
	void keepSlot(const HoskingOverride& before, const float offset[hosking::TRACK_COUNT][PARAMS_PER_TRACK]) {
		if (before.slot < 0 || !playedSlot.keep)
			return;
		const bool slotOn = playedSlot.slot >= 0;
		// If the panel did not take the last undo data yet, do not write new undo data.
		const bool record = !keptPending;
		bool changed = false;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			const bool kept = before.track[t] && !(slotOn && playedSlot.track[t]);
			for (int i = 0; i < PARAMS_PER_TRACK; ++i) {
				const int id = paramId(t, i);
				const float oldValue = params[id].getValue();
				float newValue = oldValue;
				if (kept)
					newValue = knobFor(before.units[t][i], offset[t][i], paramQuantities[id]);
				if (record) {
					keptOld[t][i] = oldValue;
					keptNew[t][i] = newValue;
				}
				if (newValue != oldValue) {
					params[id].setValue(newValue);
					changed = true;
				}
			}
		}
		const int oldRoot = root;
		const int oldScale = scaleIndex;
		int newRoot = oldRoot;
		int newScale = oldScale;
		if (before.key && !slotOn) {
			newRoot = hosking::clampValue(before.root, 0, 11);
			newScale = hosking::clampValue(before.scaleIndex, 0, (int) hosking::scaleDefinitions().size() - 1);
			root = newRoot;
			scaleIndex = newScale;
			changed = changed || newRoot != oldRoot || newScale != oldScale;
		}
		if (record && changed) {
			keptOldRoot = oldRoot;
			keptOldScale = oldScale;
			keptNewRoot = newRoot;
			keptNewScale = newScale;
			keptPending = true;
		}
	}

	void syncSettings(bool atClock = false) {
		const HoskingOverride before = playedSlot;
		readSnap(atClock);
		float offset[hosking::TRACK_COUNT][PARAMS_PER_TRACK] = {};
		bool active[hosking::TRACK_COUNT][PARAMS_PER_TRACK] = {};
		readExpanders(offset, active);
		keepSlot(before, offset);
		const bool slotOn = playedSlot.slot >= 0;
		const bool slotKey = slotOn && playedSlot.key;

		hosking::GlobalSettings global;
		global.root = slotKey ? playedSlot.root : root.load();
		global.scaleIndex = slotKey ? playedSlot.scaleIndex : scaleIndex.load();
		global = global.clamped();
		engine.setGlobal(global);
		rootInUse = global.root;
		scaleInUse = global.scaleIndex;
		slotInUse = playedSlot.slot;
		keyFromSlot = slotKey;
		// With all tracks on V1 and G1, each track is mono: one channel is one track.
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			engine.setVoiceCount(t, mergedOutput ? 1 : voiceCount[t].load());

		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			// A slot that plays on this track replaces the knobs and the voltages of the track.
			const bool fromSlot = slotOn && playedSlot.track[t];
			slotPlays[t] = fromSlot;
			int units[PARAMS_PER_TRACK];
			for (int i = 0; i < PARAMS_PER_TRACK; ++i) {
				ParamQuantity* quantity = paramQuantities[paramId(t, i)];
				float value = fromSlot ? (float) playedSlot.units[t][i] : params[paramId(t, i)].getValue() + offset[t][i];
				value = math::clamp(std::round(value), quantity->minValue, quantity->maxValue);
				units[i] = (int) value;
				inUse[t][i] = value;
				modulated[t][i] = active[t][i] && !fromSlot;
			}
			engine.setTrack(t, trackSettings(units));
			engine.setMuted(t, params[MUTE_PARAM + t].getValue() > 0.5f);
		}
	}

	// Play one clock pulse. A slot change of the Hosking Snap that waited for the clock occurs
	// here, before the step plays.
	void playClock() {
		syncSettings(true);
		engine.clockPulse();
	}

	void process(const ProcessArgs& args) override {
		sampleRate = args.sampleRate;
		if (settingsDivider.process())
			syncSettings();
		engine.processTime(args.sampleTime);

		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 2.f))
			engine.resetPulse();
		sinceClock = std::min(sinceClock + 1.f, 1e9f);
		if (clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 2.f)) {
			// The time between two pulses is known only if the clock did not stop between them.
			clockPeriod = clockRuns() ? sinceClock : 0.f;
			clockSeen = true;
			sinceClock = 0.f;
			// With a Hosking Snap that changes slots at the clock, play the pulse a moment later
			// (see HOSKING_SNAP_CLOCK_DELAY). The wait is the same for each pulse.
			bool late = false;
			if (HoskingSnapBase* snap = hoskingFindSnap(this)) {
				HoskingOverride asked;
				late = snap->wanted.read(asked) ? asked.atClock : wantedSlot.atClock;
			}
			clockDelay = late ? HOSKING_SNAP_CLOCK_DELAY : 0;
			if (!late)
				playClock();
		}
		else if (clockDelay > 0 && --clockDelay == 0) {
			playClock();
		}

		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			int channels = engine.voiceCounts[t];
			outputs[VOCT_OUTPUT + t].setChannels(channels);
			outputs[GATE_OUTPUT + t].setChannels(channels);
			for (int c = 0; c < channels; ++c) {
				outputs[VOCT_OUTPUT + t].setVoltage(engine.voicePitchVolts[t][c], c);
				outputs[GATE_OUTPUT + t].setVoltage(engine.voiceGates[t][c] ? 10.f : 0.f, c);
			}
		}
		// All tracks on V1 and G1: channel 1 is track 1, channel 2 is track 2, and so on.
		// There are always four channels. A muted or silent track keeps its channel, with the gate low.
		// The engine is mono here (see syncSettings), so voice 0 is the note of the track.
		bool allMono = true;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			allMono = allMono && engine.voiceCounts[t] == 1;
		if (mergedOutput && allMono) {
			outputs[VOCT_OUTPUT].setChannels(hosking::TRACK_COUNT);
			outputs[GATE_OUTPUT].setChannels(hosking::TRACK_COUNT);
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				outputs[VOCT_OUTPUT].setVoltage(engine.voicePitchVolts[t][0], t);
				outputs[GATE_OUTPUT].setVoltage(engine.voiceGates[t][0] ? 10.f : 0.f, t);
			}
		}
	}

	void onReset(const ResetEvent& e) override {
		// Rack resets each control here. Each track must go to its own default.
		allSuspended = true;
		Module::onReset(e);
		allSuspended = false;
		root = hosking::DEFAULT_ROOT;
		scaleIndex = hosking::DEFAULT_SCALE_INDEX;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			voiceCount[t] = 1;
		selectedTrack = 0;
		mergedOutput = false;
		setAllTracks(false);
		engine.clearTransport();
		refreshMenus();
		syncSettings();
	}

	void onRandomize(const RandomizeEvent& e) override {
		Module::onRandomize(e);
		forgetAllTargets();
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpPanelModule::dataToJson();
		json_object_set_new(rootJ, "root", json_integer(root));
		json_object_set_new(rootJ, "scaleIndex", json_integer(scaleIndex));
		json_t* voicesJ = json_array();
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			json_array_append_new(voicesJ, json_integer(voiceCount[t]));
		json_object_set_new(rootJ, "voiceCounts", voicesJ);
		json_object_set_new(rootJ, "selectedTrack", json_integer(selectedTrack));
		json_object_set_new(rootJ, "allTracks", json_boolean(allTracks));
		json_object_set_new(rootJ, "mergedOutput", json_boolean(mergedOutput));
		// The position in the loop is not saved: the data of the patch must not change while the
		// clock runs. (RackMCP refuses an edit when the patch data changed after its last look.)
		// A loaded patch starts at step 1, the same as after a reset.
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpPanelModule::dataFromJson(rootJ);
		if (!rootJ)
			return;
		json_t* value = NULL;
		if ((value = json_object_get(rootJ, "root")))
			root = hosking::clampValue((int) json_integer_value(value), 0, 11);
		if ((value = json_object_get(rootJ, "scaleIndex")))
			scaleIndex = hosking::clampValue((int) json_integer_value(value), 0, (int) hosking::scaleDefinitions().size() - 1);
		// Patches from version 0.8 and earlier have one "voiceCount" for all tracks.
		// Each track gets that value.
		if ((value = json_object_get(rootJ, "voiceCounts")) && json_is_array(value)) {
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				json_t* countJ = json_array_get(value, t);
				voiceCount[t] = countJ ? hosking::clampValue((int) json_integer_value(countJ), 1, hosking::MAX_VOICES) : 1;
			}
		}
		else if ((value = json_object_get(rootJ, "voiceCount"))) {
			int count = hosking::clampValue((int) json_integer_value(value), 1, hosking::MAX_VOICES);
			for (int t = 0; t < hosking::TRACK_COUNT; ++t)
				voiceCount[t] = count;
		}
		if ((value = json_object_get(rootJ, "selectedTrack")))
			selectedTrack = hosking::clampValue((int) json_integer_value(value), 0, hosking::TRACK_COUNT - 1);
		value = json_object_get(rootJ, "allTracks");
		setAllTracks(value && json_is_true(value));
		value = json_object_get(rootJ, "mergedOutput");
		mergedOutput = value && json_is_true(value);
		syncSettings();
		// Older patches have "clockCount" (the position in the loop). It is not in use.
	}
};

constexpr float Hosking::UNITS;

static bool hoskingOutputsMerged(engine::Module* module) {
	Hosking* m = static_cast<Hosking*>(module);
	return m && m->mergedOutput;
}

static void hoskingControlChanged(engine::Module* module, int paramId, float before) {
	Hosking* m = static_cast<Hosking*>(module);
	if (!m || paramId < 0 || paramId >= Hosking::MUTE_PARAM)
		return;
	m->applyToAllTracks(paramId / Hosking::PARAMS_PER_TRACK, paramId % Hosking::PARAMS_PER_TRACK, before, m->params[paramId].getValue());
}

// ---------------------------------------------------------------------------
// Panel layout (pixels; the panel is 420 x 380, which is 28 HP)
// The display is at the left. The ten knobs are in two columns at the right of the display,
// in the order of the display rows. All the jacks are in one row at the bottom.
// ---------------------------------------------------------------------------

static const float HOSKING_KNOB_X[2] = {343.f, 391.f};
static const float HOSKING_KNOB_Y = 71.f;           // top row of knobs
static const float HOSKING_KNOB_STEP = 52.f;        // from one row of knobs to the next
static const float HOSKING_KNOB_LABEL_RISE = 24.f;  // from the centre of a knob up to its label
static const float HOSKING_JACK_X = 30.f;           // first jack of the row
static const float HOSKING_JACK_STEP = 40.f;
static const float HOSKING_JACK_Y = 345.f;
static const float HOSKING_JACK_LABEL_Y = 324.f;

// Places in the row of jacks: CLK, RST, then V and G of track 1, V and G of track 2, and so on.
static const int HOSKING_CLOCK_SLOT = 0;
static const int HOSKING_RESET_SLOT = 1;
static inline int hoskingVoctSlot(int track) {
	return 2 + 2 * track;
}
static inline int hoskingGateSlot(int track) {
	return 3 + 2 * track;
}
static const int HOSKING_JACK_SLOTS = 2 + 2 * hosking::TRACK_COUNT;

static inline Vec hoskingKnobPos(int which) {
	return Vec(HOSKING_KNOB_X[which % 2], HOSKING_KNOB_Y + (which / 2) * HOSKING_KNOB_STEP);
}

static inline Vec hoskingJackPos(int slot) {
	return Vec(HOSKING_JACK_X + slot * HOSKING_JACK_STEP, HOSKING_JACK_Y);
}

struct HoskingLabels : EpPanelArtwork {
	Hosking* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;

		// Plate behind the eight outputs (the same as on the other modules of the plugin).
		epDrawOutputPlate(args.vg, colors.outputPlate, hoskingJackPos(hoskingVoctSlot(0)).x, hoskingJackPos(HOSKING_JACK_SLOTS - 1).x, HOSKING_JACK_LABEL_Y);

		nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, colors.label);
		nvgFontSize(args.vg, 15);
		nvgText(args.vg, box.size.x / 2.f, 20, "hosking", nullptr);
		nvgFontSize(args.vg, 10);
		for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i) {
			Vec pos = hoskingKnobPos(i);
			nvgText(args.vg, pos.x, pos.y - HOSKING_KNOB_LABEL_RISE, HOSKING_PARAM_LABELS[i], nullptr);
		}
		// With all tracks on V1 and G1, the labels of those two jacks show it.
		bool merged = module && module->mergedOutput;
#ifdef HOSKING_PREVIEW_MERGED
		// Build with -DHOSKING_PREVIEW_MERGED to see these labels in a Rack screenshot (no module).
		merged = merged || !module;
#endif
		nvgText(args.vg, hoskingJackPos(HOSKING_CLOCK_SLOT).x, HOSKING_JACK_LABEL_Y, "CLK", nullptr);
		nvgText(args.vg, hoskingJackPos(HOSKING_RESET_SLOT).x, HOSKING_JACK_LABEL_Y, "RST", nullptr);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			std::string voct = string::f("V%d", t + 1);
			std::string gate = string::f("G%d", t + 1);
			if (merged && t == 0) {
				voct = "V1-4";
				gate = "G1-4";
			}
			nvgText(args.vg, hoskingJackPos(hoskingVoctSlot(t)).x, HOSKING_JACK_LABEL_Y, voct.c_str(), nullptr);
			nvgText(args.vg, hoskingJackPos(hoskingGateSlot(t)).x, HOSKING_JACK_LABEL_Y, gate.c_str(), nullptr);
		}
	}
};

// Knob of one track. The pointer has the colour of the track.
// While an expander input changes the value, or a Hosking Snap slot plays on the track, a blue
// arc goes from the knob setting to the value in use, over a faint line of the full travel.
struct HoskingKnob : EpColorKnob {
	int track = 0;
	int which = 0;
#ifdef HOSKING_PREVIEW_VALUES
	bool previewTurned = false;
#endif

	NVGcolor pointerColor() override {
		return hoskingShade(hoskingTrackColor(track), 1.f);
	}

	void draw(const DrawArgs& args) override {
#ifdef HOSKING_PREVIEW_VALUES
		// Build with -DHOSKING_PREVIEW_VALUES to see sample values in a Rack screenshot (no module).
		// The knobs then point to the sample values of track 3 (see HoskingDisplay::value()).
		if (!module) {
			static const float travel[Hosking::PARAMS_PER_TRACK] = {0.5f, 0.11f, 0.7f, 0.78f, 0.5f, 0.5f, 0.25f, 0.79f, 0.5f, 0.f};
			float angle = math::rescale(travel[which], 0.f, 1.f, minAngle, maxAngle);
			if (!previewTurned) {
				Vec centre = sw->box.getCenter();
				tw->identity();
				tw->translate(centre);
				tw->rotate(angle);
				tw->translate(centre.neg());
				fb->setDirty();
				previewTurned = true;
			}
			RoundBlackKnob::draw(args);
			Vec c = box.size.div(2);
			nvgSave(args.vg);
			nvgTranslate(args.vg, c.x, c.y);
			nvgRotate(args.vg, angle);
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, -0.9f, -c.y, 1.8f, c.y, 0.5f);
			nvgFillColor(args.vg, pointerColor());
			nvgFill(args.vg);
			nvgRestore(args.vg);
			return;
		}
#endif
		EpColorKnob::draw(args);
		// Knob setting and value in use, as fractions of the travel.
		float setting = 0.f;
		float used = 0.f;
		Hosking* m = dynamic_cast<Hosking*>(module);
		ParamQuantity* quantity = getParamQuantity();
		if (m && quantity && quantity->getRange() != 0.f && (m->modulated[track][which] || m->slotPlays[track])) {
			float lo = quantity->getMinValue();
			float hi = quantity->getMaxValue();
			setting = math::clamp((quantity->getValue() - lo) / (hi - lo), 0.f, 1.f);
			used = math::clamp((m->inUse[track][which] - lo) / (hi - lo), 0.f, 1.f);
		}
#ifdef HOSKING_PREVIEW_MOD
		// Build with -DHOSKING_PREVIEW_MOD to see the modulation marks in a Rack screenshot (no module).
		else if (!m && (which == Hosking::STEPS || which == Hosking::DIFFERENCE || which == Hosking::VARIATION)) {
			setting = 0.5f;
			used = which == Hosking::STEPS ? 0.5f : (which == Hosking::DIFFERENCE ? 0.85f : 0.2f);
		}
#endif
		else {
			return;
		}
		epDrawKnobModulation(args.vg, this, setting, used);
	}
};

// LCD-style table of all four tracks.
// Click a track column (the number or the values) to select the track that the knobs edit.
// Click the M beside a track number to mute the track (see HoskingMuteSwitch).
// Click the word TRACK to start or stop ALL mode: the knobs then change all four tracks.
// Each track has its own colour. A value that an expander changes is white, and the display shows the value in use.
// The values of a track that a Hosking Snap slot plays are violet.
struct HoskingDisplay : Widget {
	Hosking* module = nullptr;

	// The display is 304 x 268 pixels.
	static constexpr float WIDTH = 304.f;
	static constexpr float HEIGHT = 268.f;
	static constexpr float FONT_SIZE = 19.f;
	static constexpr float LABEL_X = 9.f;
	static constexpr float COLUMN_START = 64.f;
	static constexpr float COLUMN_WIDTH = 60.f;
	static constexpr float HEADER_Y = 14.f;
	static constexpr float FIRST_ROW_Y = 39.f;
	static constexpr float ROW_HEIGHT = 24.f;
	static constexpr float HEADER_HEIGHT = 26.f;
	// In the header of each track, from the left edge of the column: the mute area (the M),
	// the gate dot, and the track number.
	static constexpr float MUTE_LEFT = 3.f;
	static constexpr float MUTE_WIDTH = 24.f;
	static constexpr float MUTE_X = 17.f;       // centre of the M
	static constexpr float GATE_X = 32.f;       // centre of the gate dot
	static constexpr float VALUE_MARGIN = 8.f;  // from the right edge of a value to the right edge of the column

	// Value in use, in knob units. With no module (module browser), show the defaults.
	float value(int track, int which) const {
		if (module)
			return module->inUse[track][which];
#ifdef HOSKING_PREVIEW_VALUES
		// Build with -DHOSKING_PREVIEW_VALUES to see sample values in a Rack screenshot (no module).
		static const float sample[hosking::TRACK_COUNT][Hosking::PARAMS_PER_TRACK] = {
			{5000, 16, 14, 10, 0, 10, 2, 0, 0, 0},
			{5000, 24, 11, 13, 0, 10, 2, 0, 0, 0},
			{5000, 8, 14, 11, 0, 10, 1, 4, 0, 0},
			{5000, 32, 14, 10, 0, 10, 3, 0, 0, 0}
		};
		return sample[track][which];
#endif
		static const float defaults[Hosking::PARAMS_PER_TRACK] = {5000, 16, hosking::DEFAULT_DENSITY * Hosking::UNITS, 10, 0, 10, 2, 0, 0, 0};
		return defaults[which];
	}

	static std::string valueText(int which, float value) {
		int whole = (int) std::round(value);
		switch (which) {
			case Hosking::SEED:
			case Hosking::STEPS:
				return string::f("%d", whole);
			case Hosking::TEMPO:
				return hosking::tempoLabel(whole);
			case Hosking::TRANSPOSE:
			case Hosking::SHIFT:
				return whole == 0 ? "0" : string::f("%+d", whole);
			default:
				return string::f("%.2f", whole / Hosking::UNITS);
		}
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
		Widget::draw(args);
	}

	// The text is drawn on the light layer, so it stays bright when the room lights are low.
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawText(args);
		Widget::drawLayer(args, layer);
	}

	void drawText(const DrawArgs& args) {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		const NVGcolor labelColor = nvgRGB(128, 136, 131);
		const NVGcolor background = nvgRGB(15, 19, 17);
		int selected = module ? module->selectedTrack.load() : 0;
		bool all = module && module->allTracks;
		bool previewMute[hosking::TRACK_COUNT] = {};
		bool previewGate[hosking::TRACK_COUNT] = {};
#ifdef HOSKING_PREVIEW_VALUES
		if (!module) {
			selected = 2;
			previewGate[0] = previewGate[2] = true;
		}
#endif
#ifdef HOSKING_PREVIEW_ALL
		// Build with -DHOSKING_PREVIEW_ALL to see ALL mode and a muted track in a Rack screenshot (no module).
		if (!module) {
			all = true;
			previewMute[2] = true;
		}
#endif

		// Highlight the selected track in its colour. In ALL mode, the other tracks have a weaker highlight.
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (t != selected && !all)
				continue;
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, COLUMN_START + t * COLUMN_WIDTH + 1.f, 3.f, COLUMN_WIDTH - 2.f, box.size.y - 6.f, 3.f);
			nvgFillColor(args.vg, hoskingShade(hoskingTrackColor(t), 1.f, t == selected ? 40 : 20));
			nvgFill(args.vg);
		}

		// Line below the header.
		nvgBeginPath(args.vg);
		nvgMoveTo(args.vg, 5.f, HEADER_HEIGHT);
		nvgLineTo(args.vg, box.size.x - 5.f, HEADER_HEIGHT);
		nvgStrokeColor(args.vg, nvgRGBA(128, 136, 131, 130));
		nvgStrokeWidth(args.vg, 0.8f);
		nvgStroke(args.vg);

		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, FONT_SIZE);
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		if (all) {
			// ALL mode: a bright box, so that you see that the knobs change all four tracks.
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, LABEL_X - 4.f, HEADER_Y - 10.f, 39.f, 20.f, 3.f);
			nvgFillColor(args.vg, nvgRGB(206, 212, 208));
			nvgFill(args.vg);
			nvgFillColor(args.vg, background);
			nvgText(args.vg, LABEL_X, HEADER_Y, "ALL", nullptr);
		}
		else {
			nvgFillColor(args.vg, labelColor);
			nvgText(args.vg, LABEL_X, HEADER_Y, "TRACK", nullptr);
		}
		nvgFillColor(args.vg, labelColor);
		for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i)
			nvgText(args.vg, LABEL_X, FIRST_ROW_Y + i * ROW_HEIGHT, HOSKING_PARAM_LABELS[i], nullptr);

		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			const HoskingColor& color = hoskingTrackColor(t);
			const NVGcolor bright = hoskingShade(color, 1.f);
			const NVGcolor dim = hoskingShade(color, 0.5f);
			float left = COLUMN_START + t * COLUMN_WIDTH;
			float right = left + COLUMN_WIDTH - VALUE_MARGIN;
			// The values of the track that the knobs edit are bright. The values of the other
			// tracks are dim. In ALL mode the knobs edit all four tracks, so all are bright.
			bool edited = t == selected || all;
			// A muted track is grey.
			bool muted = previewMute[t] || (module && module->params[Hosking::MUTE_PARAM + t].getValue() > 0.5f);
			const NVGcolor grey = nvgRGB(98, 103, 100);
			// Mute mark. Grey letter = the track plays. Red box = the track is muted.
			// The M is smaller than the other text, so that the track number stays the main mark.
			nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFontSize(args.vg, 10.5f);
			if (muted) {
				nvgBeginPath(args.vg);
				nvgRoundedRect(args.vg, left + MUTE_X - 5.75f, HEADER_Y - 6.75f, 11.5f, 13.5f, 2.f);
				nvgFillColor(args.vg, nvgRGB(232, 84, 70));
				nvgFill(args.vg);
				nvgFillColor(args.vg, background);
			}
			else {
				nvgFillColor(args.vg, grey);
			}
			nvgText(args.vg, left + MUTE_X, HEADER_Y, "M", nullptr);
			nvgFontSize(args.vg, FONT_SIZE);
			nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(args.vg, muted ? grey : bright);
			nvgText(args.vg, right, HEADER_Y, string::f("%d", t + 1).c_str(), nullptr);
			// Dot between the M and the track number while the gate of the track is high.
			if (previewGate[t] || (module && module->engine.outputs[t].gate)) {
				nvgBeginPath(args.vg);
				nvgCircle(args.vg, left + GATE_X, HEADER_Y, 3.7f);
				nvgFillColor(args.vg, bright);
				nvgFill(args.vg);
			}
			// A Hosking Snap slot plays on this track: the values are from the slot, not from the knobs.
			bool fromSlot = module && module->slotPlays[t];
#ifdef HOSKING_PREVIEW_SLOT
			// Build with -DHOSKING_PREVIEW_SLOT to see the slot colour in a Rack screenshot (no module).
			fromSlot = fromSlot || (!module && t < 2);
#endif
			for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i) {
				bool changed = module && module->modulated[t][i];
#ifdef HOSKING_PREVIEW_MOD
				changed = changed || (!module && t == 0 && (i == Hosking::STEPS || i == Hosking::DIFFERENCE || i == Hosking::VARIATION));
#endif
				if (muted)
					nvgFillColor(args.vg, grey);
				else if (fromSlot)
					nvgFillColor(args.vg, hoskingShade(HOSKING_SLOT_ON_DISPLAY, edited ? 1.f : 0.62f));
				else if (changed)
					nvgFillColor(args.vg, HOSKING_MOD_ON_DISPLAY);
				else
					nvgFillColor(args.vg, edited ? bright : dim);
				nvgText(args.vg, right, FIRST_ROW_Y + i * ROW_HEIGHT, valueText(i, value(t, i)).c_str(), nullptr);
			}
		}
	}

	// A click on a track column selects the track. A click on the word TRACK (or ALL) changes
	// the mode. A click on an M goes to the mute switch, which is above this display.
	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			if (e.pos.x >= COLUMN_START) {
				int track = (int) ((e.pos.x - COLUMN_START) / COLUMN_WIDTH);
				module->selectedTrack = hosking::clampValue(track, 0, hosking::TRACK_COUNT - 1);
				e.consume(this);
				return;
			}
			if (e.pos.y < HEADER_HEIGHT) {
				module->setAllTracks(!module->allTracks);
				e.consume(this);
				return;
			}
		}
		Widget::onButton(e);
	}
};

constexpr float HoskingDisplay::WIDTH;
constexpr float HoskingDisplay::HEIGHT;
constexpr float HoskingDisplay::FONT_SIZE;
constexpr float HoskingDisplay::LABEL_X;
constexpr float HoskingDisplay::COLUMN_START;
constexpr float HoskingDisplay::COLUMN_WIDTH;
constexpr float HoskingDisplay::HEADER_Y;
constexpr float HoskingDisplay::FIRST_ROW_Y;
constexpr float HoskingDisplay::ROW_HEIGHT;
constexpr float HoskingDisplay::HEADER_HEIGHT;
constexpr float HoskingDisplay::MUTE_LEFT;
constexpr float HoskingDisplay::MUTE_WIDTH;
constexpr float HoskingDisplay::MUTE_X;
constexpr float HoskingDisplay::GATE_X;
constexpr float HoskingDisplay::VALUE_MARGIN;

// Mute switch of one track. It has no picture of its own: it is the area of the M at the
// left of the track number in the display header, and the display draws the M.
struct HoskingMuteSwitch : app::Switch {
	HoskingMuteSwitch() {
		box.size = Vec(HoskingDisplay::MUTE_WIDTH, 21.f);
	}
};

struct HoskingWidget : EpModuleWidget {
	// Four knobs are at each knob position, one for each track. Only the knobs of the selected track show.
	HoskingKnob* knobs[hosking::TRACK_COUNT][Hosking::PARAMS_PER_TRACK];
	int shownTrack = -1;

	HoskingWidget(Hosking* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Hosking.svg")));

		HoskingLabels* labels = new HoskingLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		HoskingDisplay* display = new HoskingDisplay;
		display->module = module;
		display->box.pos = Vec(10, 34);
		display->box.size = Vec(HoskingDisplay::WIDTH, HoskingDisplay::HEIGHT);
		addChild(display);

		// Mute switches, on the M marks of the display header.
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			Vec pos = display->box.pos.plus(Vec(HoskingDisplay::COLUMN_START + t * HoskingDisplay::COLUMN_WIDTH + HoskingDisplay::MUTE_LEFT, 2.5f));
			addParam(createParam<HoskingMuteSwitch>(pos, module, Hosking::MUTE_PARAM + t));
		}

		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i) {
				knobs[t][i] = createParamCentered<HoskingKnob>(hoskingKnobPos(i), module, Hosking::paramId(t, i));
				knobs[t][i]->track = t;
				knobs[t][i]->which = i;
				addParam(knobs[t][i]);
			}
		}
		showTrack(previewTrack());

		addInput(createInputCentered<EpInputJack>(hoskingJackPos(HOSKING_CLOCK_SLOT), module, Hosking::CLOCK_INPUT));
		addInput(createInputCentered<EpInputJack>(hoskingJackPos(HOSKING_RESET_SLOT), module, Hosking::RESET_INPUT));
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			addOutput(createOutputCentered<EpOutputJack>(hoskingJackPos(hoskingVoctSlot(t)), module, Hosking::VOCT_OUTPUT + t));
			addOutput(createOutputCentered<EpOutputJack>(hoskingJackPos(hoskingGateSlot(t)), module, Hosking::GATE_OUTPUT + t));
		}
		epAddScrews(this);
	}

	// Track to show when there is no module (module browser, Rack screenshot).
	static int previewTrack() {
#ifdef HOSKING_PREVIEW_VALUES
		return 2;
#else
		return 0;
#endif
	}

	void showTrack(int track) {
		if (track == shownTrack)
			return;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i)
				knobs[t][i]->setVisible(t == track);
		}
		shownTrack = track;
	}

	void step() override {
		Hosking* hoskingModule = dynamic_cast<Hosking*>(module);
		showTrack(hoskingModule ? hoskingModule->selectedTrack.load() : previewTrack());
		if (hoskingModule)
			addAllTracksToUndo(hoskingModule);
		EpModuleWidget::step();
	}

	// The newest step in the Rack undo list, as it was on the last frame.
	history::Action* seenUndoTop = nullptr;
	int seenUndoIndex = -1;

	// ALL mode and Rack undo. Rack makes an undo step only for the control that you changed.
	// This function adds the changes of the other three tracks to that step, so that one
	// undo restores all four tracks.
	// Limit: if Rack makes more than one undo step in one frame (possible with the mouse wheel),
	// the changes of the other tracks all go into the newest step.
	void addAllTracksToUndo(Hosking* m) {
		history::State* h = APP->history;
		history::Action* top = nullptr;
		if (h->actionIndex > 0 && h->actionIndex <= (int) h->actions.size())
			top = h->actions[h->actionIndex - 1];
		if (m->allUndoPending) {
			// Rack makes the undo step at the end of a knob drag. Wait for it.
			HoskingKnob* dragged = dynamic_cast<HoskingKnob*>(APP->event->getDraggedWidget());
			if (dragged && dragged->module == m)
				return;
			m->allUndoPending = false;
			// The step must be new, and it must be for a track control of this module.
			// If it is not (for example, a MIDI map made the change), there is nothing to add to.
			history::ParamChange* own = nullptr;
			if (top != seenUndoTop || h->actionIndex != seenUndoIndex)
				own = dynamic_cast<history::ParamChange*>(top);
			if (own && (own->moduleId != m->id || own->paramId < 0 || own->paramId >= Hosking::MUTE_PARAM))
				own = nullptr;
			history::ComplexAction* all = nullptr;
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i) {
					float oldValue = 0.f;
					if (!m->takeAllUndo(t, i, oldValue))
						continue;
					if (!own || i != own->paramId % Hosking::PARAMS_PER_TRACK || t == own->paramId / Hosking::PARAMS_PER_TRACK)
						continue;
					float newValue = m->params[Hosking::paramId(t, i)].getValue();
					if (oldValue == newValue)
						continue;
					if (!all) {
						all = new history::ComplexAction;
						all->name = own->name;
						all->push(own);
					}
					history::ParamChange* change = new history::ParamChange;
					change->moduleId = m->id;
					change->paramId = Hosking::paramId(t, i);
					change->oldValue = oldValue;
					change->newValue = newValue;
					all->push(change);
				}
			}
			if (all) {
				// Put the group in the place of the step for one control. The group owns that step now.
				h->actions[h->actionIndex - 1] = all;
				top = all;
			}
		}
		seenUndoTop = top;
		seenUndoIndex = h->actionIndex;
	}

	// Copy the ten values of one track to a different track. Rack undo restores the old values.
	static void copyTrack(Hosking* m, int from, const std::vector<int>& targets) {
		history::ComplexAction* action = new history::ComplexAction;
		action->name = "copy Hosking track";
		for (int to : targets) {
			for (int i = 0; i < Hosking::PARAMS_PER_TRACK; ++i) {
				int id = Hosking::paramId(to, i);
				float oldValue = m->params[id].getValue();
				float newValue = m->params[Hosking::paramId(from, i)].getValue();
				if (oldValue == newValue)
					continue;
				APP->engine->setParamValue(m, id, newValue);
				history::ParamChange* change = new history::ParamChange;
				change->moduleId = m->id;
				change->paramId = id;
				change->oldValue = oldValue;
				change->newValue = newValue;
				action->push(change);
			}
		}
		if (action->isEmpty())
			delete action;
		else
			APP->history->push(action);
	}

	void appendContextMenu(Menu* menu) override {
		Hosking* m = dynamic_cast<Hosking*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);

		menu->addChild(createIndexSubmenuItem("Root note", hosking::rootNames(),
			[=]() { return (size_t) m->root.load(); },
			[=](size_t index) { m->root = (int) index; }));

		std::vector<std::string> scaleLabels;
		for (const hosking::ScaleDefinition& scale : hosking::scaleDefinitions())
			scaleLabels.push_back(scale.name);
		menu->addChild(createIndexSubmenuItem("Scale", scaleLabels,
			[=]() { return (size_t) m->scaleIndex.load(); },
			[=](size_t index) { m->scaleIndex = (int) index; }));
		// While a Hosking Snap slot gives the root note and the scale, the two items above are not in use.
		if (m->keyFromSlot) {
			std::string key = hosking::rootNames()[hosking::clampValue(m->rootInUse.load(), 0, 11)] + " "
				+ scaleLabels[hosking::clampValue(m->scaleInUse.load(), 0, (int) scaleLabels.size() - 1)];
			menu->addChild(createMenuLabel(string::f("In use, from Hosking Snap slot %d: %s", m->slotInUse.load() + 1, key.c_str())));
		}

		std::vector<std::string> voiceLabels;
		voiceLabels.push_back("Mono");
		for (int channels = 2; channels <= hosking::MAX_VOICES; ++channels)
			voiceLabels.push_back(string::f("%d channels", channels));
		// Each track is mono while all tracks are on V1 and G1. Then this item is grey and shows
		// the value in use, not the saved setting. The saved setting comes back with the other mode.
		if (m->mergedOutput) {
			menu->addChild(createMenuItem("Poly channels", "1 for each track", []() {}, true));
		}
		else {
			menu->addChild(createSubmenuItem("Poly channels", "", [=](Menu* submenu) {
				for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
					submenu->addChild(createIndexSubmenuItem(string::f("Track %d", t + 1), voiceLabels,
						[=]() { return (size_t) (m->voiceCount[t].load() - 1); },
						[=](size_t index) { m->voiceCount[t] = (int) index + 1; }));
				}
				submenu->addChild(new MenuSeparator);
				submenu->addChild(createSubmenuItem("All tracks", "", [=](Menu* allMenu) {
					for (size_t index = 0; index < voiceLabels.size(); ++index) {
						allMenu->addChild(createMenuItem(voiceLabels[index], "", [=]() {
							for (int t = 0; t < hosking::TRACK_COUNT; ++t)
								m->voiceCount[t] = (int) index + 1;
						}));
					}
				}));
			}));
		}

		menu->addChild(createIndexSubmenuItem("Outputs", {"One track for each jack", "All tracks on V1 and G1"},
			[=]() { return (size_t) (m->mergedOutput.load() ? 1 : 0); },
			[=](size_t index) { m->mergedOutput = index == 1; }));

		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Knobs change all tracks", "",
			[=]() { return m->allTracks.load(); },
			[=](bool on) { m->setAllTracks(on); }));
		int from = m->selectedTrack.load();
		menu->addChild(createSubmenuItem(string::f("Copy track %d to", from + 1), "", [=](Menu* submenu) {
			std::vector<int> others;
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				if (t == from)
					continue;
				others.push_back(t);
				submenu->addChild(createMenuItem(string::f("Track %d", t + 1), "", [=]() {
					copyTrack(m, from, {t});
				}));
			}
			submenu->addChild(createMenuItem("All other tracks", "", [=]() {
				copyTrack(m, from, others);
			}));
		}));
		m->addPanelThemeMenu(menu);
	}
};

void Hosking::configureMenuCommands() {
	Labels counts;
	for (int i = 1; i <= hosking::MAX_VOICES; ++i) counts.push_back(std::to_string(i));
	menuEdit("Poly channels for all tracks", counts, [this](int count) {
		if (!mergedOutput)
			for (auto& voices : voiceCount) voices = count;
	});
	menuCommand("Copy selected track to", {"Track 1", "Track 2", "Track 3", "Track 4", "All other tracks"},
		[this](ModuleWidget*, int destination) {
			int from = selectedTrack;
			std::vector<int> targets;
			for (int t = 0; t < hosking::TRACK_COUNT; ++t)
				if (t != from && (destination == t + 1 || destination > hosking::TRACK_COUNT))
					targets.push_back(t);
			HoskingWidget::copyTrack(this, from, targets);
		});
}

Model* modelHosking = createModel<Hosking, HoskingWidget>("Hosking");
