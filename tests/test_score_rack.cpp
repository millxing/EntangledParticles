// Tests of the Score Rack module without the Rack window: the clock and reset inputs, the outputs,
// the end of the song, the start bar, a new score while the song plays, save and load.
// Run with: make test-rack

#include "../src/Score.cpp"
#include <cstdio>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-3f) {
	return std::fabs(a - b) <= epsilon;
}

// 120 BPM and 4 pulses for each beat: one pulse each 6000 samples at 48 kHz.
// One beat = 24000 samples, one bar = 96000 samples.
static const char* SONG =
	"title Test\n"
	"tempo 120\n"
	"section a 1 bar snap 2\n"
	"section b 1 bar snap 5\n"
	"drum d out 1\n"
	"note n out 3 len 100%\n"
	"cv f out 5 start 1\n"
	"gate g out 6 invert\n"
	"trig t out 7\n"
	"d a = | 127 . 64 . |\n"
	"n a = | 1 3+5 . . |\n"
	"f a = ramp 0 8\n"
	"g a bar 1 beat 2..3 = on\n"
	"t b bar 1\n";

struct Harness {
	ScoreModule m;
	Module::ProcessArgs args{};
	long phase = 0;     // samples after the start of the clock
	int period = 6000;  // samples between two clock pulses
	int ends = 0;       // the number of END triggers
	bool endHigh = false;

	// `cable` = a cable is in the CLK input. With no cable, the module uses its own clock.
	explicit Harness(bool cable = true) {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		m.inputs[ScoreModule::CLOCK_INPUT].channels = cable ? 1 : 0;
		// As with a cable: Rack keeps an output with no cable at 0 channels.
		for (int i = 0; i < ScoreModule::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
		// The first sample: the clock is low.
		step(0.f);
	}

	void step(float clock, float reset = 0.f) {
		m.inputs[ScoreModule::CLOCK_INPUT].setVoltage(clock);
		m.inputs[ScoreModule::RESET_INPUT].setVoltage(reset);
		m.process(args);
		bool high = end() > 5.f;
		ends += (high && !endHigh) ? 1 : 0;
		endHigh = high;
	}

	// `samples` samples with the clock. A pulse is high for 240 samples (or half of a short period).
	void run(long samples) {
		const int high = std::min(240, period / 2);
		for (long i = 0; i < samples; ++i, ++phase)
			step(phase % period < high ? 10.f : 0.f);
	}

	// Samples with no clock pulse.
	void wait(long samples) {
		for (long i = 0; i < samples; ++i)
			step(0.f);
	}

	// A reset pulse (1 ms) with no clock. The clock starts again from its first pulse.
	void reset() {
		for (int i = 0; i < 48; ++i)
			step(0.f, 10.f);
		step(0.f);
		phase = 0;
	}

	float out(int number, int channel = 0) {
		return m.outputs[ScoreModule::laneOutput(number - 1)].getVoltage(channel);
	}
	int channels(int number) {
		return m.outputs[ScoreModule::laneOutput(number - 1)].getChannels();
	}
	float slot() { return m.outputs[ScoreModule::SLOT_OUTPUT].getVoltage(); }
	float clock() { return m.outputs[ScoreModule::CLOCK_OUTPUT].getVoltage(); }
	float rst() { return m.outputs[ScoreModule::RESET_OUTPUT].getVoltage(); }
	float runGate() { return m.outputs[ScoreModule::RUN_OUTPUT].getVoltage(); }
	float end() { return m.outputs[ScoreModule::END_OUTPUT].getVoltage(); }
};

// The notes of the lane `name` of the score that the module plays: "0:60 1:64".
static std::string notesOf(ScoreModule& m, const char* name) {
	std::shared_ptr<const score::Score> s = m.view();
	std::string out;
	if (!s || s->findLane(name) < 0)
		return out;
	const score::Lane& lane = s->lanes[s->findLane(name)];
	for (size_t i = 0; i < lane.notes.size(); ++i)
		out += (i ? " " : "") + score::number(lane.notes[i].on) + ":" + std::to_string(lane.notes[i].midi[0]);
	return out;
}

static std::string notesOf(const std::string& text, const char* name) {
	const score::Score s = score::compile(text);
	std::string out;
	if (!s.ok() || s.findLane(name) < 0)
		return out;
	const score::Lane& lane = s.lanes[s.findLane(name)];
	for (size_t i = 0; i < lane.notes.size(); ++i)
		out += (i ? " " : "") + score::number(lane.notes[i].on) + ":" + std::to_string(lane.notes[i].midi[0]);
	return out;
}

static std::string dump(json_t* data) {
	char* text = json_dumps(data, JSON_SORT_KEYS);
	std::string out = text ? text : "";
	std::free(text);
	return out;
}

int main() {
	// No score: each output is 0 V, also with a clock.
	{
		Harness h;
		h.run(20000);
		for (int j = 1; j <= score::OUTPUTS; ++j)
			CHECK(h.out(j) == 0.f);
		CHECK(h.slot() == 0.f && h.clock() == 0.f && h.runGate() == 0.f && h.end() == 0.f && h.rst() == 0.f);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		json_t* data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "status"))) == "no score");
		json_decref(data);
	}
	// A song from the start to the end.
	{
		Harness h;
		CHECK(h.m.loadText(SONG, "test.score"));
		// Before the first clock pulse: the song waits at the start.
		h.wait(1000);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		CHECK(h.runGate() == 0.f && h.clock() == 0.f);
		CHECK(closeTo(h.slot(), 1.875f));          // slot 2
		CHECK(h.out(1) == 0.f && closeTo(h.out(2), 10.f));
		CHECK(closeTo(h.out(3), -1.f) && h.out(4) == 0.f);
		CHECK(closeTo(h.out(5), 0.f));
		CHECK(closeTo(h.out(6), 10.f));            // an inverted gate is high while its lane is silent
		CHECK(h.channels(3) == 2 && h.channels(4) == 2 && h.channels(1) == 1);

		// The first clock pulse is the start of the song.
		h.run(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		CHECK(closeTo(h.runGate(), 10.f) && closeTo(h.clock(), 10.f));
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.out(2), 10.f));  // drum trigger and level
		CHECK(closeTo(h.out(3), -1.f) && closeTo(h.out(4), 10.f));  // C3, gate
		CHECK(h.out(4, 1) == 0.f && h.out(7) == 0.f);
		// The clock output follows the clock input. The trigger is 1 ms long.
		h.run(100);
		CHECK(closeTo(h.clock(), 10.f) && h.out(1) == 0.f);
		h.run(200);
		CHECK(h.clock() == 0.f);
		// Beat 2: the chord (2 channels), the inverted gate goes low, the ramp is at 2 V.
		h.run(24000 - h.phase + 100);
		CHECK(closeTo(h.out(3), (52 - 60) / 12.f) && closeTo(h.out(3, 1), (55 - 60) / 12.f));
		CHECK(closeTo(h.out(4), 10.f) && closeTo(h.out(4, 1), 10.f));
		CHECK(h.out(6) == 0.f);
		CHECK(closeTo(h.out(5), 2.f, 0.02f));
		// Beat 3: the second hit has less level. The notes stopped. The inverted gate is high again... at beat 4.
		h.run(48000 - h.phase + 10);
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.out(2), 64 * 10.f / 127.f));
		CHECK(h.out(4) == 0.f && h.out(4, 1) == 0.f);
		h.run(72000 - h.phase + 10);
		CHECK(closeTo(h.out(6), 10.f));
		// Section b: the slot changes on the clock pulse, and the trigger plays.
		h.run(96000 - h.phase);
		CHECK(closeTo(h.slot(), 1.875f) && h.out(7) == 0.f);
		h.run(1);
		CHECK(closeTo(h.slot(), 5.625f) && closeTo(h.out(7), 10.f));
		CHECK(closeTo(h.out(5), 8.f, 0.01f));
		CHECK(std::fabs(h.m.shownPosition.load() - 4.f) < 1e-3f);
		// The end: the clock pulse after the last bar.
		h.run(192000 - h.phase);
		CHECK(closeTo(h.runGate(), 10.f) && h.ends == 0);
		h.run(1);
		CHECK(h.ends == 1 && closeTo(h.end(), 10.f));
		CHECK(h.runGate() == 0.f);
		CHECK(h.clock() == 0.f);  // this pulse does not go to the sequencers
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ENDED);
		h.run(40);
		CHECK(closeTo(h.end(), 10.f));
		h.run(20);
		CHECK(h.end() == 0.f);
		// After the end: the clock continues, but nothing plays. Voltages keep their value.
		float highest = 0.f;
		for (int i = 0; i < 30000; ++i) {
			h.run(1);
			highest = std::max(highest, std::max(h.clock(), std::max(h.out(1), h.out(7))));
		}
		CHECK(highest == 0.f && h.ends == 1 && h.runGate() == 0.f);
		CHECK(closeTo(h.out(5), 8.f, 0.01f) && closeTo(h.slot(), 5.625f));

		// Reset: back to the start, and the song waits for the next clock pulse.
		h.reset();
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		CHECK(closeTo(h.slot(), 1.875f) && closeTo(h.out(5), 0.f) && h.runGate() == 0.f);
		h.wait(5000);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		h.run(1);
		CHECK(closeTo(h.runGate(), 10.f) && closeTo(h.out(1), 10.f) && closeTo(h.clock(), 10.f));

		// A reset while the song plays, then the clock: the song starts again from bar 1.
		h.run(50000);
		h.reset();
		h.run(1);
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.out(2), 10.f) && std::fabs(h.m.shownPosition.load()) < 1e-3f);
		h.run(96000);
		CHECK(closeTo(h.slot(), 5.625f));
	}
	// Reset and clock on the same sample: that clock pulse is the start.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.run(30000);
		h.wait(300);
		h.step(10.f, 10.f);
		CHECK(h.rst() == 10.f);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.out(4), 10.f) && closeTo(h.clock(), 10.f));
		CHECK(std::fabs(h.m.shownPosition.load()) < 1e-3f);
	}
	// The clock stops: gates go low and RUN goes low. The song continues with the next pulse.
	{
		Harness h;
		h.m.loadText("tempo 120\nsection a 2 bars\nnote n out 1 len 100%\nn a = | 1 - - - |\n", "hold.score");
		h.run(12001);
		CHECK(closeTo(h.out(2), 10.f) && closeTo(h.runGate(), 10.f));
		h.wait(30000);
		CHECK(h.out(2) == 0.f && h.runGate() == 0.f);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PAUSED);
		h.phase = 0;
		h.run(1);
		CHECK(closeTo(h.out(2), 10.f) && closeTo(h.runGate(), 10.f));
		CHECK(std::fabs(h.m.shownPosition.load() - 0.75f) < 1e-3f);
	}
	// A slower clock: the song follows the clock, not the tempo line.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.period = 12000;
		h.run(4 * 12000 + 1);
		CHECK(closeTo(h.out(4, 1), 10.f));  // beat 2 comes after 4 pulses
		h.run(6000);
		CHECK(closeTo(h.out(5), 2.25f, 0.02f));  // the ramp moves between the pulses too
	}
	// The start bar: a jump to that bar. The song then starts there after each reset.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.run(30000);
		h.m.startBar = 2;
		h.wait(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		CHECK(closeTo(h.slot(), 5.625f) && closeTo(h.out(5), 8.f, 0.01f) && h.out(7) == 0.f);
		CHECK(std::fabs(h.m.shownPosition.load() - 4.f) < 1e-3f);
		h.wait(3000);
		h.phase = 0;
		h.run(1);
		CHECK(closeTo(h.out(7), 10.f) && closeTo(h.runGate(), 10.f));
		// One bar = 16 pulses to the end.
		h.run(96000 - h.phase);
		CHECK(h.ends == 0);
		h.run(1);
		CHECK(h.ends == 1);
		h.reset();
		CHECK(closeTo(h.slot(), 5.625f));
		// A bar after the end of the song: the start of the song.
		h.m.startBar = 9;
		h.wait(1);
		CHECK(closeTo(h.slot(), 1.875f) && std::fabs(h.m.shownPosition.load()) < 1e-3f);
		// The start bar is not saved, and Initialize sets it back to 1.
		json_t* data = h.m.dataToJson();
		CHECK(dump(data).find("9") == std::string::npos || json_object_get(data, "startBar") == nullptr);
		CHECK(json_object_get(data, "startBar") == nullptr);
		json_decref(data);
		h.m.onReset();
		CHECK(h.m.startBar.load() == 1 && h.m.fileNumber.load() == 1);
	}
	// A new score while the song plays: the position stays.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.run(50000);
		const float before = h.m.shownPosition.load();
		std::string changed = std::string(SONG) + "cv extra out 9\nextra a = set 7\n";
		CHECK(h.m.loadText(changed, "test.score"));
		h.run(1);
		CHECK(closeTo(h.out(9), 7.f) && closeTo(h.runGate(), 10.f));
		CHECK(std::fabs(h.m.shownPosition.load() - before) < 0.01f);
		h.m.collect();
		// A text with an error: the last good score continues to play, and the patch data has the error.
		CHECK(!h.m.loadText(changed + "extra a = set 99\n", "test.score"));
		h.run(1000);
		CHECK(closeTo(h.out(9), 7.f) && closeTo(h.runGate(), 10.f));
		json_t* data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "status"))) == "error in the file, the last good score plays");
		CHECK(std::string(json_string_value(json_object_get(data, "message"))).find("line 17: ") == 0);
		CHECK(std::string(json_string_value(json_object_get(data, "text"))) == changed);
		json_decref(data);
		// The correct text again: the error goes away.
		CHECK(h.m.loadText(changed, "test.score"));
		data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "status"))) == "ok");
		CHECK(std::string(json_string_value(json_object_get(data, "message"))).empty());
		json_decref(data);
		// A shorter score while the position is after its end: the song ends.
		CHECK(h.m.loadText("tempo 120\nsection a 2 beats\ncv f out 5\nf a = set 3\n", "test.score"));
		h.run(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ENDED && h.runGate() == 0.f);
		CHECK(closeTo(h.out(5), 3.f) && h.out(9) == 0.f);
		// No score.
		h.m.clearScore();
		h.run(10);
		CHECK(h.out(5) == 0.f && h.slot() == 0.f);
		h.m.collect();
	}
	// An error with no good score before it.
	{
		Harness h;
		CHECK(!h.m.loadText("section a 1 bar\ncv f out 99\n", "bad.score"));
		h.run(100);
		json_t* data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "status"))) == "error");
		CHECK(std::string(json_string_value(json_object_get(data, "message"))).find("line 2: ") == 0);
		CHECK(json_integer_value(json_object_get(data, "bars")) == 0);
		json_decref(data);
		CHECK(h.runGate() == 0.f);
	}
	// Save and load. The patch data does not change while the song plays.
	{
		Harness a;
		a.m.loadText(SONG, "test.score");
		a.m.fileNumber = 3;
		a.wait(10);
		json_t* atStart = a.m.dataToJson();
		a.run(120000);
		json_t* later = a.m.dataToJson();
		CHECK(dump(atStart) == dump(later));
		CHECK(std::string(json_string_value(json_object_get(later, "status"))) == "ok");
		CHECK(std::string(json_string_value(json_object_get(later, "file"))) == "test.score");
		CHECK(json_integer_value(json_object_get(later, "bars")) == 2);
		CHECK(json_integer_value(json_object_get(later, "seconds")) == 4);
		CHECK(json_integer_value(json_object_get(later, "fileNumber")) == 3);
		CHECK(std::string(json_string_value(json_object_get(later, "text"))) == SONG);

		// A new module with this data plays the song from the start. No file is necessary.
		Harness b;
		b.m.dataFromJson(later);
		CHECK(b.m.fileNumber.load() == 3 && b.m.startBar.load() == 1);
		b.wait(10);
		CHECK(closeTo(b.slot(), 1.875f) && b.runGate() == 0.f);
		b.run(1);
		CHECK(closeTo(b.out(1), 10.f) && closeTo(b.out(4), 10.f) && closeTo(b.runGate(), 10.f));
		b.run(96000);
		CHECK(closeTo(b.slot(), 5.625f));
		json_t* again = b.m.dataToJson();
		CHECK(dump(again) == dump(later));
		json_decref(again);
		json_decref(atStart);
		json_decref(later);

		// Data with no text: no score.
		json_t* empty = json_object();
		b.m.dataFromJson(empty);
		json_decref(empty);
		b.run(10);
		CHECK(b.out(2) == 0.f && b.slot() == 0.f && b.runGate() == 0.f);
	}
	// The names of the outputs in the tooltip.
	{
		Harness h;
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT]->getName() == "Out 1");
		h.m.loadText(SONG, "test.score");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT]->getName() == "Out 1: d trigger");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT + 1]->getName() == "Out 2: d level");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT + 2]->getName() == "Out 3: n pitch");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT + 3]->getName() == "Out 4: n gate");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT + 4]->getName() == "Out 5: f cv");
		CHECK(h.m.outputInfos[ScoreModule::LANE_OUTPUT + 7]->getName() == "Out 8: not in use");
	}
	// Outputs 25 to 48. Their ports are after END, and the ports of the first version did not change.
	{
		CHECK(ScoreModule::SLOT_OUTPUT == 24 && ScoreModule::CLOCK_OUTPUT == 25 && ScoreModule::RUN_OUTPUT == 26 && ScoreModule::END_OUTPUT == 27);
		CHECK(ScoreModule::RESET_OUTPUT == 52 && ScoreModule::OUTPUTS_LEN == 53);
		CHECK(ScoreModule::laneOfPort(ScoreModule::RESET_OUTPUT) == -1);
		CHECK(ScoreModule::laneOutput(0) == 0 && ScoreModule::laneOutput(23) == 23 && ScoreModule::laneOutput(24) == 28 && ScoreModule::laneOutput(47) == 51);
		CHECK(ScoreModule::laneOfPort(5) == 5 && ScoreModule::laneOfPort(24) == -1 && ScoreModule::laneOfPort(27) == -1);
		CHECK(ScoreModule::laneOfPort(28) == 24 && ScoreModule::laneOfPort(51) == 47);
		Harness h;
		CHECK(h.m.loadText("tempo 120\nsection a 1 bar\ndrum d out 24\nnote n out 30\ncv f out 48\n"
			"d a = | 127 . . . |\nn a = | 1 - - - |\nf a = set 6\n", "wide.score"));
		h.run(10);
		CHECK(closeTo(h.m.outputs[23].getVoltage(), 10.f));  // out 24: the trigger of the drum
		CHECK(closeTo(h.m.outputs[28].getVoltage(), 10.f));  // out 25: its level
		CHECK(closeTo(h.m.outputs[33].getVoltage(), -1.f));  // out 30: the pitch of the note
		CHECK(closeTo(h.m.outputs[34].getVoltage(), 10.f));  // out 31: its gate
		CHECK(closeTo(h.m.outputs[51].getVoltage(), 6.f));   // out 48
		CHECK(closeTo(h.out(25), 10.f) && closeTo(h.out(48), 6.f) && h.out(26) == 0.f);
		CHECK(h.slot() == 0.f && closeTo(h.runGate(), 10.f));
		CHECK(h.m.outputInfos[28]->getName() == "Out 25: d level");
		CHECK(h.m.outputInfos[51]->getName() == "Out 48: f cv");
		CHECK(h.m.outputInfos[5]->getName() == "Out 6: not in use");
	}
	// The loop of the section that plays. One bar = 96000 samples.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.m.loopOn = true;
		h.run(96000);
		CHECK(h.ends == 0 && h.m.shownPosition.load() > 3.9f);
		// The pulse at the end of section a: the start of section a again.
		h.run(1);
		CHECK(h.rst() == 0.f);
		CHECK(h.ends == 0 && h.m.shownPosition.load() < 0.01f && closeTo(h.runGate(), 10.f));
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.slot(), 1.875f));
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		h.run(2 * 96000 + 5000);
		CHECK(h.ends == 0 && closeTo(h.slot(), 1.875f) && h.m.shownPosition.load() < 4.f);
		// The loop goes off: section b plays next, and the song ends.
		h.m.loopOn = false;
		h.run(4 * 96000 - h.phase + 1);
		CHECK(h.rst() == 0.f);
		CHECK(h.ends == 0 && closeTo(h.slot(), 5.625f));
		h.run(5 * 96000 - h.phase + 1);
		CHECK(h.ends == 1 && h.runGate() == 0.f);
		// The RackMCP parameter.
		CHECK(h.m.paramQuantities[3]->name == "Menu: Loop the section that plays");
		h.m.params[3].setValue(1.f);
		h.m.syncMenuSettings();
		CHECK(h.m.loopOn.load());
		// The loop is not saved, and Initialize sets it to off.
		json_t* data = h.m.dataToJson();
		CHECK(json_object_get(data, "loop") == nullptr && json_object_get(data, "loopOn") == nullptr);
		json_decref(data);
		h.m.onReset();
		CHECK(!h.m.loopOn.load());
	}
	// A click on a section: the song goes to the start bar again, also when the start bar did not change.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.m.startBar = 2;
		h.run(30000);
		CHECK(h.m.shownPosition.load() > 5.f);
		h.m.jumpRequest = true;
		h.wait(1);
		CHECK(closeTo(h.m.shownPosition.load(), 4.f) && h.m.shownState.load() == ScoreModule::SHOW_ARMED && !h.m.jumpRequest.load());
	}
	// Mute and solo. The lanes of SONG: d (out 1), n (out 3), f (cv, out 5), g (out 6, inverted), t (out 7).
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.m.muteBits = 1;
		h.run(10);
		CHECK(h.out(1) == 0.f && closeTo(h.out(2), 10.f) && closeTo(h.out(4), 10.f));
		// Solo of the drum: the note has no gate. The cv lane continues.
		h.m.muteBits = 0;
		h.m.soloBits = 1;
		h.run(30);
		CHECK(closeTo(h.out(1), 10.f) && h.out(4) == 0.f && closeTo(h.out(3), -1.f));
		h.run(48000);
		CHECK(closeTo(h.out(5), 4.f, 0.01f));
		h.m.soloBits = 0;
		h.run(1);
		// The RackMCP parameters: one lane by the number of one of its outputs. 0 = none.
		h.m.syncMenuSettings();
		CHECK(h.m.paramQuantities[4]->name == "Menu: Solo output" && h.m.paramQuantities[5]->name == "Menu: Mute output");
		h.m.params[4].setValue(3.f);
		h.m.syncMenuSettings();
		CHECK(h.m.soloBits.load() == 4);
		h.m.params[4].setValue(4.f);  // the second output of the same lane
		h.m.syncMenuSettings();
		CHECK(h.m.soloBits.load() == 4 && h.m.params[4].getValue() == 3.f);
		h.m.params[4].setValue(5.f);  // a cv lane: no change
		h.m.syncMenuSettings();
		CHECK(h.m.soloBits.load() == 4 && h.m.params[4].getValue() == 3.f);
		h.m.params[4].setValue(20.f);  // no lane: no change
		h.m.syncMenuSettings();
		CHECK(h.m.soloBits.load() == 4 && h.m.params[4].getValue() == 3.f);
		h.m.params[5].setValue(7.f);
		h.m.syncMenuSettings();
		CHECK(h.m.muteBits.load() == 64 && h.m.soloBits.load() == 4);
		h.m.params[4].setValue(0.f);
		h.m.params[5].setValue(0.f);
		h.m.syncMenuSettings();
		CHECK(h.m.soloBits.load() == 0 && h.m.muteBits.load() == 0);
		// The panel can set more than one lane. The parameter then shows the first.
		ScoreModule::flip(h.m.muteBits, 0);
		ScoreModule::flip(h.m.muteBits, 6);
		h.m.syncMenuSettings();
		CHECK(h.m.muteBits.load() == 65 && h.m.params[5].getValue() == 1.f);
		ScoreModule::flip(h.m.muteBits, 0);
		CHECK(h.m.muteBits.load() == 64);
		ScoreModule::flip(h.m.muteBits, 0);
		// A new score: a mute stays only if its output has the same lane as before.
		CHECK(h.m.loadText(std::string(SONG) + "cv extra out 9\nextra a = set 7\n", "test.score"));
		CHECK(h.m.muteBits.load() == 65);
		std::string other = SONG;
		other.replace(other.find("trig t out 7"), 12, "trig u out 7");
		other.replace(other.find("t b bar 1"), 9, "u b bar 1");
		CHECK(h.m.loadText(other, "test.score"));
		CHECK(h.m.muteBits.load() == 1);
		// Mute and solo are not saved, and Initialize sets them to off.
		h.m.soloBits = 4;
		json_t* data = h.m.dataToJson();
		CHECK(json_object_get(data, "mute") == nullptr && json_object_get(data, "solo") == nullptr);
		json_decref(data);
		h.m.onReset();
		CHECK(h.m.muteBits.load() == 0 && h.m.soloBits.load() == 0);
	}
	// Clicks on the display (580 x 124). The sections of SONG: a and b, each one bar.
	{
		Harness h;
		ScoreDisplay d;
		d.box.size = Vec(580.f, 124.f);
		d.module = &h.m;
		CHECK(!d.click(Vec(400.f, 37.f)));  // no score: a click does nothing
		CHECK(!d.click(SCORE_D_RESET.getCenter()));
		h.m.loadText(SONG, "test.score");
		// A section: the song starts there.
		CHECK(d.click(Vec(400.f, 37.f)));
		CHECK(h.m.startBar.load() == 2);
		h.wait(1);
		CHECK(closeTo(h.m.shownPosition.load(), 4.f) && h.rst() == 10.f);
		CHECK(d.click(Vec(100.f, 37.f)));
		CHECK(h.m.startBar.load() == 1);
		h.wait(1);
		CHECK(std::fabs(h.m.shownPosition.load()) < 1e-3f);
		// LOOP: on, and off.
		const Vec loop = SCORE_D_LOOP.getCenter();
		CHECK(d.click(loop) && h.m.loopOn.load());
		CHECK(d.click(loop) && !h.m.loopOn.load());
		// The list has the lanes d, n, g, t (the cv lane f is not there). M of d, S of n, M of t.
		const std::vector<int> lanes = score::muteLanes(*h.m.view());
		CHECK(lanes.size() == 4);
		CHECK(d.click(scoreMuteBox(scoreLaneCell(580.f, 0)).getCenter()) && h.m.muteBits.load() == 1);
		CHECK(d.click(scoreSoloBox(scoreLaneCell(580.f, 1)).getCenter()) && h.m.soloBits.load() == 4);
		CHECK(d.click(scoreMuteBox(scoreLaneCell(580.f, 3)).getCenter()) && h.m.muteBits.load() == 65);
		CHECK(d.click(scoreMuteBox(scoreLaneCell(580.f, 0)).getCenter()) && h.m.muteBits.load() == 64);
		// A cell with no lane, the name of a lane, and the text of the song: no function.
		CHECK(!d.click(scoreMuteBox(scoreLaneCell(580.f, 4)).getCenter()));
		CHECK(!d.click(scoreLaneCell(580.f, 0).getCenter().plus(Vec(15.f, 0.f))));
		CHECK(!d.click(Vec(60.f, 82.f)) && !d.click(Vec(60.f, 13.f)));
		CHECK(h.m.muteBits.load() == 64 && h.m.soloBits.load() == 4 && h.m.startBar.load() == 1);
		// The boxes do not touch: each click finds one box only.
		for (int i = 0; i < SCORE_D_LANE_CELLS; ++i) {
			const Rect cell = scoreLaneCell(580.f, i);
			CHECK(!scoreMuteBox(cell).grow(Vec(1.f, 1.f)).intersects(scoreSoloBox(cell).grow(Vec(1.f, 1.f))));
			CHECK(cell.pos.x + cell.size.x <= 580.f - SCORE_D_LEFT + 0.01f && cell.pos.y + cell.size.y <= 124.f);
		}
	}
	// The example score plays to its end with a clock.
	{
		Harness h;
		CHECK(h.m.loadText(score::exampleText(), "example.score"));
		std::shared_ptr<const score::Score> s = h.m.view();
		CHECK(s && s->bars() == 88);
		// 16 pulses for each bar. A short clock period makes the test fast.
		h.period = 40;
		const long samples = 88L * 16 * 40;
		float highest[score::OUTPUTS] = {};
		for (long i = 0; i < samples; ++i) {
			h.run(1);
			for (int j = 0; j < score::OUTPUTS; ++j)
				highest[j] = std::max(highest[j], std::fabs(h.out(j + 1)));
		}
		CHECK(h.ends == 0 && closeTo(h.runGate(), 10.f));
		h.run(1);
		CHECK(h.ends == 1 && h.runGate() == 0.f);
		// Each output with a lane gave a voltage in the song. The other outputs did not.
		for (int j = 0; j < score::OUTPUTS; ++j) {
			if (s->jacks[j].role == score::ROLE_NONE)
				CHECK(highest[j] == 0.f);
			else
				CHECK(highest[j] > 0.f);
		}
	}
	// The own clock: no cable in CLK. Play starts the song, and the tempo line gives the tempo.
	// 120 BPM and 4 pulses for each beat: one pulse each 6000 samples.
	{
		Harness h(false);
		CHECK(h.m.loadText(SONG, "test.score"));
		h.wait(20000);
		CHECK(h.m.shownOwn.load() && h.m.shownState.load() == ScoreModule::SHOW_ARMED && h.runGate() == 0.f && h.clock() == 0.f);
		json_t* before = h.m.dataToJson();
		h.m.playOn = true;
		h.wait(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		CHECK(closeTo(h.runGate(), 10.f) && closeTo(h.clock(), 10.f) && closeTo(h.out(1), 10.f) && closeTo(h.out(4), 10.f));
		// The clock output is high for half of the time between two pulses.
		h.wait(2900);
		CHECK(closeTo(h.clock(), 10.f));
		h.wait(200);
		CHECK(h.clock() == 0.f);
		h.wait(2950);
		CHECK(closeTo(h.clock(), 10.f) && h.m.shownPosition.load() > 0.24f);
		// Beat 2 (the chord) after 24000 samples, and section b after 96000.
		h.wait(24000 - 6051 + 100);
		CHECK(closeTo(h.out(4, 1), 10.f) && closeTo(h.out(5), 2.f, 0.03f));
		h.wait(96000 - 24100 - 100);
		CHECK(closeTo(h.slot(), 1.875f));
		h.wait(200);
		CHECK(closeTo(h.slot(), 5.625f) && std::fabs(h.m.shownPosition.load() - 4.f) < 0.05f);
		CHECK(closeTo(h.m.shownBeatSeconds.load(), 0.5f, 1e-4f));
		// Play is not in the patch data, and the data does not change while the song plays.
		json_t* later = h.m.dataToJson();
		CHECK(dump(before) == dump(later) && json_object_get(later, "play") == nullptr && json_object_get(later, "playOn") == nullptr);
		json_decref(before);
		json_decref(later);
		// The end: after 2 bars. Play goes off.
		h.wait(192000 - 96100 - 100);
		CHECK(h.ends == 0 && h.m.playOn.load());
		h.wait(200);
		CHECK(h.ends == 1 && !h.m.playOn.load() && h.m.shownState.load() == ScoreModule::SHOW_ENDED && h.runGate() == 0.f && h.clock() == 0.f);
		h.wait(30000);
		CHECK(h.ends == 1 && h.m.shownState.load() == ScoreModule::SHOW_ENDED);
		// Play after the end: the song starts again.
		h.m.playOn = true;
		h.wait(1);
		CHECK(h.rst() == 10.f && h.clock() == 10.f);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY && std::fabs(h.m.shownPosition.load()) < 1e-3f);
		CHECK(closeTo(h.out(1), 10.f) && closeTo(h.slot(), 1.875f) && closeTo(h.runGate(), 10.f));
		// Play off: the song stops immediately, and it stays where it is.
		h.wait(30000);
		h.m.playOn = false;
		h.wait(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PAUSED && h.runGate() == 0.f && h.clock() == 0.f && h.out(4) == 0.f);
		const float paused = h.m.shownPosition.load();
		CHECK(paused > 1.2f && paused < 1.51f);
		h.wait(50000);
		CHECK(h.m.shownPosition.load() == paused && h.clock() == 0.f);
		// Play on: the song continues from there.
		h.m.playOn = true;
		h.wait(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY && closeTo(h.runGate(), 10.f) && closeTo(h.clock(), 10.f));
		CHECK(std::fabs(h.m.shownPosition.load() - paused) < 0.01f);
		CHECK(h.rst() == 0.f);
		h.wait(24000);
		CHECK(std::fabs(h.m.shownPosition.load() - paused - 1.f) < 0.01f);
		// A reset while the song plays: the song starts again and continues to play.
		h.reset();
		h.wait(100);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY && h.m.shownPosition.load() < 0.3f && h.m.playOn.load());
		// A click on a section: the song continues there.
		h.m.startBar = 2;
		h.wait(10);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY && closeTo(h.slot(), 5.625f) && h.m.shownPosition.load() >= 4.f && h.m.shownPosition.load() < 4.1f);
		// The loop: the section repeats, and the song does not end.
		h.m.loopOn = true;
		const int ends = h.ends;
		h.wait(3 * 96000);
		CHECK(h.ends == ends && h.m.playOn.load() && h.m.shownPosition.load() >= 4.f && closeTo(h.slot(), 5.625f));
		h.m.loopOn = false;
		h.wait(96000 + 200);
		CHECK(h.ends == ends + 1 && !h.m.playOn.load());
		// Initialize sets Play to off.
		h.m.playOn = true;
		h.m.onReset();
		CHECK(!h.m.playOn.load());
	}
	// The RackMCP parameters of the own clock, the seeds and the lane view.
	{
		Harness h(false);
		h.m.loadText(SONG, "test.score");
		h.wait(1);
		CHECK(h.m.paramQuantities[6]->name == "Menu: Play (own clock)" && h.m.paramQuantities[7]->name == "Menu: Theme seed shift");
		CHECK(h.m.paramQuantities[8]->name == "Menu: Chord seed shift" && h.m.paramQuantities[9]->name == "Menu: Lane view");
		CHECK(h.m.paramQuantities[10]->name == "Menu: Panel theme");
		h.m.params[6].setValue(1.f);
		h.m.syncMenuSettings();
		CHECK(h.m.playOn.load());
		h.wait(10);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		// At the end, the parameter goes back to 0.
		h.wait(192200);
		h.m.syncMenuSettings();
		CHECK(h.ends == 1 && h.m.params[6].getValue() == 0.f);
		h.m.params[7].setValue(3.f);
		h.m.params[8].setValue(99.f);
		h.m.params[9].setValue(1.f);
		h.m.syncMenuSettings();
		CHECK(h.m.themeShift.load() == 3 && h.m.chordShift.load() == 99 && h.m.laneView.load());
	}
	// With a cable in CLK, Play has no function: the cable gives the clock.
	{
		Harness h;
		h.m.loadText(SONG, "test.score");
		h.wait(10);
		CHECK(!h.m.shownOwn.load());
		h.m.playOn = true;
		h.wait(20000);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_ARMED && !h.m.playOn.load() && h.runGate() == 0.f);
		h.run(1);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		// The cable comes out while the song plays: the song stops, and Play continues it.
		h.run(30000);
		h.m.inputs[ScoreModule::CLOCK_INPUT].channels = 0;
		h.wait(10);
		CHECK(h.m.shownOwn.load() && h.m.shownState.load() == ScoreModule::SHOW_PAUSED && h.runGate() == 0.f);
		const float paused = h.m.shownPosition.load();
		h.m.playOn = true;
		h.wait(12000);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY && std::fabs(h.m.shownPosition.load() - paused - 0.5f) < 0.01f);
	}
	// No score: Play does nothing.
	{
		Harness h(false);
		h.m.playOn = true;
		h.wait(100);
		CHECK(!h.m.playOn.load() && h.runGate() == 0.f && h.clock() == 0.f);
	}
	// A section with its own tempo. Section a: 1 bar at 120 = 96000 samples. Section b: 1 bar at 60 = 192000 samples.
	{
		Harness h(false);
		CHECK(h.m.loadText("tempo 120\nsection a 1 bar\nsection b 1 bar tempo 60\nsection c 1 bar\ncv f out 5\nf b = ramp 0 8\n", "tempo.score"));
		h.m.playOn = true;
		h.wait(48000 + 50);
		CHECK(std::fabs(h.m.shownPosition.load() - 2.f) < 0.01f && closeTo(h.m.shownBeatSeconds.load(), 0.5f, 1e-4f));
		h.wait(48000 + 48000);
		// One beat of section b took 48000 samples.
		CHECK(std::fabs(h.m.shownPosition.load() - 5.f) < 0.01f && closeTo(h.m.shownBeatSeconds.load(), 1.f, 1e-4f));
		CHECK(closeTo(h.out(5), 2.f, 0.03f));
		h.wait(48000);
		CHECK(std::fabs(h.m.shownPosition.load() - 6.f) < 0.01f);
		// Section c has the tempo of the score again.
		h.wait(96000 + 24000);
		CHECK(std::fabs(h.m.shownPosition.load() - 9.f) < 0.01f && closeTo(h.m.shownBeatSeconds.load(), 0.5f, 1e-4f));
		CHECK(h.ends == 0);
		h.wait(72000 + 100);
		CHECK(h.ends == 1);
		// With a cable, the cable gives the tempo of each section.
		Harness cable;
		cable.m.loadText("tempo 120\nsection a 1 bar\nsection b 1 bar tempo 60\n", "tempo.score");
		cable.run(2 * 96000);
		CHECK(cable.ends == 0);
		cable.run(1);
		CHECK(cable.ends == 1);
	}
	// Seed control: a shift gives other themes or other chords. The text of the file stays.
	{
		const std::string text = "tempo 120\nkey D dorian\nnote lead out 1 octave 4\nnote pad out 3\n"
			"theme one = gen seed 7 bars 2\nchords song = gen seed 3 count 4\nsection a 4 bars play lead pad\nlead = one\npad = chords\n";
		Harness h;
		CHECK(h.m.loadText(text, "seed.score") && !h.m.shiftsChanged());
		const std::string lead = notesOf(h.m, "lead");
		const std::string pad = notesOf(h.m, "pad");
		CHECK(!lead.empty() && !pad.empty() && lead == notesOf(text, "lead"));
		h.run(30000);
		const float position = h.m.shownPosition.load();
		// The shift of the themes: the panel sees the change and makes the score again.
		h.m.themeShift = 2;
		CHECK(h.m.shiftsChanged());
		h.m.applySeedShifts();
		CHECK(!h.m.shiftsChanged());
		CHECK(notesOf(h.m, "lead") != lead && notesOf(h.m, "pad") == pad);
		CHECK(notesOf(h.m, "lead") == notesOf(score::shiftSeeds(text, 2, 0), "lead"));
		// The song continues from its position.
		h.run(1);
		CHECK(std::fabs(h.m.shownPosition.load() - position) < 0.01f && closeTo(h.runGate(), 10.f));
		h.m.collect();
		h.m.chordShift = 5;
		CHECK(h.m.loadText(text, "seed.score"));  // as the panel does, with the file
		CHECK(notesOf(h.m, "pad") != pad && notesOf(h.m, "pad") == notesOf(score::shiftSeeds(text, 2, 5), "pad"));
		// The patch has the text of the file and the shifts. A new module with this data plays the same notes.
		json_t* data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "text"))) == text);
		CHECK(json_integer_value(json_object_get(data, "themeSeedShift")) == 2 && json_integer_value(json_object_get(data, "chordSeedShift")) == 5);
		CHECK(json_object_get(data, "laneView") != nullptr && !json_is_true(json_object_get(data, "laneView")));
		Harness b;
		b.m.laneView = true;
		b.m.dataFromJson(data);
		CHECK(b.m.themeShift.load() == 2 && b.m.chordShift.load() == 5 && !b.m.laneView.load() && !b.m.shiftsChanged());
		CHECK(notesOf(b.m, "lead") == notesOf(h.m, "lead") && notesOf(b.m, "pad") == notesOf(h.m, "pad"));
		json_t* again = b.m.dataToJson();
		CHECK(dump(again) == dump(data));
		json_decref(again);
		json_decref(data);
		// A patch from before the seed control: no shift.
		json_t* old = json_object();
		json_object_set_new(old, "text", json_string(text.c_str()));
		b.m.dataFromJson(old);
		json_decref(old);
		CHECK(b.m.themeShift.load() == 0 && b.m.chordShift.load() == 0 && notesOf(b.m, "lead") == lead && notesOf(b.m, "pad") == pad);
		// The file has an error, and the shift changes: the last good score plays, with the new shift.
		h.m.themeShift = 4;
		CHECK(!h.m.loadText(text + "lead a = nothing here\n", "seed.score"));
		CHECK(!h.m.shiftsChanged() && notesOf(h.m, "lead") == notesOf(score::shiftSeeds(text, 4, 5), "lead"));
		data = h.m.dataToJson();
		CHECK(std::string(json_string_value(json_object_get(data, "status"))) == "error in the file, the last good score plays");
		CHECK(std::string(json_string_value(json_object_get(data, "text"))) == text);
		json_decref(data);
		// Shift 0: the notes of the file again. Initialize sets the shifts to 0.
		h.m.themeShift = 0;
		h.m.chordShift = 0;
		CHECK(h.m.loadText(text, "seed.score") && notesOf(h.m, "lead") == lead && notesOf(h.m, "pad") == pad);
		h.m.themeShift = 9;
		h.m.laneView = true;
		h.m.onReset();
		CHECK(h.m.themeShift.load() == 0 && h.m.chordShift.load() == 0 && !h.m.laneView.load());
		// No score: a new shift waits for a score.
		Harness none;
		none.m.themeShift = 3;
		none.m.applySeedShifts();
		CHECK(!none.m.shiftsChanged());
		CHECK(none.m.loadText(text, "seed.score") && notesOf(none.m, "lead") == notesOf(score::shiftSeeds(text, 3, 0), "lead"));
	}
	// RESET always goes to the song start. It keeps the play state and listening settings.
	{
		Harness h(false);
		ScoreDisplay d;
		d.box.size = Vec(580.f, 124.f);
		d.module = &h.m;
		CHECK(h.m.loadText(SONG, "test.score"));
		h.wait(1);
		CHECK(d.click(SCORE_D_PLAY.getCenter()));
		h.wait(24000);
		CHECK(d.click(SCORE_D_PLAY.getCenter()));
		h.wait(1);
		CHECK(h.m.shownPosition.load() > 0.9f && h.m.shownState.load() == ScoreModule::SHOW_PAUSED);
		CHECK(d.click(SCORE_D_RESET.getCenter()));
		h.wait(1);
		CHECK(h.rst() == 10.f && h.clock() == 0.f);
		h.wait(46);
		CHECK(h.rst() == 10.f);
		h.wait(3);
		CHECK(h.rst() == 0.f);
		CHECK(closeTo(h.m.shownPosition.load(), 0.f) && h.m.shownState.load() == ScoreModule::SHOW_ARMED);
		CHECK(!h.m.playOn.load() && h.runGate() == 0.f && h.clock() == 0.f && h.out(4) == 0.f);
		CHECK(d.click(SCORE_D_PLAY.getCenter()));
		h.wait(1);
		CHECK(h.runGate() == 10.f && h.out(1) == 10.f);
		CHECK(h.rst() == 0.f);
		CHECK(d.click(Vec(400.f, 37.f)));
		h.wait(1);
		CHECK(h.rst() == 10.f);
		CHECK(h.m.startBar.load() == 2 && closeTo(h.m.shownPosition.load(), 4.f));
		h.wait(100);
		h.m.loopOn = true;
		h.m.muteBits = 4;
		h.m.soloBits = 1;
		CHECK(d.click(SCORE_D_RESET.getCenter()));
		h.wait(1);
		CHECK(h.m.startBar.load() == 1 && closeTo(h.m.shownPosition.load(), 0.f));
		CHECK(h.rst() == 10.f && h.clock() == 0.f);
		h.wait(1);
		CHECK(h.clock() == 10.f);
		CHECK(h.m.playOn.load() && h.runGate() == 10.f && h.out(1) == 10.f);
		CHECK(h.m.loopOn.load() && h.m.muteBits.load() == 4 && h.m.soloBits.load() == 1);
	}
	// Clicks on PLAY and NOTES.
	{
		Harness h(false);
		ScoreDisplay d;
		d.box.size = Vec(580.f, 124.f);
		d.module = &h.m;
		h.m.loadText(SONG, "test.score");
		h.wait(1);
		CHECK(d.click(SCORE_D_PLAY.getCenter()) && h.m.playOn.load());
		h.wait(10);
		CHECK(h.m.shownState.load() == ScoreModule::SHOW_PLAY);
		CHECK(d.click(SCORE_D_PLAY.getCenter()) && !h.m.playOn.load());
		// NOTES: the lane view. The M and S boxes are not there then.
		CHECK(d.click(SCORE_D_VIEW.getCenter()) && h.m.laneView.load());
		CHECK(!d.click(scoreMuteBox(scoreLaneCell(580.f, 0)).getCenter()) && h.m.muteBits.load() == 0);
		CHECK(d.click(SCORE_D_LOOP.getCenter()) && h.m.loopOn.load());
		CHECK(d.click(SCORE_D_VIEW.getCenter()) && !h.m.laneView.load());
		CHECK(d.click(scoreMuteBox(scoreLaneCell(580.f, 0)).getCenter()) && h.m.muteBits.load() == 1);
		// The boxes do not touch.
		CHECK(!SCORE_D_RESET.grow(Vec(2.f, 2.f)).intersects(SCORE_D_LOOP.grow(Vec(2.f, 2.f))));
		CHECK(!SCORE_D_RESET.grow(Vec(2.f, 2.f)).intersects(SCORE_D_PLAY.grow(Vec(2.f, 2.f))));
		CHECK(!SCORE_D_PLAY.grow(Vec(2.f, 2.f)).intersects(SCORE_D_LOOP.grow(Vec(2.f, 2.f))));
		CHECK(!SCORE_D_PLAY.grow(Vec(2.f, 2.f)).intersects(SCORE_D_VIEW.grow(Vec(2.f, 2.f))));
		CHECK(SCORE_D_VIEW.pos.x + SCORE_D_VIEW.size.x <= SCORE_D_TEXT_RIGHT && SCORE_D_PLAY.pos.x + SCORE_D_PLAY.size.x <= SCORE_D_TEXT_RIGHT);
		// With a cable in CLK, the state is text and a click there does nothing.
		Harness cable;
		d.module = &cable.m;
		cable.m.loadText(SONG, "test.score");
		cable.wait(1);
		CHECK(!d.click(SCORE_D_PLAY.getCenter()) && !cable.m.playOn.load());
		cable.run(12001);
		CHECK(d.click(SCORE_D_RESET.getCenter()));
		cable.wait(100);
		CHECK(closeTo(cable.m.shownPosition.load(), 0.f) && cable.runGate() == 0.f);
		cable.step(10.f);
		CHECK(cable.runGate() == 10.f && cable.out(1) == 10.f);
	}
	// The score file: the module reads it through EpFile.hpp, also in a folder with letters outside ASCII.
	{
		const std::string folder = system::join(system::getTempDirectory(), "ep-score-test-J\xc3\xbcrgen");
		system::createDirectories(folder);
		const std::string path = system::join(folder, "s\xc3\xb8ng.score");
		CHECK(epWriteFile(path, SONG));
		std::string content;
		CHECK(ScoreWidget::readText(path, content) && content == SONG);
		Harness h;
		CHECK(h.m.loadText(content, "test.score"));
		system::remove(path);
		CHECK(!ScoreWidget::readText(path, content) && content == SONG);
		system::remove(folder);
	}
	if (failures == 0)
		std::printf("Score Rack module: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
