// Tests of the Hosking Rack module without the Rack window: knobs, clock, outputs, save and load.
// Run with: make test-rack

#include "../src/Hosking.cpp"
#include "../src/HoskingCV.cpp"
#include "../src/HoskingMidi.cpp"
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

struct Harness {
	Hosking m;
	Module::ProcessArgs args{};
	Harness() {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		m.inputs[Hosking::CLOCK_INPUT].channels = 1;
		m.inputs[Hosking::RESET_INPUT].channels = 1;
		// Rack sets channels to 0 on an output with no cable. 1 means "a cable is connected".
		for (int i = 0; i < Hosking::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
	}
	void tick(int samples = 1) {
		for (int i = 0; i < samples; ++i) {
			m.process(args);
			++args.frame;
		}
	}
	// One clock pulse, 10 ms long, then wait. One call is 100 ms.
	void clock() {
		m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
		tick(480);
		m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
		tick(4320);
	}
	void reset() {
		m.inputs[Hosking::RESET_INPUT].setVoltage(10.f);
		tick(48);
		m.inputs[Hosking::RESET_INPUT].setVoltage(0.f);
		tick(48);
	}
	void set(int track, int which, float value) {
		m.params[Hosking::paramId(track, which)].setValue(value);
	}
	// Pitch of each of the next `count` steps of a track. The gate must be high on each step.
	std::vector<float> notes(int track, int count) {
		std::vector<float> result;
		for (int i = 0; i < count; ++i) {
			m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
			tick(480);
			CHECK(m.outputs[Hosking::GATE_OUTPUT + track].getVoltage() == 10.f);
			result.push_back(m.outputs[Hosking::VOCT_OUTPUT + track].getVoltage());
			m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
			tick(4320);
		}
		return result;
	}
};

static void testDefaultsAndUnits() {
	Harness h;
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 5000);
	CHECK(h.m.engine.tracks[0].steps == 16);
	CHECK(std::fabs(h.m.engine.tracks[0].density - 0.7) < 1e-9);
	CHECK(h.m.engine.tracks[1].density == 0.0);
	CHECK(h.m.engine.tracks[0].difference == 0.5);
	CHECK(h.m.engine.tracks[0].tempo == 2);
	h.set(0, Hosking::DIFFERENCE, 20.f);
	h.set(0, Hosking::AR, -18.f);
	h.set(0, Hosking::VARIATION, 5.f);
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(2, Hosking::SEED, 123.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == 1.0);
	CHECK(h.m.engine.tracks[0].ar == -0.9);
	CHECK(h.m.engine.tracks[0].variation == 0.25);
	CHECK(h.m.engine.tracks[0].density == 1.0);
	CHECK(h.m.engine.tracks[2].seed == 123);
	CHECK(h.m.engine.tracks[1].seed == 5000);
}

static void testGateAndSilentTracks() {
	Harness h;
	h.set(0, Hosking::DENSITY, 20.f);
	h.tick(64);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(10);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 10.f);
	for (int t = 1; t < 4; ++t)
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + t].getVoltage() == 0.f);
	// Default step length is 100 ms before the clock rate is known. The gate is half of that.
	h.tick(2300);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 10.f);
	h.tick(200);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 0.f);
}

static void testTracksAreVariations() {
	Harness h;
	for (int t = 0; t < 4; ++t) {
		h.set(t, Hosking::DENSITY, 20.f);
		h.set(t, Hosking::DISPERSION, 20.f);
	}
	h.set(2, Hosking::VARIATION, 20.f);
	h.set(3, Hosking::TRANSPOSE, 7.f);
	h.tick(64);
	std::vector<float> a, b, c, d;
	for (int i = 0; i < 16; ++i) {
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
		h.tick(480);
		a.push_back(h.m.outputs[Hosking::VOCT_OUTPUT + 0].getVoltage());
		b.push_back(h.m.outputs[Hosking::VOCT_OUTPUT + 1].getVoltage());
		c.push_back(h.m.outputs[Hosking::VOCT_OUTPUT + 2].getVoltage());
		d.push_back(h.m.outputs[Hosking::VOCT_OUTPUT + 3].getVoltage());
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
		h.tick(4320);
	}
	CHECK(a == b);          // same settings, variation 0: the same melody
	CHECK(a != c);          // variation 1: a different melody
	CHECK(a[0] == c[0]);    // that starts on the same note
	for (int i = 0; i < 16; ++i)
		CHECK(std::fabs(d[i] - a[i] - 1.f) < 1e-5f);  // 7 degrees of a 7-note scale = 1 octave
	// The melody repeats after 16 steps, and reset starts it again.
	std::vector<float> again = h.notes(0, 16);
	CHECK(again == a);
	h.notes(0, 5);
	h.reset();
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 0.f);
	CHECK(h.notes(0, 16) == a);
}

static void testMuteSwitch() {
	Harness h;
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(1, Hosking::DENSITY, 20.f);
	h.tick(64);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(64);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 1].getVoltage() == 10.f);
	// Mute track 2: its gate stops, track 1 continues.
	h.m.params[Hosking::MUTE_PARAM + 1].setValue(1.f);
	h.tick(64);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 1].getVoltage() == 0.f);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 10.f);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
	h.tick(4320);
	for (int i = 0; i < 4; ++i) {
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
		h.tick(480);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 1].getVoltage() == 0.f);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage() == 10.f);
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
		h.tick(4320);
	}
	// Play again: the same note as track 1, because the two tracks have the same settings.
	h.m.params[Hosking::MUTE_PARAM + 1].setValue(0.f);
	h.tick(64);  // Hosking reads its controls each 32 samples
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(480);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 1].getVoltage() == 10.f);
	CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + 1].getVoltage() == h.m.outputs[Hosking::VOCT_OUTPUT + 0].getVoltage());
	// The mute is a parameter after the 40 track controls, and randomize does not change it.
	CHECK(Hosking::MUTE_PARAM == 40);
	CHECK(!h.m.paramQuantities[Hosking::MUTE_PARAM]->randomizeEnabled);
}

// Change a control of one track in the same way as the panel does: set the value, then report the change.
static void turn(Harness& h, int track, int which, float value) {
	int id = Hosking::paramId(track, which);
	float before = h.m.params[id].getValue();
	h.m.params[id].setValue(value);
	hoskingControlChanged(&h.m, id, before);
}

static float get(Harness& h, int track, int which) {
	return h.m.params[Hosking::paramId(track, which)].getValue();
}

static void testAllTracksMode() {
	Harness h;
	const int W = Hosking::TRANSPOSE;  // range -7 to 7
	h.set(0, W, 0.f);
	h.set(1, W, 2.f);
	h.set(2, W, 4.f);
	h.set(3, W, -7.f);

	// ALL mode off: a change on one track changes only that track.
	turn(h, 0, W, 3.f);
	CHECK(get(h, 1, W) == 2.f && get(h, 2, W) == 4.f && get(h, 3, W) == -7.f);
	turn(h, 0, W, 0.f);

	// ALL mode on: the other tracks make the same change and keep their distances.
	h.m.setAllTracks(true);
	turn(h, 0, W, 1.f);
	CHECK(get(h, 0, W) == 1.f && get(h, 1, W) == 3.f && get(h, 2, W) == 5.f && get(h, 3, W) == -6.f);

	// For Rack undo: the old values of the other tracks, one time only. No value for the track that you changed.
	float oldValue = 99.f;
	CHECK(h.m.allUndoPending);
	CHECK(!h.m.takeAllUndo(0, W, oldValue));
	CHECK(h.m.takeAllUndo(1, W, oldValue) && oldValue == 2.f);
	CHECK(h.m.takeAllUndo(2, W, oldValue) && oldValue == 4.f);
	CHECK(h.m.takeAllUndo(3, W, oldValue) && oldValue == -7.f);
	CHECK(!h.m.takeAllUndo(1, W, oldValue));

	// A track stops at the end of the range. The others continue.
	turn(h, 0, W, 6.f);
	CHECK(get(h, 1, W) == 7.f && get(h, 2, W) == 7.f && get(h, 3, W) == -1.f);
	// The undo log keeps the first old value when there is more than one change (a knob drag).
	turn(h, 0, W, 7.f);
	CHECK(get(h, 3, W) == 0.f);
	CHECK(h.m.takeAllUndo(3, W, oldValue) && oldValue == -6.f);
	// When the change goes back, each track returns to its correct distance.
	turn(h, 0, W, 1.f);
	CHECK(get(h, 1, W) == 3.f && get(h, 2, W) == 5.f && get(h, 3, W) == -6.f);

	// A change from a different source (for example Rack undo) is the new start point of that track.
	turn(h, 0, W, 7.f);              // track 2 stops at 7, its target is 9
	h.set(1, W, 0.f);                // direct change, no report
	turn(h, 0, W, 6.f);
	CHECK(get(h, 1, W) == -1.f);
	// A change with the control of a track that stopped at the limit also gives a new start point.
	turn(h, 0, W, 1.f);              // track 3: target 5, value 5
	turn(h, 0, W, 7.f);              // track 3: target 11, value 7
	turn(h, 2, W, 6.f);              // by hand: 7 to 6. The others go down 1.
	CHECK(get(h, 0, W) == 6.f);
	turn(h, 0, W, 5.f);
	CHECK(get(h, 2, W) == 5.f);

	// Each control is independent: the other nine controls did not change.
	CHECK(get(h, 1, Hosking::STEPS) == 16.f && get(h, 2, Hosking::SEED) == 5000.f);

	// Tracks with the same value keep the same value (a new seed for all tracks).
	turn(h, 2, Hosking::SEED, 1234.f);
	for (int t = 0; t < 4; ++t)
		CHECK(get(h, t, Hosking::SEED) == 1234.f);
	// TEMPO is a switch: one position up on all tracks.
	h.set(1, Hosking::TEMPO, 1.f);
	turn(h, 0, Hosking::TEMPO, 3.f);
	CHECK(get(h, 1, Hosking::TEMPO) == 2.f && get(h, 2, Hosking::TEMPO) == 3.f);

	// A mute is not a track control: no change on the other tracks.
	h.m.params[Hosking::MUTE_PARAM].setValue(1.f);
	hoskingControlChanged(&h.m, Hosking::MUTE_PARAM, 0.f);
	CHECK(h.m.params[Hosking::MUTE_PARAM + 1].getValue() == 0.f);

	// While Rack resets the module, each track goes to its own default.
	h.m.allSuspended = true;
	turn(h, 0, W, 0.f);
	h.m.allSuspended = false;
	CHECK(get(h, 1, W) != 0.f || get(h, 2, W) != 0.f);

	// The ten controls of each track report their changes. The mute does not.
	CHECK(dynamic_cast<Hosking::TrackQuantity*>(h.m.paramQuantities[Hosking::paramId(3, Hosking::SEED)]) != nullptr);
	CHECK(dynamic_cast<Hosking::TrackSwitchQuantity*>(h.m.paramQuantities[Hosking::paramId(3, Hosking::TEMPO)]) != nullptr);
	CHECK(dynamic_cast<Hosking::TrackSwitchQuantity*>(h.m.paramQuantities[Hosking::MUTE_PARAM]) == nullptr);

	// The mode is in the patch.
	json_t* saved = h.m.dataToJson();
	Hosking restored;
	CHECK(!restored.allTracks);
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.allTracks);
}

static void testPolyChannels() {
	Harness h;
	for (int t = 0; t < 4; ++t)
		h.m.voiceCount[t] = 3;
	h.set(0, Hosking::DENSITY, 20.f);
	h.tick(64);
	for (int t = 0; t < 4; ++t) {
		CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + t].getChannels() == 3);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + t].getChannels() == 3);
	}
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(10);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage(0) == 10.f);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage(1) == 0.f);
}

// Each track has its own poly channels: a mono track and a poly track at the same time.
static void testPolyChannelsForEachTrack() {
	Harness h;
	h.m.voiceCount[0] = 1;
	h.m.voiceCount[1] = 4;
	h.m.voiceCount[2] = 2;
	h.m.voiceCount[3] = 8;
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(1, Hosking::DENSITY, 20.f);
	h.tick(64);
	int expected[4] = {1, 4, 2, 8};
	for (int t = 0; t < 4; ++t) {
		CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + t].getChannels() == expected[t]);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + t].getChannels() == expected[t]);
	}
	// Track 1 is mono: each note uses channel 1. Track 2 is poly: the notes go to channels 1, 2, 3, 4.
	for (int step = 0; step < 4; ++step) {
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
		h.tick(10);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 0].getVoltage(0) == 10.f);
		CHECK(h.m.outputs[Hosking::GATE_OUTPUT + 1].getVoltage(step) == 10.f);
		CHECK(h.m.engine.nextVoice[1] == (step + 1) % 4);
		CHECK(h.m.engine.nextVoice[0] == 0);
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
		h.tick(10);
	}
}

static void testAllTracksOnFirstOutput() {
	Harness h;
	for (int t = 0; t < 4; ++t)
		h.set(t, Hosking::DENSITY, 20.f);
	// Different seeds, so that the four tracks play different notes.
	h.set(1, Hosking::SEED, 111.f);
	h.set(2, Hosking::SEED, 222.f);
	h.set(3, Hosking::SEED, 333.f);
	h.m.params[Hosking::MUTE_PARAM + 2].setValue(1.f);
	for (int t = 0; t < 4; ++t)
		h.m.voiceCount[t] = 3;  // not used in this mode: each track is mono
	h.m.mergedOutput = true;
	h.tick(64);
	Output& pitch = h.m.outputs[Hosking::VOCT_OUTPUT];
	Output& gate = h.m.outputs[Hosking::GATE_OUTPUT];
	bool differentNotes = false;
	for (int step = 0; step < 8; ++step) {
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
		h.tick(480);
		// V1 and G1: always four channels, channel = track.
		CHECK(pitch.getChannels() == 4 && gate.getChannels() == 4);
		CHECK(gate.getVoltage(0) == 10.f && gate.getVoltage(1) == 10.f && gate.getVoltage(3) == 10.f);
		// A muted track keeps its channel, with the gate low.
		CHECK(gate.getVoltage(2) == 0.f);
		// The other jacks continue to carry one track each, mono, with the same note as the channel.
		for (int t = 1; t < 4; ++t) {
			CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + t].getChannels() == 1);
			CHECK(h.m.outputs[Hosking::GATE_OUTPUT + t].getChannels() == 1);
			CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + t].getVoltage() == pitch.getVoltage(t));
			CHECK(h.m.outputs[Hosking::GATE_OUTPUT + t].getVoltage() == gate.getVoltage(t));
		}
		if (pitch.getVoltage(0) != pitch.getVoltage(1) || pitch.getVoltage(0) != pitch.getVoltage(3))
			differentNotes = true;
		h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
		h.tick(4320);
		CHECK(gate.getVoltage(0) == 0.f && gate.getVoltage(3) == 0.f);
	}
	CHECK(differentNotes);

	// The tooltip names of V1 and G1 show the mode.
	CHECK(h.m.outputInfos[Hosking::VOCT_OUTPUT]->getName() == "Tracks 1 to 4 V/oct (channel = track)");
	CHECK(h.m.outputInfos[Hosking::GATE_OUTPUT]->getName() == "Tracks 1 to 4 gate (channel = track)");
	CHECK(h.m.outputInfos[Hosking::VOCT_OUTPUT + 1]->getName() == "Track 2 V/oct");

	// The mode is in the patch.
	json_t* saved = h.m.dataToJson();
	Hosking restored;
	CHECK(!restored.mergedOutput);
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.mergedOutput);

	// Back to one track for each jack: the poly channels setting is in use again.
	h.m.mergedOutput = false;
	h.tick(64);
	for (int t = 0; t < 4; ++t)
		CHECK(h.m.outputs[Hosking::VOCT_OUTPUT + t].getChannels() == 3);
	CHECK(h.m.outputInfos[Hosking::VOCT_OUTPUT]->getName() == "Track 1 V/oct");
}

static void testRootAndScaleMenu() {
	Harness h;
	h.set(0, Hosking::DENSITY, 20.f);
	h.tick(64);
	std::vector<float> c = h.notes(0, 8);
	h.reset();
	h.m.root = 7;
	h.tick(64);
	std::vector<float> g = h.notes(0, 8);
	for (int i = 0; i < 8; ++i)
		CHECK(std::fabs(g[i] - c[i] - 7.f / 12.f) < 1e-5f);
}

static void testSaveAndLoad() {
	Harness h;
	h.m.root = 4;
	h.m.scaleIndex = 8;
	h.m.voiceCount[0] = 1;
	h.m.voiceCount[1] = 5;
	h.m.voiceCount[2] = 2;
	h.m.voiceCount[3] = 8;
	h.m.selectedTrack = 2;
	h.tick(64);
	for (int i = 0; i < 6; ++i)
		h.clock();
	json_t* saved = h.m.dataToJson();
	Hosking restored;
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.root == 4);
	CHECK(restored.scaleIndex == 8);
	CHECK(restored.voiceCount[0] == 1);
	CHECK(restored.voiceCount[1] == 5);
	CHECK(restored.voiceCount[2] == 2);
	CHECK(restored.voiceCount[3] == 8);
	CHECK(restored.engine.voiceCounts[1] == 5);
	CHECK(restored.selectedTrack == 2);
	CHECK(restored.engine.positions[0] == 5);
	CHECK(restored.engine.global.scaleIndex == 8);
}

// A patch from version 0.8 or earlier has one "voiceCount" for all tracks. Each track gets it.
static void testLoadOldPolyChannels() {
	json_t* old = json_object();
	json_object_set_new(old, "voiceCount", json_integer(4));
	Hosking restored;
	restored.dataFromJson(old);
	json_decref(old);
	for (int t = 0; t < 4; ++t) {
		CHECK(restored.voiceCount[t] == 4);
		CHECK(restored.engine.voiceCounts[t] == 4);
	}
}

static void testOutputsStayFinite() {
	for (float rate : {44100.f, 48000.f, 192000.f}) {
		Harness h;
		h.args.sampleRate = rate;
		h.args.sampleTime = 1.f / rate;
		for (int t = 0; t < 4; ++t) {
			h.set(t, Hosking::DENSITY, 20.f);
			h.set(t, Hosking::TEMPO, (float) (t + 1));
			h.set(t, Hosking::DIFFERENCE, 20.f);
			h.set(t, Hosking::AR, 18.f);
			h.set(t, Hosking::STEPS, 64.f);
		}
		for (int i = 0; i < 200; ++i)
			h.clock();
		for (int t = 0; t < 4; ++t) {
			float v = h.m.outputs[Hosking::VOCT_OUTPUT + t].getVoltage();
			CHECK(std::isfinite(v) && v > -5.f && v < 5.f);
		}
	}
}

// A Hosking CV expander to the right of Hosking.
struct ExpanderHarness : Harness {
	HoskingCV cv;
	ExpanderHarness() {
		cv.model = modelHoskingCV;
		m.model = modelHosking;
		m.rightExpander.module = &cv;
		cv.leftExpander.module = &m;
	}
	// Connect a cable to an expander input and set its voltage.
	void volts(HoskingCV& expander, int which, float v) {
		expander.inputs[HoskingCV::MOD_INPUT + which].channels = 1;
		expander.inputs[HoskingCV::MOD_INPUT + which].setVoltage(v);
	}
};

static void testExpanderAddsToTheKnob() {
	ExpanderHarness h;
	h.tick(64);
	// No cable: no change, and no modulation mark.
	CHECK(h.m.engine.tracks[0].difference == 0.5);
	CHECK(!h.m.modulated[0][Hosking::DIFFERENCE]);

	// Knob fully left + 10 V = fully right.
	h.set(0, Hosking::DIFFERENCE, -20.f);
	h.volts(h.cv, Hosking::DIFFERENCE, 10.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == 1.0);
	CHECK(h.m.modulated[0][Hosking::DIFFERENCE]);
	CHECK(h.m.inUse[0][Hosking::DIFFERENCE] == 20.f);
	CHECK(h.m.params[Hosking::paramId(0, Hosking::DIFFERENCE)].getValue() == -20.f);  // the knob does not move

	// 5 V = half of the range.
	h.volts(h.cv, Hosking::DIFFERENCE, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == 0.0);

	// The voltage adds to the knob value, and the result stops at the end of the range.
	h.set(0, Hosking::DIFFERENCE, 10.f);
	h.volts(h.cv, Hosking::DIFFERENCE, 2.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == 0.9);
	h.volts(h.cv, Hosking::DIFFERENCE, 9.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == 1.0);
	h.volts(h.cv, Hosking::DIFFERENCE, -10.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].difference == -1.0);

	// Whole-number controls.
	h.set(0, Hosking::SEED, 0.f);
	h.volts(h.cv, Hosking::SEED, 2.5f);
	h.set(0, Hosking::STEPS, 1.f);
	h.volts(h.cv, Hosking::STEPS, 10.f);
	h.set(0, Hosking::TEMPO, 0.f);
	h.volts(h.cv, Hosking::TEMPO, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 2500);
	CHECK(h.m.engine.tracks[0].steps == 64);
	CHECK(h.m.engine.tracks[0].tempo == 2);

	// Other tracks do not change.
	CHECK(h.m.engine.tracks[1].difference == 0.5);
	CHECK(!h.m.modulated[1][Hosking::DIFFERENCE]);
}

static void testExpanderTrackSelect() {
	ExpanderHarness h;
	h.cv.params[HoskingCV::TRACK_PARAM].setValue(3.f);
	h.volts(h.cv, Hosking::DISPERSION, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[2].dispersion == 1.0);
	CHECK(h.m.engine.tracks[0].dispersion == 0.5);
	CHECK(h.m.modulated[2][Hosking::DISPERSION]);
	CHECK(!h.m.modulated[0][Hosking::DISPERSION]);
	h.cv.params[HoskingCV::TRACK_PARAM].setValue(1.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[2].dispersion == 0.5);
	CHECK(h.m.engine.tracks[0].dispersion == 1.0);
}

static void testExpanderChainAndLink() {
	ExpanderHarness h;
	HoskingCV second;
	second.model = modelHoskingCV;
	h.cv.rightExpander.module = &second;
	second.leftExpander.module = &h.cv;
	second.params[HoskingCV::TRACK_PARAM].setValue(4.f);
	h.volts(h.cv, Hosking::TRANSPOSE, 5.f);       // track 1: +7 of a range of 14
	h.volts(second, Hosking::TRANSPOSE, -5.f);    // track 4: -7
	h.tick(64);
	CHECK(h.m.engine.tracks[0].transpose == 7);
	CHECK(h.m.engine.tracks[3].transpose == -7);

	// Two expanders on the same track: the voltages add.
	second.params[HoskingCV::TRACK_PARAM].setValue(1.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].transpose == 0);
	CHECK(h.m.engine.tracks[3].transpose == 0);

	// Each expander knows if a Hosking is connected.
	Module::ProcessArgs args{};
	for (int i = 0; i < 300; ++i) {
		h.cv.process(args);
		second.process(args);
	}
	CHECK(h.cv.linked);
	CHECK(second.linked);
	HoskingCV alone;
	alone.model = modelHoskingCV;
	for (int i = 0; i < 300; ++i)
		alone.process(args);
	CHECK(!alone.linked);

	// With the expander removed, the knob value is in use again.
	h.m.rightExpander.module = nullptr;
	h.tick(64);
	CHECK(h.m.engine.tracks[0].transpose == 0);
	CHECK(!h.m.modulated[0][Hosking::TRANSPOSE]);
}

static void testMidiExpanderInTheRow() {
	// Hosking, Hosking MIDI, Hosking CV: the CV expander still works and both find Hosking.
	Harness h;
	HoskingMidi midi;
	HoskingCV cv;
	h.m.model = modelHosking;
	midi.model = modelHoskingMidi;
	cv.model = modelHoskingCV;
	h.m.rightExpander.module = &midi;
	midi.leftExpander.module = &h.m;
	midi.rightExpander.module = &cv;
	cv.leftExpander.module = &midi;
	cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION].channels = 1;
	cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION].setVoltage(5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 1.0);
	CHECK(hoskingFindHost(&midi) == &h.m);
	CHECK(hoskingFindHost(&cv) == &h.m);
	HoskingMidi alone;
	alone.model = modelHoskingMidi;
	CHECK(hoskingFindHost(&alone) == NULL);

	midi.view = HoskingMidi::VIEW_TIME;
	midi.hidden[2] = true;
	json_t* saved = midi.dataToJson();
	HoskingMidi restored;
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.view == HoskingMidi::VIEW_TIME);
	CHECK(restored.hidden[2]);
	CHECK(!restored.hidden[0]);
}

int main() {
	testMidiExpanderInTheRow();
	testExpanderAddsToTheKnob();
	testExpanderTrackSelect();
	testExpanderChainAndLink();
	testDefaultsAndUnits();
	testGateAndSilentTracks();
	testTracksAreVariations();
	testMuteSwitch();
	testAllTracksMode();
	testPolyChannels();
	testPolyChannelsForEachTrack();
	testAllTracksOnFirstOutput();
	testRootAndScaleMenu();
	testSaveAndLoad();
	testLoadOldPolyChannels();
	testOutputsStayFinite();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Hosking Rack module tests passed\n");
	return 0;
}
