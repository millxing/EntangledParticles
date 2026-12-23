// Test of Score together with Hosking and Hosking Snap, without the Rack window.
// The patch of the test: clock -> Score CLK. Score CLK output -> Hosking CLK. Score SLOT -> Snap SLOT.
// Reset -> Score RST input. Score RST output -> Hosking RST. Each cable has a delay of one sample.
// The test shows that Hosking plays the first step of a section with the slot of that section.
// Run with: make test-rack

#include "../src/Hosking.cpp"
#include "../src/HoskingCV.cpp"
#include "../src/HoskingMidi.cpp"
#include "../src/HoskingSnap.cpp"
#include "../src/Score.cpp"
#include <cstdio>
#include <vector>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static const int PERIOD = 6000;  // samples between two clock pulses: 120 BPM, 4 pulses for each beat

// One Hosking, with its clock and reset inputs.
struct Voice {
	Hosking m;
	Voice() {
		m.inputs[Hosking::CLOCK_INPUT].channels = 1;
		m.inputs[Hosking::RESET_INPUT].channels = 1;
		for (int i = 0; i < Hosking::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
		// Track 1 plays a note on each step. The other tracks are silent.
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			m.params[Hosking::paramId(t, Hosking::DENSITY)].setValue(t == 0 ? 20.f : 0.f);
	}
	void seed(float value) {
		m.params[Hosking::paramId(0, Hosking::SEED)].setValue(value);
	}
	float pitch() { return m.outputs[Hosking::VOCT_OUTPUT].getVoltage(); }
	bool gate() { return m.outputs[Hosking::GATE_OUTPUT].getVoltage() > 5.f; }
};

// A Hosking alone, with a plain clock: the notes of `steps` steps after a reset, for a seed.
static std::vector<float> plainNotes(float seed, int steps) {
	Voice v;
	Module::ProcessArgs args{};
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	v.seed(seed);
	std::vector<float> notes;
	for (int i = 0; i < 100; ++i)
		v.m.process(args);
	for (int k = 0; k < steps; ++k) {
		for (int i = 0; i < PERIOD; ++i) {
			v.m.inputs[Hosking::CLOCK_INPUT].setVoltage(i < 240 ? 10.f : 0.f);
			v.m.process(args);
			if (i == 300) {
				CHECK(v.gate());
				notes.push_back(v.pitch());
			}
		}
	}
	return notes;
}

struct Patch {
	Voice hosking;
	HoskingSnap snap;
	ScoreModule score;
	Module::ProcessArgs args{};
	float clockVolts = 0.f;
	float resetVolts = 0.f;

	explicit Patch(bool externalClock = true) {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		hosking.m.model = modelHosking;
		score.inputs[ScoreModule::CLOCK_INPUT].channels = externalClock ? 1 : 0;
		snap.model = modelHoskingSnap;
		hosking.m.rightExpander.module = &snap;
		snap.leftExpander.module = &hosking.m;
		snap.inputs[HoskingSnap::SLOT_INPUT].channels = 1;
		for (int i = 0; i < ScoreModule::OUTPUTS_LEN; ++i)
			score.outputs[i].channels = 1;
	}

	// One sample: each module, then each cable.
	void tick() {
		score.inputs[ScoreModule::CLOCK_INPUT].setVoltage(clockVolts);
		score.inputs[ScoreModule::RESET_INPUT].setVoltage(resetVolts);
		score.process(args);
		hosking.m.process(args);
		snap.process(args);
		++args.frame;
		hosking.m.inputs[Hosking::CLOCK_INPUT].setVoltage(score.outputs[ScoreModule::CLOCK_OUTPUT].getVoltage());
		hosking.m.inputs[Hosking::RESET_INPUT].setVoltage(score.outputs[ScoreModule::RESET_OUTPUT].getVoltage());
		snap.inputs[HoskingSnap::SLOT_INPUT].setVoltage(score.outputs[ScoreModule::SLOT_OUTPUT].getVoltage());
	}
	void ticks(int samples) {
		for (int i = 0; i < samples; ++i)
			tick();
	}
	void press(int param) {
		snap.params[param].setValue(1.f);
		ticks(4);
		snap.params[param].setValue(0.f);
		ticks(4);
	}
	// Save the values in use to a slot (0 = slot 1).
	void saveTo(int slot) {
		press(HoskingSnap::SLOT_PARAM + slot);
		press(HoskingSnap::SAVE_PARAM);
	}
	void reset() {
		resetVolts = 10.f;
		ticks(48);
		resetVolts = 0.f;
		ticks(48);
	}
};

int main() {
	const float SEED_A = 1111.f;
	const float SEED_B = 7777.f;
	const std::vector<float> a = plainNotes(SEED_A, 48);
	const std::vector<float> b = plainNotes(SEED_B, 48);
	// The two seeds give different melodies, so the test can tell them apart.
	int different = 0;
	for (int k = 0; k < 48; ++k)
		different += std::fabs(a[k] - b[k]) > 1e-4f ? 1 : 0;
	CHECK(different > 20);

	// Songz as master. Press RESET during each half of the clock and while paused.
	{
		Patch master(false);
		master.hosking.seed(SEED_A);
		CHECK(master.score.loadText("tempo 120\nclock 4\nsection one 2 bars\nform one\n", "master.score"));
		ScoreDisplay display;
		display.module = &master.score;
		display.box.size = Vec(580.f, 124.f);
		master.ticks(100);
		master.score.playOn = true;
		for (int phase : {300, PERIOD / 2 + 300}) {
			master.ticks(3 * PERIOD + phase);
			CHECK(master.hosking.m.engine.clockCount() == 4);
			CHECK(display.click(SCORE_D_RESET.getCenter()));
			master.ticks(100);
			CHECK(master.hosking.m.engine.clockCount() == 1);
			CHECK(master.hosking.gate() && std::fabs(master.hosking.pitch() - a[0]) < 1e-4f);
			master.ticks(PERIOD);
			CHECK(master.hosking.m.engine.clockCount() == 2);
			CHECK(std::fabs(master.hosking.pitch() - a[1]) < 1e-4f);
			master.score.playOn = false;
			master.ticks(100);
			CHECK(display.click(SCORE_D_RESET.getCenter()));
			master.ticks(100);
			CHECK(master.hosking.m.engine.clockCount() == 0 && !master.hosking.gate());
			master.score.playOn = true;
		}
	}

	Patch p;
	// As MCPnotes says for the SLOT method: each of the 8 slots has its own fixed voltage.
	p.snap.skipEmpty = false;
	CHECK(p.snap.atClock.load());
	// Slot 1 = seed A, slot 3 = seed B. Slot 2 stays empty.
	p.hosking.seed(SEED_A);
	p.ticks(64);
	p.saveTo(0);
	p.hosking.seed(SEED_B);
	p.ticks(64);
	p.saveTo(2);
	p.hosking.seed(4242.f);  // the knob, not in use while a slot plays
	p.snap.params[HoskingSnap::PLAY_PARAM].setValue(1.f);
	CHECK(p.snap.slotUsed[0] && !p.snap.slotUsed[1] && p.snap.slotUsed[2]);

	// One bar with slot 1, one bar with slot 3, one bar with slot 1.
	CHECK(p.score.loadText("tempo 120\nclock 4\nsection one 1 bar snap 1\nsection two 1 bar snap 3\nform one two one\n", "test.score"));
	p.ticks(64);
	p.reset();
	p.ticks(200);
	// Before the clock starts, the Snap already has the slot of the first section.
	CHECK(p.hosking.m.slotInUse.load() == 0);

	int wrongNotes = 0;
	int wrongSlots = 0;
	int clocksAfterEnd = 0;
	for (int k = 0; k < 52; ++k) {
		const int bar = k / 16;  // 0, 1, 2, then after the end
		for (int i = 0; i < PERIOD; ++i) {
			p.clockVolts = i < 240 ? 10.f : 0.f;
			p.tick();
			if (i != 300)
				continue;
			if (k < 48) {
				// 300 samples after the pulse, the step plays with the slot of its section.
				const std::vector<float>& expected = bar == 1 ? b : a;
				const int slot = bar == 1 ? 2 : 0;
				wrongSlots += p.hosking.m.slotInUse.load() == slot ? 0 : 1;
				wrongNotes += (p.hosking.gate() && std::fabs(p.hosking.pitch() - expected[k]) < 1e-4f) ? 0 : 1;
				if (k == 16)
					CHECK(p.hosking.m.engine.tracks[0].seed == (int) SEED_B);
			}
			else {
				// After the end of the song, Hosking gets no clock: its step counter stays.
				clocksAfterEnd += p.hosking.m.engine.clockCount() == 48 ? 0 : 1;
			}
		}
	}
	CHECK(wrongSlots == 0);
	CHECK(wrongNotes == 0);
	CHECK(clocksAfterEnd == 0);
	CHECK(p.hosking.m.engine.clockCount() == 48);
	CHECK(p.score.shownState.load() == ScoreModule::SHOW_ENDED);

	// A reset, then the clock: the song and Hosking start together again.
	p.clockVolts = 0.f;
	p.reset();
	p.ticks(500);
	wrongNotes = 0;
	json_t* snapBefore = p.snap.dataToJson();
	json_t* scoreBefore = p.score.dataToJson();
	for (int k = 0; k < 20; ++k) {
		for (int i = 0; i < PERIOD; ++i) {
			p.clockVolts = i < 240 ? 10.f : 0.f;
			p.tick();
			if (i == 300)
				wrongNotes += (p.hosking.gate() && std::fabs(p.hosking.pitch() - (k < 16 ? a[k] : b[k])) < 1e-4f) ? 0 : 1;
		}
	}
	CHECK(wrongNotes == 0);
	// The patch data of the Snap and of Score does not change when the section (and the slot) changes.
	{
		json_t* snapAfter = p.snap.dataToJson();
		json_t* scoreAfter = p.score.dataToJson();
		CHECK(json_equal(snapBefore, snapAfter));
		CHECK(json_equal(scoreBefore, scoreAfter));
		json_decref(snapBefore);
		json_decref(scoreBefore);
		json_decref(snapAfter);
		json_decref(scoreAfter);
	}

	// The patch data of Hosking does not change while the clock runs.
	{
		json_t* before = p.hosking.m.dataToJson();
		for (int k = 0; k < 5; ++k) {
			for (int i = 0; i < PERIOD; ++i) {
				p.clockVolts = i < 240 ? 10.f : 0.f;
				p.tick();
			}
		}
		json_t* after = p.hosking.m.dataToJson();
		CHECK(json_equal(before, after));
		CHECK(json_object_get(after, "clockCount") == nullptr);
		json_decref(before);
		json_decref(after);
	}

	if (failures == 0)
		std::printf("Score with Hosking and Hosking Snap: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
