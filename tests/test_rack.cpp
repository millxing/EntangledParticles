// Tests of the Hosking Rack module without the Rack window: knobs, clock, outputs, save and load.
// Run with: make test-rack

#include "../src/Hosking.cpp"
#include "../src/HoskingCV.cpp"
#include "../src/HoskingMidi.cpp"
#include "../src/HoskingSnap.cpp"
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
	virtual ~Harness() {}
	// The expanders of a harness that has them.
	virtual void processExpanders() {}
	void tick(int samples = 1) {
		for (int i = 0; i < samples; ++i) {
			m.process(args);
			processExpanders();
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
	CHECK(h.m.engine.global.root == 5 && h.m.engine.global.scaleIndex == 5);
	for (const auto& track : h.m.engine.tracks)
		CHECK(std::fabs(track.density - 0.7) < 1e-9);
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
	for (int t = 1; t < hosking::TRACK_COUNT; ++t)
		h.set(t, Hosking::DENSITY, 0.f);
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
	h.m.root = 0;  // Compare the same notes in C and G.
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
	// The position in the loop is not saved, so the patch data does not change while the clock runs.
	h.clock();
	json_t* later = h.m.dataToJson();
	CHECK(json_equal(saved, later));
	json_decref(later);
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
	// A loaded patch starts before step 1, the same as after a reset.
	CHECK(restored.engine.clockCount() == 0);
	CHECK(restored.engine.positions[0] == -1);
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

// A polyphonic cable: channel N goes to track N. The menu switch gives the earlier behaviour.
static void testExpanderPolyphonicCable() {
	ExpanderHarness h;
	CHECK(h.cv.polyTracks == 1);  // a new module
	h.cv.params[HoskingCV::TRACK_PARAM].setValue(3.f);
	Input& input = h.cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION];
	input.channels = 6;  // channels 5 and 6 have no track
	const float volts[6] = {5.f, -5.f, 2.5f, 0.f, 5.f, 5.f};
	for (int c = 0; c < 6; ++c)
		input.setVoltage(volts[c], c);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 1.0);
	CHECK(h.m.engine.tracks[1].dispersion == 0.0);
	CHECK(h.m.engine.tracks[2].dispersion == 0.75);
	CHECK(h.m.engine.tracks[3].dispersion == 0.5);
	for (int t = 0; t < 4; ++t)
		CHECK(h.m.modulated[t][Hosking::DISPERSION]);
	CHECK(h.cv.polyTrackCount(HoskingCV::MOD_INPUT + Hosking::DISPERSION) == 4);

	// Two channels change tracks 1 and 2 only.
	input.channels = 2;
	h.tick(64);
	CHECK(h.m.engine.tracks[2].dispersion == 0.5);
	CHECK(!h.m.modulated[2][Hosking::DISPERSION]);
	CHECK(h.cv.polyTrackCount(HoskingCV::MOD_INPUT + Hosking::DISPERSION) == 2);

	// A mono cable on a different input of the same expander goes to the track of the knob.
	h.volts(h.cv, Hosking::TRANSPOSE, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[2].transpose == 7);
	CHECK(h.m.engine.tracks[0].transpose == 0);

	// Switch off: channel 1 goes to the track of the knob, the other channels do nothing.
	h.cv.polyTracks = 0;
	h.tick(64);
	CHECK(h.m.engine.tracks[2].dispersion == 1.0);
	CHECK(h.m.engine.tracks[0].dispersion == 0.5);
	CHECK(h.m.engine.tracks[1].dispersion == 0.5);
	CHECK(h.cv.polyTrackCount(HoskingCV::MOD_INPUT + Hosking::DISPERSION) == 0);

	// A patch from before this setting has no saved value: the module reads channel 1 only.
	// A patch with the value keeps it.
	HoskingCV old;
	json_t* saved = json_pack("{s:s, s:{s:b}}", "version", "2.0.99", "data", "darkPanel", 1);
	old.keepOldCableRule(saved);
	old.dataFromJson(json_object_get(saved, "data"));
	json_decref(saved);
	CHECK(old.polyTracks == 0);
	HoskingCV fresh;
	json_t* data = fresh.dataToJson();
	CHECK(json_integer_value(json_object_get(data, "polyTracks")) == 1);
	json_t* root = json_pack("{s:s, s:o}", "version", "2.0.99", "data", data);
	HoskingCV again;
	again.polyTracks = 0;
	again.keepOldCableRule(root);
	again.dataFromJson(json_object_get(root, "data"));
	json_decref(root);
	CHECK(again.polyTracks == 1);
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

// Hosking with a Hosking Snap at its right side.
struct SnapHarness : Harness {
	HoskingSnap snap;
	SnapHarness() {
		m.model = modelHosking;
		snap.model = modelHoskingSnap;
		m.rightExpander.module = &snap;
		snap.leftExpander.module = &m;
	}
	void processExpanders() override {
		snap.process(args);
	}
	// Push a button of the Snap.
	void press(int param) {
		snap.params[param].setValue(1.f);
		tick(4);
		snap.params[param].setValue(0.f);
		tick(4);
	}
	// A short pulse at an input of the Snap.
	void pulse(int input) {
		snap.inputs[input].channels = 1;
		snap.inputs[input].setVoltage(10.f);
		tick(4);
		snap.inputs[input].setVoltage(0.f);
		tick(4);
	}
	void play(bool on) {
		snap.params[HoskingSnap::PLAY_PARAM].setValue(on ? 1.f : 0.f);
	}
	void slotVolts(float v) {
		snap.inputs[HoskingSnap::SLOT_INPUT].channels = 1;
		snap.inputs[HoskingSnap::SLOT_INPUT].setVoltage(v);
	}
	// Save the values in use to a slot (0 = slot 1).
	void saveTo(int slot) {
		press(HoskingSnap::SLOT_PARAM + slot);
		press(HoskingSnap::SAVE_PARAM);
	}
};

static void testSnapSaveAndPlay() {
	SnapHarness h;
	// With the menu item "LIVE continues from the slot" off, the knobs never move.
	// (testSnapLiveContinues is for the menu item on.)
	h.snap.keepOnLive = false;
	h.set(0, Hosking::SEED, 1234.f);
	h.set(0, Hosking::STEPS, 8.f);
	h.set(2, Hosking::TRANSPOSE, 3.f);
	h.tick(64);
	CHECK(h.snap.link == HoskingSnap::LINK_FIRST);
	CHECK(!h.snap.slotUsed[0]);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotUsed[0]);
	CHECK(!h.snap.slotUsed[1]);
	CHECK(h.snap.savedFlash > 0);
	// The button gives data for Rack undo: the slot was empty before.
	CHECK(h.snap.undoPending);
	CHECK(h.snap.undoSlot == 0);
	CHECK(!h.snap.undoUsed);

	// With PLAY off, Hosking is live: the knobs are in use.
	h.set(0, Hosking::SEED, 99.f);
	h.set(2, Hosking::TRANSPOSE, -2.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 99);
	CHECK(h.m.slotInUse == -1);
	CHECK(!h.m.slotPlays[0]);

	// PLAY: the slot replaces the knobs, and the knobs do not move. No clock runs, so the change is immediate.
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1234);
	CHECK(h.m.engine.tracks[0].steps == 8);
	CHECK(h.m.engine.tracks[2].transpose == 3);
	CHECK(h.m.params[Hosking::paramId(0, Hosking::SEED)].getValue() == 99.f);
	CHECK(h.m.inUse[0][Hosking::SEED] == 1234.f);
	CHECK(h.m.slotInUse == 0);
	CHECK(h.snap.hostSlot == 0);
	for (int t = 0; t < 4; ++t)
		CHECK(h.m.slotPlays[t]);
	// A knob has no effect while the slot plays.
	h.set(0, Hosking::SEED, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1234);

	// An empty slot plays nothing: Hosking is live.
	h.press(HoskingSnap::SLOT_PARAM + 3);
	h.tick(64);
	CHECK(h.snap.shownSlot == 3);
	CHECK(h.m.engine.tracks[0].seed == 5);
	CHECK(h.m.slotInUse == -1);
	h.press(HoskingSnap::SLOT_PARAM + 0);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1234);

	// PLAY off: live again.
	h.play(false);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 5);
	CHECK(h.m.engine.tracks[2].transpose == -2);
	CHECK(!h.m.slotPlays[0]);

	// A bypassed Snap plays nothing. With the bypass off, the slot plays again.
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1234);
	h.snap.processBypass(h.args);
	for (int i = 0; i < 64; ++i)
		h.m.process(h.args);
	CHECK(h.m.engine.tracks[0].seed == 5);
	CHECK(h.m.slotInUse == -1);

	// A slot plays again and the Snap goes away: live immediately.
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1234);
	h.m.rightExpander.module = nullptr;
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 5);
	CHECK(h.m.slotInUse == -1);
}

static void testSnapHoldsTheVoltages() {
	// Hosking, Hosking CV, Hosking Snap. The slot holds knob + voltage.
	SnapHarness h;
	h.snap.keepOnLive = false;
	HoskingCV cv;
	cv.model = modelHoskingCV;
	h.m.rightExpander.module = &cv;
	cv.leftExpander.module = &h.m;
	cv.rightExpander.module = &h.snap;
	h.snap.leftExpander.module = &cv;
	cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION].channels = 1;
	cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION].setVoltage(-2.5f);  // 0.5 - 0.25
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 0.25);
	CHECK(h.m.modulated[0][Hosking::DISPERSION]);
	CHECK(h.snap.link == HoskingSnap::LINK_FIRST);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotCells[0][hoskingParamId(0, Hosking::DISPERSION)] == 5);

	// The voltage moves on. While the slot plays, the voltage has no effect and the value is not marked as modulated.
	cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION].setVoltage(5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 1.0);
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 0.25);
	CHECK(!h.m.modulated[0][Hosking::DISPERSION]);
	CHECK(h.m.slotPlays[0]);
	// A save while the slot plays gives the values that play, not knob + voltage.
	h.saveTo(1);
	CHECK(h.snap.slotCells[1][hoskingParamId(0, Hosking::DISPERSION)] == 5);
	h.play(false);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].dispersion == 1.0);
	CHECK(h.m.modulated[0][Hosking::DISPERSION]);
}

// Menu item "LIVE continues from the slot" (default: on). A track that goes from a slot to live
// keeps the values of the slot, because Hosking sets its knobs to them.
static void testSnapLiveContinues() {
	SnapHarness h;
	CHECK(h.snap.keepOnLive);
	const auto steps = [&](int t) { return h.m.params[Hosking::paramId(t, Hosking::STEPS)].getValue(); };
	const auto knobsTo30 = [&]() {
		for (int t = 0; t < 4; ++t)
			h.set(t, Hosking::STEPS, 30.f + t);
		h.m.root = 7;
		h.m.scaleIndex = 0;
	};
	for (int t = 0; t < 4; ++t)
		h.set(t, Hosking::STEPS, 10.f + t);
	h.m.root = 2;
	h.m.scaleIndex = 3;
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	knobsTo30();
	h.play(true);
	h.tick(64);
	// While the slot plays, the knobs do not move.
	CHECK(h.m.engine.tracks[0].steps == 10);
	CHECK(steps(0) == 30.f);
	CHECK(h.m.root == 7);
	CHECK(!h.m.keptPending);

	// PLAY off: live, with the values of the slot on the knobs and in the menu.
	h.play(false);
	h.tick(64);
	CHECK(h.m.slotInUse == -1);
	for (int t = 0; t < 4; ++t) {
		CHECK(!h.m.slotPlays[t]);
		CHECK(h.m.engine.tracks[t].steps == 10 + t);
		CHECK(steps(t) == 10.f + t);
	}
	CHECK(h.m.root == 2);
	CHECK(h.m.scaleIndex == 3);
	CHECK(h.m.engine.global.root == 2);
	// Data for Rack undo: the knob values before and after.
	CHECK(h.m.keptPending);
	CHECK(h.m.keptOld[1][Hosking::STEPS] == 31.f);
	CHECK(h.m.keptNew[1][Hosking::STEPS] == 11.f);
	CHECK(h.m.keptOld[0][Hosking::SEED] == h.m.keptNew[0][Hosking::SEED]);
	CHECK(h.m.keptOldRoot == 7 && h.m.keptNewRoot == 2);
	CHECK(h.m.keptOldScale == 0 && h.m.keptNewScale == 3);
	h.m.keptPending = false;
	// The knobs are in use again.
	h.set(0, Hosking::STEPS, 20.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 20);
	CHECK(!h.m.keptPending);

	// A TRACKS button off: only that track goes to the knobs. The slot still gives the key.
	knobsTo30();
	h.play(true);
	h.tick(64);
	h.snap.params[HoskingSnap::TRACK_PARAM + 1].setValue(0.f);
	h.tick(64);
	CHECK(!h.m.slotPlays[1] && h.m.slotPlays[0]);
	CHECK(h.m.engine.tracks[1].steps == 11);
	CHECK(steps(1) == 11.f);
	CHECK(steps(0) == 30.f);
	CHECK(steps(2) == 32.f);
	CHECK(h.m.root == 7);
	CHECK(h.m.keptPending);
	h.m.keptPending = false;
	// PLAY off: the other three tracks follow. Track 2 is live already, so its knob stays.
	h.set(1, Hosking::STEPS, 25.f);
	h.play(false);
	h.tick(64);
	CHECK(steps(0) == 10.f && steps(1) == 25.f && steps(2) == 12.f && steps(3) == 13.f);
	CHECK(h.m.root == 2);
	h.m.keptPending = false;
	h.snap.params[HoskingSnap::TRACK_PARAM + 1].setValue(1.f);

	// An empty slot: Hosking is live and continues from the slot that played.
	knobsTo30();
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);
	h.press(HoskingSnap::SLOT_PARAM + 3);
	h.tick(64);
	CHECK(h.m.slotInUse == -1);
	CHECK(h.m.engine.tracks[0].steps == 10);
	CHECK(steps(0) == 10.f);
	CHECK(h.m.root == 2);
	h.m.keptPending = false;
	// Then a changed knob and a save give a variation of slot 1 in slot 4.
	h.set(0, Hosking::STEPS, 9.f);
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotCells[3][hoskingParamId(0, Hosking::STEPS)] == 9);
	CHECK(h.snap.slotCells[3][hoskingParamId(1, Hosking::STEPS)] == 11);
	h.snap.clearSlot(3);
	h.press(HoskingSnap::SLOT_PARAM + 0);

	// The PLAY gate does not move the knobs.
	knobsTo30();
	h.snap.inputs[HoskingSnap::PLAY_INPUT].channels = 1;
	h.snap.inputs[HoskingSnap::PLAY_INPUT].setVoltage(10.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);
	h.snap.inputs[HoskingSnap::PLAY_INPUT].setVoltage(0.f);
	h.tick(64);
	CHECK(h.m.slotInUse == -1);
	CHECK(h.m.engine.tracks[0].steps == 30);
	CHECK(steps(0) == 30.f);
	CHECK(h.m.root == 7);
	CHECK(!h.m.keptPending);
	h.snap.inputs[HoskingSnap::PLAY_INPUT].channels = 0;
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);  // the switch is still at PLAY

	// A bypassed Snap does not move the knobs.
	h.snap.processBypass(h.args);
	for (int i = 0; i < 64; ++i)
		h.m.process(h.args);
	CHECK(h.m.slotInUse == -1);
	CHECK(h.m.engine.tracks[0].steps == 30);
	CHECK(!h.m.keptPending);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);

	// A SLOT voltage that goes to an empty slot does not move the knobs.
	h.snap.skipEmpty = false;
	h.slotVolts(5.6f);  // slot 5, empty
	h.tick(64);
	CHECK(h.snap.shownSlot == 4);
	CHECK(h.m.slotInUse == -1);
	CHECK(h.m.engine.tracks[0].steps == 30);
	CHECK(!h.m.keptPending);
	h.slotVolts(0.5f);  // slot 1
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);
	// But the PLAY switch does, also with a cable at SLOT.
	h.play(false);
	h.tick(64);
	CHECK(steps(0) == 10.f);
	CHECK(h.m.keptPending);
	h.m.keptPending = false;
	h.snap.inputs[HoskingSnap::SLOT_INPUT].channels = 0;
	h.snap.skipEmpty = true;

	// With the menu item off, the knobs do not move.
	h.snap.keepOnLive = false;
	knobsTo30();
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);
	h.play(false);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 30);
	CHECK(steps(0) == 30.f);
	CHECK(!h.m.keptPending);
	h.snap.keepOnLive = true;

	// With a clock, the change waits for the next pulse. Until then the slot plays and the
	// knobs do not move. At the pulse, the knobs change and the values that play stay the same.
	knobsTo30();
	h.play(true);
	h.tick(64);
	h.clock();
	h.clock();
	h.play(false);
	h.tick(200);
	CHECK(h.m.slotInUse == 0);
	CHECK(steps(0) == 30.f);
	h.clock();
	CHECK(h.m.slotInUse == -1);
	CHECK(steps(0) == 10.f);
	CHECK(h.m.engine.tracks[0].steps == 10);
}

// The same with a Hosking CV voltage: the knob goes to slot value - voltage, so that the value
// in use stays the value of the slot.
static void testSnapLiveContinuesWithVoltage() {
	SnapHarness h;
	HoskingCV cv;
	cv.model = modelHoskingCV;
	h.m.rightExpander.module = &cv;
	cv.leftExpander.module = &h.m;
	cv.rightExpander.module = &h.snap;
	h.snap.leftExpander.module = &cv;
	Input& input = cv.inputs[HoskingCV::MOD_INPUT + Hosking::DISPERSION];
	const int id = Hosking::paramId(0, Hosking::DISPERSION);
	input.channels = 1;
	input.setVoltage(-2.5f);  // knob 10 - 5 = 5
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotCells[0][id] == 5);
	input.setVoltage(-1.f);   // the voltage is now -2 units
	h.play(true);
	h.tick(64);
	h.play(false);
	h.tick(64);
	CHECK(h.m.slotInUse == -1);
	CHECK(h.m.params[id].getValue() == 7.f);
	CHECK(h.m.inUse[0][Hosking::DISPERSION] == 5.f);
	CHECK(h.m.engine.tracks[0].dispersion == 0.25);
	CHECK(h.m.modulated[0][Hosking::DISPERSION]);
	// A knob without a voltage goes to the slot value.
	CHECK(h.m.params[Hosking::paramId(0, Hosking::STEPS)].getValue() == 16.f);
	h.m.keptPending = false;
	// If the knob cannot go far enough, it goes to the end of its range.
	input.setVoltage(5.f);    // +10 units
	h.play(true);
	h.tick(64);
	h.play(false);
	h.tick(64);
	CHECK(h.m.params[id].getValue() == 0.f);
	CHECK(h.m.inUse[0][Hosking::DISPERSION] == 10.f);
}

static void testSnapTrackButtons() {
	SnapHarness h;
	for (int t = 0; t < 4; ++t)
		h.set(t, Hosking::STEPS, 10.f + t);
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	for (int t = 0; t < 4; ++t)
		h.set(t, Hosking::STEPS, 30.f + t);
	// The slots play on tracks 1 and 3 only. Tracks 2 and 4 stay live.
	h.snap.params[HoskingSnap::TRACK_PARAM + 1].setValue(0.f);
	h.snap.params[HoskingSnap::TRACK_PARAM + 3].setValue(0.f);
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 10);
	CHECK(h.m.engine.tracks[1].steps == 31);
	CHECK(h.m.engine.tracks[2].steps == 12);
	CHECK(h.m.engine.tracks[3].steps == 33);
	CHECK(h.m.slotPlays[0] && !h.m.slotPlays[1] && h.m.slotPlays[2] && !h.m.slotPlays[3]);
	// A live track still follows its knob.
	h.set(1, Hosking::STEPS, 5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[1].steps == 5);
	// A save takes all four tracks: the slot tracks from the slot, the live tracks from the knobs.
	h.saveTo(1);
	CHECK(h.snap.slotCells[1][hoskingParamId(0, Hosking::STEPS)] == 10);
	CHECK(h.snap.slotCells[1][hoskingParamId(1, Hosking::STEPS)] == 5);
	CHECK(h.snap.slotCells[1][hoskingParamId(3, Hosking::STEPS)] == 33);
}

static void testSnapRootAndScale() {
	SnapHarness h;
	h.m.root = 2;
	h.m.scaleIndex = 3;
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotCells[0][HoskingSnapSlot::ROOT] == 2);
	CHECK(h.snap.slotCells[0][HoskingSnapSlot::SCALE] == 3);
	h.m.root = 7;
	h.m.scaleIndex = 0;
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.global.root == 2);
	CHECK(h.m.engine.global.scaleIndex == 3);
	CHECK(h.m.keyFromSlot);
	CHECK(h.m.rootInUse == 2);
	CHECK(h.m.root == 7);  // the menu setting does not change
	// With the menu item off, the slot does not change the root note and the scale.
	h.snap.setsKey = false;
	h.tick(64);
	CHECK(h.m.engine.global.root == 7);
	CHECK(h.m.engine.global.scaleIndex == 0);
	CHECK(!h.m.keyFromSlot);
	CHECK(h.m.slotPlays[0]);
}

static void testSnapSlotSelect() {
	SnapHarness h;
	h.tick(64);
	// Data in slots 2, 4, and 7.
	h.saveTo(1);
	h.saveTo(3);
	h.saveTo(6);
	CHECK(h.snap.selected == 6);
	// In LIVE, the RST, NEXT, and SLOT inputs have no effect: the selected slot stays.
	h.pulse(HoskingSnap::RESET_INPUT);
	h.tick(100);
	CHECK(h.snap.selected == 6);
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 6);
	h.slotVolts(1.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 6);
	CHECK(!h.snap.byVoltage);
	// A pulse that started in LIVE does not count when PLAY comes on.
	h.snap.inputs[HoskingSnap::NEXT_INPUT].setVoltage(10.f);
	h.tick(4);
	h.play(true);
	h.tick(4);
	CHECK(h.snap.selected == 6);
	h.snap.inputs[HoskingSnap::NEXT_INPUT].setVoltage(0.f);
	// In PLAY, the voltage selects the slot in use.
	CHECK(h.snap.shownSlot == 1);
	CHECK(h.snap.byVoltage);
	h.snap.inputs[HoskingSnap::SLOT_INPUT].channels = 0;
	h.tick(4);
	// The slot buttons work in LIVE and in PLAY.
	h.play(false);
	h.press(HoskingSnap::SLOT_PARAM + 3);
	CHECK(h.snap.selected == 3);
	h.press(HoskingSnap::SLOT_PARAM + 6);
	h.play(true);
	h.tick(4);

	// The checks below are in PLAY.
	// RST goes to the first slot with data. NEXT goes to the next slot with data, and round again.
	h.pulse(HoskingSnap::RESET_INPUT);
	h.tick(100);
	CHECK(h.snap.selected == 1);
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 3);
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 6);
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 1);
	// RST and NEXT at the same time: the first slot, not the second.
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 3);
	h.snap.inputs[HoskingSnap::RESET_INPUT].setVoltage(10.f);
	h.snap.inputs[HoskingSnap::NEXT_INPUT].setVoltage(10.f);
	h.tick(4);
	h.snap.inputs[HoskingSnap::RESET_INPUT].setVoltage(0.f);
	h.snap.inputs[HoskingSnap::NEXT_INPUT].setVoltage(0.f);
	h.tick(100);
	CHECK(h.snap.selected == 1);
	// With the menu item off, NEXT and RST use all slots.
	h.snap.skipEmpty = false;
	h.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(h.snap.selected == 2);
	h.pulse(HoskingSnap::RESET_INPUT);
	h.tick(100);
	CHECK(h.snap.selected == 0);
	h.snap.skipEmpty = true;
	// With no data in a slot, NEXT stays where it is.
	SnapHarness empty;
	empty.play(true);
	empty.tick(4);
	empty.press(HoskingSnap::SLOT_PARAM + 2);
	CHECK(empty.snap.selected == 2);
	empty.pulse(HoskingSnap::NEXT_INPUT);
	CHECK(empty.snap.selected == 2);

	// The SLOT voltage selects the slot in use. 0 V to 10 V is divided between the slots with
	// data: here slots 2, 4, and 7, so three bands of 3.33 V. The selected slot (an empty one
	// here) has no effect on it.
	h.press(HoskingSnap::SLOT_PARAM + 5);
	const int data[3] = {1, 3, 6};
	for (int band = 0; band < 3; ++band) {
		const float middle = (band + 0.5f) * 10.f / 3.f;
		const float volts[3] = {middle - 1.4f, middle, middle + 1.4f};
		for (float v : volts) {
			h.slotVolts(v);
			h.tick(4);
			CHECK(h.snap.shownSlot == data[band]);
		}
	}
	CHECK(h.snap.selected == 5);
	CHECK(h.snap.byVoltage);
	// The two ends of the range: 0 V is the first slot with data, 10 V is the last.
	h.slotVolts(0.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	h.slotVolts(10.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 6);
	h.slotVolts(-0.05f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	h.slotVolts(10.05f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 6);
	// Outside 0 V to 10 V the bands continue, and the slots go round.
	h.slotVolts(-1.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 6);
	h.slotVolts(11.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	// -5 V to +5 V also goes through all slots with data, and through no other slot.
	bool seen[8] = {};
	for (int i = 0; i <= 100; ++i) {
		h.slotVolts(-5.f + 0.1f * i);
		h.tick(2);
		seen[h.snap.shownSlot.load()] = true;
	}
	for (int s = 0; s < 8; ++s)
		CHECK(seen[s] == (s == 1 || s == 3 || s == 6));
	// A little noise at the edge of a band (3.33 V) does not make the slot jump.
	h.slotVolts(2.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	h.slotVolts(3.4f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	h.slotVolts(3.5f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 3);
	h.slotVolts(3.3f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 3);
	h.slotVolts(3.1f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 1);
	// Hosking plays the slot that the voltage selects.
	h.slotVolts(4.f);
	h.tick(64);
	CHECK(h.snap.shownSlot == 3);
	CHECK(h.m.slotInUse == 3);
	CHECK(h.snap.hostSlot == 3);
	// SAVE writes to the selected slot, not to the slot that the voltage selects.
	CHECK(!h.snap.slotUsed[5]);
	h.press(HoskingSnap::SAVE_PARAM);
	CHECK(h.snap.slotUsed[5]);
	CHECK(h.snap.savedSlot == 5);
	// Now four slots have data (2, 4, 6, 7), so the bands are 2.5 V.
	CHECK(h.snap.shownSlot == 3);
	h.slotVolts(6.f);
	h.tick(64);
	CHECK(h.snap.shownSlot == 5);
	CHECK(h.m.slotInUse == 5);
	h.slotVolts(9.f);
	h.tick(64);
	CHECK(h.m.slotInUse == 6);
	// A save from the input also goes to the selected slot. It makes no undo step (a clock can send many).
	h.press(HoskingSnap::SLOT_PARAM + 0);
	h.snap.undoPending = false;
	CHECK(!h.snap.slotUsed[0]);
	h.pulse(HoskingSnap::SAVE_INPUT);
	CHECK(h.snap.slotUsed[0]);
	CHECK(!h.snap.undoPending);
	// A clear changes the bands back: three slots again.
	h.snap.clearSlot(0);
	h.snap.clearSlot(5);
	h.slotVolts(9.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 6);
	h.slotVolts(4.f);
	h.tick(4);
	CHECK(h.snap.shownSlot == 3);
	// With the menu item off, the voltage uses all eight slots: eight bands of 1.25 V.
	h.snap.skipEmpty = false;
	for (int band = 0; band < 8; ++band) {
		const float middle = (band + 0.5f) * 1.25f;
		const float volts[3] = {middle - 0.45f, middle, middle + 0.45f};
		for (float v : volts) {
			h.slotVolts(v);
			h.tick(4);
			CHECK(h.snap.shownSlot == band);
		}
	}
	h.snap.skipEmpty = true;
	// Without a cable, the selected slot is the slot in use.
	h.snap.inputs[HoskingSnap::SLOT_INPUT].channels = 0;
	h.tick(4);
	CHECK(h.snap.shownSlot == 0);
	CHECK(!h.snap.byVoltage);
	// If no slot has data, the voltage has no effect.
	empty.slotVolts(7.f);
	empty.tick(4);
	CHECK(empty.snap.shownSlot == 2);
	CHECK(!empty.snap.byVoltage);
}

static void testSnapPlayGate() {
	SnapHarness h;
	h.set(0, Hosking::STEPS, 7.f);
	h.tick(64);
	h.press(HoskingSnap::SAVE_PARAM);
	h.set(0, Hosking::STEPS, 20.f);
	// With a cable at PLAY, the gate replaces the switch.
	h.play(true);
	h.snap.inputs[HoskingSnap::PLAY_INPUT].channels = 1;
	h.snap.inputs[HoskingSnap::PLAY_INPUT].setVoltage(0.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 20);
	CHECK(!h.snap.playOn);
	h.snap.inputs[HoskingSnap::PLAY_INPUT].setVoltage(5.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 7);
	CHECK(h.snap.playOn);
	h.snap.inputs[HoskingSnap::PLAY_INPUT].setVoltage(0.f);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].steps == 20);
}

// The pitches of the first `count` steps of track 1 with this seed, all gates on.
static std::vector<float> snapReference(float seed, int count) {
	Harness h;
	h.set(0, Hosking::SEED, seed);
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(0, Hosking::DISPERSION, 20.f);
	h.tick(64);
	return h.notes(0, count);
}

static void testSnapChangesAtTheClock() {
	std::vector<float> a = snapReference(1111.f, 12);
	std::vector<float> b = snapReference(2222.f, 12);
	int different = 0;
	for (int i = 0; i < 12; ++i)
		different += a[i] != b[i];
	CHECK(different >= 6);

	SnapHarness h;
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(0, Hosking::DISPERSION, 20.f);
	h.set(0, Hosking::SEED, 1111.f);
	h.tick(64);
	h.saveTo(0);
	h.set(0, Hosking::SEED, 2222.f);
	h.tick(64);
	h.saveTo(1);
	h.press(HoskingSnap::SLOT_PARAM + 0);
	h.play(true);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1111);

	// Steps 1 to 4 from slot 1.
	std::vector<float> played = h.notes(0, 4);
	// Select slot 2 between two clocks. Hosking waits: slot 1 continues to play.
	h.press(HoskingSnap::SLOT_PARAM + 1);
	h.tick(200);
	CHECK(h.m.engine.tracks[0].seed == 1111);
	CHECK(h.m.slotInUse == 0);
	CHECK(h.m.slotWaits);
	CHECK(h.snap.hostWaits);
	// The change occurs at the next clock, before the step plays: steps 5 to 8 are from slot 2.
	std::vector<float> more = h.notes(0, 4);
	played.insert(played.end(), more.begin(), more.end());
	CHECK(h.m.engine.tracks[0].seed == 2222);
	CHECK(h.m.slotInUse == 1);
	CHECK(!h.m.slotWaits);
	for (int i = 0; i < 8; ++i)
		CHECK(played[i] == (i < 4 ? a[i] : b[i]));

	// A slot change that comes 5 samples after the clock edge is in time for that clock.
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(5);
	h.snap.params[HoskingSnap::SLOT_PARAM + 0].setValue(1.f);
	h.tick(475);
	h.snap.params[HoskingSnap::SLOT_PARAM + 0].setValue(0.f);
	CHECK(h.m.engine.tracks[0].seed == 1111);
	CHECK(h.m.outputs[Hosking::VOCT_OUTPUT].getVoltage() == a[8]);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
	h.tick(4320);

	// The clock pulse plays HOSKING_SNAP_CLOCK_DELAY samples late, and not earlier.
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(HOSKING_SNAP_CLOCK_DELAY);
	CHECK(h.m.outputs[Hosking::VOCT_OUTPUT].getVoltage() == a[8]);
	h.tick(1);
	CHECK(h.m.outputs[Hosking::VOCT_OUTPUT].getVoltage() == a[9]);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
	h.tick(4320);

	// The clock stops (more than two clock times with no pulse): a change is immediate.
	h.press(HoskingSnap::SLOT_PARAM + 1);
	h.tick(4800);
	CHECK(h.m.engine.tracks[0].seed == 1111);
	h.tick(48000);
	CHECK(h.m.engine.tracks[0].seed == 2222);
	CHECK(!h.m.slotWaits);
}

static void testSnapChangesImmediately() {
	SnapHarness h;
	h.snap.atClock = false;
	h.set(0, Hosking::DENSITY, 20.f);
	h.set(0, Hosking::SEED, 1111.f);
	h.tick(64);
	h.saveTo(0);
	h.set(0, Hosking::SEED, 2222.f);
	h.tick(64);
	h.saveTo(1);
	h.play(true);
	h.clock();
	h.clock();
	CHECK(h.m.engine.tracks[0].seed == 2222);
	h.press(HoskingSnap::SLOT_PARAM + 0);
	h.tick(64);
	CHECK(h.m.engine.tracks[0].seed == 1111);
	// In this mode, the clock pulse plays with no wait.
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(10.f);
	h.tick(1);
	CHECK(h.m.outputs[Hosking::GATE_OUTPUT].getVoltage() == 10.f);
	h.m.inputs[Hosking::CLOCK_INPUT].setVoltage(0.f);
}

static void testSnapSecondInTheRow() {
	// Hosking, Snap, Snap: Hosking uses only the first.
	SnapHarness h;
	HoskingSnap second;
	second.model = modelHoskingSnap;
	h.snap.rightExpander.module = &second;
	second.leftExpander.module = &h.snap;
	h.set(0, Hosking::STEPS, 7.f);
	h.tick(64);
	for (int i = 0; i < 8; ++i)
		second.process(h.args);
	CHECK(second.link == HoskingSnap::LINK_SECOND);
	CHECK(h.snap.link == HoskingSnap::LINK_FIRST);
	// SAVE and PLAY on the second have no effect.
	second.params[HoskingSnap::SAVE_PARAM].setValue(1.f);
	second.params[HoskingSnap::PLAY_PARAM].setValue(1.f);
	for (int i = 0; i < 8; ++i)
		second.process(h.args);
	CHECK(!second.slotUsed[0]);
	h.tick(64);
	CHECK(h.m.slotInUse == -1);
	HoskingSnap alone;
	alone.model = modelHoskingSnap;
	alone.process(h.args);
	CHECK(alone.link == HoskingSnap::LINK_NONE);
	CHECK(hoskingFindSnap(&h.m) == &h.snap);
}

static void testSnapSaveAndLoad() {
	SnapHarness h;
	h.set(1, Hosking::SEED, 4242.f);
	h.set(3, Hosking::SHIFT, -5.f);
	h.m.root = 9;
	h.m.scaleIndex = 2;
	h.tick(64);
	h.saveTo(4);
	h.snap.atClock = false;
	h.snap.setsKey = false;
	h.snap.skipEmpty = false;
	h.snap.keepOnLive = false;
	json_t* saved = h.snap.dataToJson();
	HoskingSnap restored;
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.selected == 4);
	CHECK(!restored.atClock);
	CHECK(!restored.setsKey);
	CHECK(!restored.skipEmpty);
	CHECK(!restored.keepOnLive);
	for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s)
		CHECK(restored.slotUsed[s] == (s == 4));
	for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
		CHECK(restored.slotCells[4][n] == h.snap.slotCells[4][n]);
	CHECK(restored.slotCells[4][hoskingParamId(1, Hosking::SEED)] == 4242);
	CHECK(restored.slotCells[4][hoskingParamId(3, Hosking::SHIFT)] == -5);
	CHECK(restored.slotCells[4][HoskingSnapSlot::ROOT] == 9);
	CHECK(restored.slotCells[4][HoskingSnapSlot::SCALE] == 2);

	// Initialize makes all slots empty. (The test calls the part of onReset that does not need the Rack engine.)
	h.snap.resetData();
	CHECK(!h.snap.slotUsed[4]);
	CHECK(h.snap.selected == 0);
	CHECK(h.snap.atClock);

	// Randomize does not push SAVE and does not change PLAY or the track buttons.
	for (int i = 0; i < HoskingSnap::PARAMS_LEN; ++i)
		CHECK(!h.snap.paramQuantities[i]->randomizeEnabled);
}

static void testOverrideBox() {
	HoskingOverrideBox box;
	HoskingOverride in;
	HoskingOverride out;
	CHECK(box.read(out));
	CHECK(out == in);
	CHECK(out.slot == -1);
	in.slot = 5;
	in.atClock = true;
	in.key = true;
	in.root = 11;
	in.scaleIndex = 4;
	in.track[2] = true;
	in.units[3][9] = -7;
	in.units[0][0] = 10000;
	box.write(in);
	CHECK(box.read(out));
	CHECK(out == in);
	CHECK(out.units[3][9] == -7 && out.units[0][0] == 10000 && out.track[2] && !out.track[1]);
	// A write in progress: the reader keeps what it had.
	box.version++;
	HoskingOverride kept;
	kept.slot = 3;
	CHECK(!box.read(kept));
	CHECK(kept.slot == 3);
}

int main() {
	testOverrideBox();
	testSnapSaveAndPlay();
	testSnapHoldsTheVoltages();
	testSnapLiveContinues();
	testSnapLiveContinuesWithVoltage();
	testSnapTrackButtons();
	testSnapRootAndScale();
	testSnapSlotSelect();
	testSnapPlayGate();
	testSnapChangesAtTheClock();
	testSnapChangesImmediately();
	testSnapSecondInTheRow();
	testSnapSaveAndLoad();
	testMidiExpanderInTheRow();
	testExpanderAddsToTheKnob();
	testExpanderTrackSelect();
	testExpanderPolyphonicCable();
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
