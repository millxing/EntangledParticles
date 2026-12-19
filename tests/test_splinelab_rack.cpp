// Tests of the SplineLab Rack module without the Rack window: knobs, inputs, outputs, save and load.
// Run with: make test-rack

#include "../src/SplineLab.cpp"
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

static bool closeTo(float a, float b, float epsilon = 1e-3f) {
	return std::fabs(a - b) <= epsilon;
}

struct Harness {
	SplineLab m;
	Module::ProcessArgs args{};
	int eocEdges = 0;
	int gateEdges = 0;
	bool lastEoc = false;
	bool lastGate = false;
	float minOut = 0.f;
	float maxOut = 0.f;
	double sumOut = 0.0;
	long samples = 0;

	Harness() {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		for (int i = 0; i < SplineLab::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
	}
	float out(int id = SplineLab::SPLINE_OUTPUT) {
		return m.outputs[id].getVoltage();
	}
	void set(int param, float value) {
		m.params[param].setValue(value);
	}
	// Rack sets channels to 0 on an input with no cable. 1 means "a cable is connected".
	void patch(int input, float volts) {
		m.inputs[input].channels = 1;
		m.inputs[input].setVoltage(volts);
	}
	void unpatch(int input) {
		for (int c = 0; c < PORT_MAX_CHANNELS; ++c)
			m.inputs[input].setVoltage(0.f, c);
		m.inputs[input].channels = 0;
	}
	// A polyphonic cable.
	void patchPoly(int input, std::initializer_list<float> volts) {
		m.inputs[input].channels = (uint8_t) volts.size();
		int c = 0;
		for (float v : volts)
			m.inputs[input].setVoltage(v, c++);
	}
	float outChannel(int id, int channel) {
		return m.outputs[id].getVoltage(channel);
	}
	int channels(int id = SplineLab::SPLINE_OUTPUT) {
		return m.outputs[id].getChannels();
	}
	void clearCounts() {
		eocEdges = gateEdges = 0;
		minOut = 1e9f;
		maxOut = -1e9f;
		sumOut = 0.0;
		samples = 0;
	}
	void tick(int count = 1) {
		for (int i = 0; i < count; ++i) {
			m.process(args);
			++args.frame;
			bool eoc = out(SplineLab::EOC_OUTPUT) > 5.f;
			bool gate = out(SplineLab::GATE_OUTPUT) > 5.f;
			if (eoc && !lastEoc)
				eocEdges++;
			if (gate && !lastGate)
				gateEdges++;
			lastEoc = eoc;
			lastGate = gate;
			minOut = std::min(minOut, out());
			maxOut = std::max(maxOut, out());
			sumOut += out();
			samples++;
			for (int o = 0; o < SplineLab::OUTPUTS_LEN; ++o)
				CHECK(std::isfinite(out(o)));
		}
	}
	void pulse(int input) {
		patch(input, 10.f);
		tick(48);
		m.inputs[input].setVoltage(0.f);
	}
};

static void testDefaultLfo() {
	Harness h;
	// 1 Hz. A quarter of a cycle is 12000 samples.
	h.tick(12000);
	CHECK(closeTo(h.out(), 5.f, 0.01f));
	h.tick(12000);
	CHECK(closeTo(h.out(), 0.f, 0.01f));
	h.tick(12000);
	CHECK(closeTo(h.out(), -5.f, 0.01f));
	CHECK(h.eocEdges == 0);
	h.tick(12100);
	CHECK(h.eocEdges == 1);
	CHECK(h.gateEdges == 5);  // four nodes, then the first node of the second cycle
	CHECK(closeTo(h.m.shownFrequency, 1.f, 1e-3f));
}

static void testFrequency() {
	Harness h;
	h.set(SplineLab::FREQ_PARAM, 2.f);  // 4 Hz
	h.clearCounts();
	h.tick(48000 * 2 + 100);
	CHECK(h.eocEdges == 8);
	h.patch(SplineLab::VOCT_INPUT, 1.f);  // 8 Hz
	h.clearCounts();
	h.tick(48000 * 2);
	CHECK(h.eocEdges == 16);
	h.patch(SplineLab::VOCT_INPUT, -3.f);  // 0.5 Hz
	h.tick(10);
	CHECK(closeTo(h.m.shownFrequency, 0.5f, 1e-3f));
	CHECK(closeTo(h.m.shownPitch, -1.f));  // knob 2 and -3 V: the value for the modulation mark

	// Tooltip of the knob.
	engine::ParamQuantity* quantity = h.m.paramQuantities[SplineLab::FREQ_PARAM];
	CHECK(closeTo(quantity->getDisplayValue(), 4.f, 1e-3f));
	CHECK(quantity->getUnit() == " Hz");
}

static void testVcoRange() {
	Harness h;
	h.set(SplineLab::RANGE_PARAM, 1.f);
	h.tick(1000);
	h.clearCounts();
	h.tick(48000);
	// C4 = 261.63 Hz.
	CHECK(h.eocEdges >= 261 && h.eocEdges <= 263);
	CHECK(h.maxOut > 4.5f && h.maxOut < 5.6f);
	CHECK(h.minOut < -4.5f && h.minOut > -5.6f);
	CHECK(std::fabs(h.sumOut / h.samples) < 0.05);
	engine::ParamQuantity* quantity = h.m.paramQuantities[SplineLab::FREQ_PARAM];
	CHECK(closeTo(quantity->getDisplayValue(), 261.63f, 0.01f));
	// One octave up with 1 V.
	h.patch(SplineLab::VOCT_INPUT, 1.f);
	h.clearCounts();
	h.tick(48000);
	CHECK(h.eocEdges >= 522 && h.eocEdges <= 525);
}

static void testLevelAndClip() {
	Harness h;
	h.set(SplineLab::LEVEL_PARAM, 2.f);
	h.set(SplineLab::CURVE_PARAM, splinelab::CURVE_LINEAR);
	// Hard clip: the triangle goes flat at 5 V.
	h.tick(9000);  // 3.75 V x 2 = 7.5 V
	CHECK(closeTo(h.out(), 5.f));
	h.m.clipMode = splinelab::CLIP_FOLD;
	h.tick(1);
	CHECK(closeTo(h.out(), 2.5f, 0.01f));
	h.m.clipMode = splinelab::CLIP_WRAP;
	h.tick(1);
	CHECK(closeTo(h.out(), -2.5f, 0.01f));
	h.m.clipMode = splinelab::CLIP_SOFT;
	h.tick(1);
	CHECK(h.out() > 4.f && h.out() < 5.f);

	// Level CV: the voltage adds to the knob. 5 V is 100 %. The sum stays in 0 % to 200 %.
	h.m.clipMode = splinelab::CLIP_HARD;
	h.set(SplineLab::LEVEL_PARAM, 1.f);
	h.patch(SplineLab::LEVEL_INPUT, 0.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f, 0.01f));
	CHECK(closeTo(h.m.shownLevel, 1.f));
	h.patch(SplineLab::LEVEL_INPUT, -2.5f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f / 2.f, 0.01f));
	CHECK(closeTo(h.m.shownLevel, 0.5f));
	h.patch(SplineLab::LEVEL_INPUT, 1.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f * 1.2f, 0.01f));
	h.patch(SplineLab::LEVEL_INPUT, -5.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 0.f));
	h.patch(SplineLab::LEVEL_INPUT, -12.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 0.f));
	CHECK(closeTo(h.m.shownLevel, 0.f));
	// An envelope as a VCA: knob at 0 %, 5 V gives 100 %.
	h.set(SplineLab::LEVEL_PARAM, 0.f);
	h.patch(SplineLab::LEVEL_INPUT, 5.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f, 0.01f));
	h.patch(SplineLab::LEVEL_INPUT, 12.f);
	h.tick(1);
	CHECK(closeTo(h.m.shownLevel, 2.f));
	CHECK(closeTo(h.out(), 5.f));  // 7.5 V, then the hard clip

	// Menu setting VCA: the voltage multiplies the knob level. 0 V is silent, 10 V is the knob level.
	h.m.setLevelCvMode(SplineLab::LEVEL_CV_VCA);
	CHECK(h.m.inputInfos[SplineLab::LEVEL_INPUT]->name.find("VCA") != std::string::npos);
	h.set(SplineLab::LEVEL_PARAM, 1.f);
	h.patch(SplineLab::LEVEL_INPUT, 0.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 0.f));
	CHECK(closeTo(h.m.shownLevel, 0.f));
	h.patch(SplineLab::LEVEL_INPUT, 5.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f / 2.f, 0.01f));
	CHECK(closeTo(h.m.shownLevel, 0.5f));
	h.patch(SplineLab::LEVEL_INPUT, 12.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f, 0.01f));
	h.patch(SplineLab::LEVEL_INPUT, -3.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 0.f));
	h.set(SplineLab::LEVEL_PARAM, 2.f);
	h.patch(SplineLab::LEVEL_INPUT, 5.f);
	h.tick(1);
	CHECK(closeTo(h.m.shownLevel, 1.f));
	// Each voice has its own level.
	h.patchPoly(SplineLab::LEVEL_INPUT, {10.f, 2.5f});
	h.pulse(SplineLab::SYNC_INPUT);  // puts the two voices in step
	h.tick(9000 - 48);
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 0), 5.f));
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 1), 3.75f / 2.f, 0.01f));
	// With no cable, the knob sets the level in the two modes.
	h.unpatch(SplineLab::LEVEL_INPUT);
	h.unpatch(SplineLab::SYNC_INPUT);
	h.set(SplineLab::LEVEL_PARAM, 1.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 3.75f, 0.01f));
	// Rack's Initialize goes back to the default mode.
	h.m.onReset();
	CHECK(h.m.levelCvMode == SplineLab::LEVEL_CV_ADD);
	CHECK(h.m.inputInfos[SplineLab::LEVEL_INPUT]->name.find("adds") != std::string::npos);
}

static void testCurveSwitchAndShapeCv() {
	Harness h;
	h.tick(6000);  // one eighth of the cycle
	float spline = h.out();
	CHECK(spline > 2.5f);
	h.set(SplineLab::CURVE_PARAM, splinelab::CURVE_LINEAR);
	h.tick(1);
	CHECK(closeTo(h.out(), 2.5f, 0.01f));
	h.set(SplineLab::CURVE_PARAM, splinelab::CURVE_STEP);
	h.tick(1);
	CHECK(closeTo(h.out(), 0.f));

	// Tension, with the knob and with a voltage (5 V = the full knob range).
	h.set(SplineLab::CURVE_PARAM, splinelab::CURVE_SPLINE);
	h.set(SplineLab::TENSION_PARAM, 1.f);
	h.tick(1);
	float tight = h.out();
	CHECK(tight < spline);
	h.set(SplineLab::TENSION_PARAM, 0.f);
	h.patch(SplineLab::TENSION_INPUT, 5.f);
	h.tick(1);
	CHECK(closeTo(h.out(), tight, 0.01f));
	CHECK(closeTo(h.m.shownTension, 1.f));
	h.unpatch(SplineLab::TENSION_INPUT);
	// Continuity -1 gives straight lines.
	h.patch(SplineLab::CONTINUITY_INPUT, -5.f);
	h.tick(1);
	CHECK(closeTo(h.out(), 2.5f, 0.02f));
	h.unpatch(SplineLab::CONTINUITY_INPUT);
	h.set(SplineLab::BIAS_PARAM, 1.f);
	h.tick(1);
	CHECK(!closeTo(h.out(), spline, 0.05f));
}

static void testPlayOnce() {
	Harness h;
	h.set(SplineLab::LOOP_PARAM, 0.f);
	h.set(SplineLab::FREQ_PARAM, 3.f);  // 8 Hz: one cycle is 6000 samples
	h.tick(20000);
	CHECK(h.eocEdges == 0 && h.gateEdges == 0);
	CHECK(closeTo(h.out(), 0.f));
	CHECK(h.m.shownPhase < 0.f);

	h.clearCounts();
	h.pulse(SplineLab::SYNC_INPUT);
	h.tick(1500 - 48);
	CHECK(closeTo(h.out(), 5.f, 0.05f));
	h.tick(6000);
	CHECK(h.eocEdges == 1);
	CHECK(h.gateEdges == 4);
	CHECK(closeTo(h.out(), 0.f));
	CHECK(h.m.shownPhase < 0.f);
	h.tick(20000);
	CHECK(h.eocEdges == 1);

	// SYNC in loop mode starts the cycle again.
	h.set(SplineLab::LOOP_PARAM, 1.f);
	h.tick(1000);
	h.pulse(SplineLab::SYNC_INPUT);
	CHECK(h.m.shownPhase < 0.01f);
}

static void testClock() {
	Harness h;
	h.patch(SplineLab::CLOCK_INPUT, 0.f);
	h.tick(100);
	CHECK(h.m.shownClocked);
	// Clock pulses each 0.25 s. Ratio x1: one cycle for each pulse.
	h.clearCounts();
	for (int i = 0; i < 9; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
	}
	// The period is known after pulse 2. Then each pulse starts a cycle.
	CHECK(h.eocEdges >= 6 && h.eocEdges <= 8);
	CHECK(closeTo(h.m.shownFrequency, 4.f, 1e-3f));
	// Half way between two pulses the playhead is half way through the cycle.
	h.pulse(SplineLab::CLOCK_INPUT);
	h.tick(6000 - 48);
	CHECK(closeTo(h.m.shownPhase, 0.5f, 0.01f));
	h.tick(6000);

	// Ratio /4: one cycle is four pulses.
	h.set(SplineLab::FREQ_PARAM, -3.f);
	engine::ParamQuantity* quantity = h.m.paramQuantities[SplineLab::FREQ_PARAM];
	CHECK(quantity->getDisplayValueString() == "/4");
	h.pulse(SplineLab::SYNC_INPUT);
	h.clearCounts();
	for (int i = 0; i < 16; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
		if (i == 0)
			CHECK(closeTo(h.m.shownPhase, 0.25f, 0.01f));
		if (i == 5)
			CHECK(closeTo(h.m.shownPhase, 0.5f, 0.01f));
	}
	CHECK(h.eocEdges == 4 || h.eocEdges == 3);
	CHECK(closeTo(h.m.shownFrequency, 1.f, 1e-3f));

	// Ratio x3.
	h.set(SplineLab::FREQ_PARAM, 2.f);
	CHECK(quantity->getDisplayValueString() == "x3");
	h.clearCounts();
	for (int i = 0; i < 8; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
	}
	CHECK(h.eocEdges >= 23 && h.eocEdges <= 24);

	// The clock stops: the playhead stops.
	h.tick(48000);
	float held = h.m.shownPhase;
	h.tick(48000);
	CHECK(h.m.shownPhase == held);
	CHECK(h.m.shownFrequency == 0.f);

	// The pitch input has no effect with a clock.
	h.patch(SplineLab::VOCT_INPUT, 3.f);
	h.pulse(SplineLab::CLOCK_INPUT);
	h.tick(12000 - 48);
	h.pulse(SplineLab::CLOCK_INPUT);
	h.tick(100);
	CHECK(closeTo(h.m.shownFrequency, 12.f, 1e-2f));
}

static void testClockAndVcoRange() {
	// In VCO range the clock has no effect: FREQ and V/OCT set the pitch.
	Harness h;
	h.patch(SplineLab::CLOCK_INPUT, 0.f);
	h.set(SplineLab::RANGE_PARAM, 1.f);
	h.tick(100);
	CHECK(!h.m.shownClocked);
	h.clearCounts();
	for (int i = 0; i < 4; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
	}
	// C4 = 261.63 Hz for 1 second.
	CHECK(h.eocEdges >= 261 && h.eocEdges <= 263);
	CHECK(closeTo(h.m.shownFrequency, 261.63f, 0.01f));
	engine::ParamQuantity* quantity = h.m.paramQuantities[SplineLab::FREQ_PARAM];
	CHECK(quantity->getUnit() == " Hz");
	// One octave up with 1 V.
	h.patch(SplineLab::VOCT_INPUT, 1.f);
	h.clearCounts();
	for (int i = 0; i < 4; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
	}
	CHECK(h.eocEdges >= 522 && h.eocEdges <= 525);
	h.unpatch(SplineLab::VOCT_INPUT);

	// Back to LFO range: the module counted the pulses, so the clock has control immediately.
	h.set(SplineLab::RANGE_PARAM, 0.f);
	h.tick(10);
	CHECK(h.m.shownClocked);
	CHECK(closeTo(h.m.shownFrequency, 4.f, 1e-3f));
	CHECK(quantity->getUnit() == " of the clock");
	h.pulse(SplineLab::CLOCK_INPUT);
	h.tick(12000 - 48);
	h.pulse(SplineLab::CLOCK_INPUT);
	h.tick(6000 - 48);
	CHECK(closeTo(h.m.shownPhase, 0.5f, 0.01f));
}

static void testClockTempoChange() {
	// After a change of tempo, the cycle is in step with the clock again.
	Harness h;
	h.patch(SplineLab::CLOCK_INPUT, 0.f);
	h.set(SplineLab::FREQ_PARAM, -1.f);  // /2
	h.tick(100);
	for (int i = 0; i < 6; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(12000 - 48);
	}
	for (int i = 0; i < 6; ++i) {
		h.pulse(SplineLab::CLOCK_INPUT);
		h.tick(9000 - 48);
	}
	// 12 pulses: an even number, so the playhead is at the start of a cycle.
	h.pulse(SplineLab::CLOCK_INPUT);
	CHECK(h.m.shownPhase < 0.01f);
	h.tick(9000 - 48);
	CHECK(closeTo(h.m.shownPhase, 0.5f, 0.01f));
}

// Counts the rising edges of each channel of an output.
struct EdgeCounter {
	int edges[PORT_MAX_CHANNELS] = {};
	bool last[PORT_MAX_CHANNELS] = {};
	float minOut[PORT_MAX_CHANNELS];
	float maxOut[PORT_MAX_CHANNELS];
	EdgeCounter() {
		for (int c = 0; c < PORT_MAX_CHANNELS; ++c) {
			minOut[c] = 1e9f;
			maxOut[c] = -1e9f;
		}
	}
	void run(Harness& h, int output, int count, float threshold = 5.f) {
		for (int i = 0; i < count; ++i) {
			h.tick();
			for (int c = 0; c < PORT_MAX_CHANNELS; ++c) {
				float v = h.outChannel(output, c);
				CHECK(std::isfinite(v));
				bool high = v > threshold;
				if (high && !last[c])
					edges[c]++;
				last[c] = high;
				minOut[c] = std::min(minOut[c], v);
				maxOut[c] = std::max(maxOut[c], v);
			}
		}
	}
};

static void testPolyPitch() {
	Harness h;
	// One voice with no cable and with a mono cable.
	h.tick(10);
	for (int o = 0; o < SplineLab::OUTPUTS_LEN; ++o)
		CHECK(h.channels(o) == 1);
	h.patch(SplineLab::VOCT_INPUT, 0.f);
	h.tick(10);
	CHECK(h.channels() == 1 && h.m.shownVoices == 1);

	// VCO range, three voices: C4, C5, C3.
	h.set(SplineLab::RANGE_PARAM, 1.f);
	h.patchPoly(SplineLab::VOCT_INPUT, {0.f, 1.f, -1.f});
	h.tick(1000);
	for (int o = 0; o < SplineLab::OUTPUTS_LEN; ++o)
		CHECK(h.channels(o) == 3);
	CHECK(h.m.shownVoices == 3);
	EdgeCounter eoc;
	eoc.run(h, SplineLab::EOC_OUTPUT, 48000);
	CHECK(eoc.edges[0] >= 261 && eoc.edges[0] <= 263);
	CHECK(eoc.edges[1] >= 522 && eoc.edges[1] <= 525);
	CHECK(eoc.edges[2] >= 130 && eoc.edges[2] <= 132);
	CHECK(eoc.edges[3] == 0);
	EdgeCounter wave;
	wave.run(h, SplineLab::SPLINE_OUTPUT, 48000, 0.f);
	CHECK(wave.edges[0] >= 261 && wave.edges[0] <= 263);
	CHECK(wave.edges[1] >= 522 && wave.edges[1] <= 525);
	CHECK(wave.edges[2] >= 130 && wave.edges[2] <= 132);
	for (int c = 0; c < 3; ++c) {
		CHECK(wave.maxOut[c] > 4.5f && wave.maxOut[c] < 5.6f);
		CHECK(wave.minOut[c] < -4.5f && wave.minOut[c] > -5.6f);
	}
	CHECK(wave.maxOut[3] == 0.f && wave.minOut[3] == 0.f);
	// The display shows voice 1.
	CHECK(closeTo(h.m.shownFrequency, 261.63f, 0.01f));

	// LFO range: GATE and STEP are polyphonic also. 1 Hz and 2 Hz, 4 nodes with triggers.
	h.set(SplineLab::RANGE_PARAM, 0.f);
	h.patchPoly(SplineLab::VOCT_INPUT, {0.f, 1.f});
	h.tick(10);
	CHECK(h.channels(SplineLab::GATE_OUTPUT) == 2 && h.channels(SplineLab::STEP_OUTPUT) == 2);
	h.patchPoly(SplineLab::SYNC_INPUT, {10.f});
	h.tick(10);
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f});
	EdgeCounter gates;
	gates.run(h, SplineLab::GATE_OUTPUT, 47990 * 2 - 10);
	CHECK(gates.edges[0] == 8);
	CHECK(gates.edges[1] == 16);
	// Voice 1 is near the end of its cycle (node 4, -5 V = -1 V at STEP). Voice 2 also.
	CHECK(closeTo(h.outChannel(SplineLab::STEP_OUTPUT, 0), -1.f, 1e-3f));
	CHECK(closeTo(h.outChannel(SplineLab::STEP_OUTPUT, 1), -1.f, 1e-3f));

	// Back to one voice: the outputs go back to one channel and the other channels are 0 V.
	h.unpatch(SplineLab::SYNC_INPUT);
	h.patch(SplineLab::VOCT_INPUT, 0.f);
	h.tick(10);
	for (int o = 0; o < SplineLab::OUTPUTS_LEN; ++o) {
		CHECK(h.channels(o) == 1);
		CHECK(h.outChannel(o, 1) == 0.f);
	}

	// 16 voices is the limit.
	h.m.inputs[SplineLab::VOCT_INPUT].channels = 16;
	h.tick(100);
	CHECK(h.channels() == 16);
}

static void testPolySyncAndCv() {
	// PLAY once with a polyphonic SYNC: each voice starts with its own pulse.
	Harness h;
	h.set(SplineLab::LOOP_PARAM, 0.f);
	h.set(SplineLab::FREQ_PARAM, 2.f);  // 4 Hz: one cycle is 12000 samples
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f, 0.f, 0.f});
	h.tick(100);
	CHECK(h.channels() == 3);
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f, 10.f, 0.f});
	EdgeCounter eoc;
	eoc.run(h, SplineLab::EOC_OUTPUT, 3000);
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f, 0.f, 0.f});
	// A quarter of the cycle: voice 2 is at the top of the default curve. The others wait.
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 1), 5.f, 0.02f));
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 0), 0.f, 0.02f));
	CHECK(h.m.shownPhase < 0.f);
	// Voice 3 starts 3000 samples later.
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f, 0.f, 10.f});
	eoc.run(h, SplineLab::EOC_OUTPUT, 3000);
	h.patchPoly(SplineLab::SYNC_INPUT, {0.f, 0.f, 0.f});
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 1), 0.f, 0.02f));
	CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, 2), 5.f, 0.02f));
	eoc.run(h, SplineLab::EOC_OUTPUT, 12000);
	CHECK(eoc.edges[0] == 0 && eoc.edges[1] == 1 && eoc.edges[2] == 1);

	// A mono SYNC cable starts all voices.
	h.unpatch(SplineLab::SYNC_INPUT);
	h.patchPoly(SplineLab::VOCT_INPUT, {0.f, 0.f, 0.f});
	h.tick(10);
	CHECK(h.channels() == 3);
	h.patch(SplineLab::SYNC_INPUT, 10.f);
	h.tick(3000);
	h.patch(SplineLab::SYNC_INPUT, 0.f);
	for (int c = 0; c < 3; ++c)
		CHECK(closeTo(h.outChannel(SplineLab::SPLINE_OUTPUT, c), 5.f, 0.02f));

	// Polyphonic LEVEL CV: each voice has its own level. A mono CV sets all voices.
	Harness g;
	g.set(SplineLab::LEVEL_PARAM, 0.f);
	g.patchPoly(SplineLab::LEVEL_INPUT, {5.f, 2.5f, 0.f});
	g.tick(12000);  // top of the default curve at 1 Hz
	CHECK(g.channels() == 3);
	CHECK(closeTo(g.outChannel(SplineLab::SPLINE_OUTPUT, 0), 5.f, 0.02f));
	CHECK(closeTo(g.outChannel(SplineLab::SPLINE_OUTPUT, 1), 2.5f, 0.02f));
	CHECK(closeTo(g.outChannel(SplineLab::SPLINE_OUTPUT, 2), 0.f, 0.02f));
	// The display uses the level of voice 1, with the CV.
	CHECK(closeTo(g.m.shownLevel, 1.f));
	g.patchPoly(SplineLab::VOCT_INPUT, {0.f, 0.f});
	g.patch(SplineLab::LEVEL_INPUT, 2.5f);
	g.tick(48000);
	CHECK(g.channels() == 2);
	CHECK(closeTo(g.outChannel(SplineLab::SPLINE_OUTPUT, 0), 2.5f, 0.02f));
	CHECK(closeTo(g.m.shownLevel, 0.5f));
	g.set(SplineLab::LEVEL_PARAM, 0.5f);
	g.tick(10);
	CHECK(closeTo(g.m.shownLevel, 1.f));

	// Polyphonic TENS CV: each voice has its own shape. Half way from node 1 (0 V) to
	// node 2 (5 V), the default curve is at 3.125 V. With tension +1 it is at 2.5 V.
	Harness t;
	t.patchPoly(SplineLab::TENSION_INPUT, {0.f, 5.f});
	t.tick(6000);
	CHECK(closeTo(t.outChannel(SplineLab::SPLINE_OUTPUT, 0), 3.125f, 0.01f));
	CHECK(closeTo(t.outChannel(SplineLab::SPLINE_OUTPUT, 1), 2.5f, 0.01f));
	CHECK(closeTo(t.m.shownTension, 0.f));

	// A clock in LFO range with more than one voice: all voices follow the clock.
	Harness k;
	k.patch(SplineLab::CLOCK_INPUT, 0.f);
	k.set(SplineLab::LEVEL_PARAM, 0.f);
	k.patchPoly(SplineLab::LEVEL_INPUT, {5.f, 2.5f});
	k.tick(100);
	EdgeCounter clocked;
	for (int i = 0; i < 9; ++i) {
		k.patch(SplineLab::CLOCK_INPUT, 10.f);
		clocked.run(k, SplineLab::EOC_OUTPUT, 48);
		k.patch(SplineLab::CLOCK_INPUT, 0.f);
		clocked.run(k, SplineLab::EOC_OUTPUT, 12000 - 48);
	}
	CHECK(clocked.edges[0] >= 6 && clocked.edges[0] <= 8);
	CHECK(clocked.edges[1] == clocked.edges[0]);
	k.patch(SplineLab::CLOCK_INPUT, 10.f);
	k.tick(48);
	k.patch(SplineLab::CLOCK_INPUT, 0.f);
	k.tick(3000 - 48);
	CHECK(closeTo(k.outChannel(SplineLab::SPLINE_OUTPUT, 0), 5.f, 0.05f));
	CHECK(closeTo(k.outChannel(SplineLab::SPLINE_OUTPUT, 1), 2.5f, 0.05f));
}

static void testStepAndGateOutputs() {
	Harness h;
	splinelab::Curve curve;
	curve.setShape(splinelab::SHAPE_SEQUENCE);
	h.m.setCurve(curve);
	h.set(SplineLab::CURVE_PARAM, splinelab::CURVE_STEP);
	// 1 Hz, eight steps of 6000 samples. The notes are 0 2 4 7 9 7 4 2 semitones.
	static const float notes[8] = {0, 2, 4, 7, 9, 7, 4, 2};
	for (int i = 0; i < 8; ++i) {
		h.tick(3000);
		CHECK(closeTo(h.out(SplineLab::STEP_OUTPUT), notes[i] / 12.f, 1e-3f));
		CHECK(h.out(SplineLab::GATE_OUTPUT) == 10.f);
		h.tick(3000);
	}
	CHECK(h.gateEdges == 8);
	// Range 2 V: the same nodes give two times the voltage.
	h.m.stepRange = 1;
	h.tick(3000);
	CHECK(closeTo(h.out(SplineLab::STEP_OUTPUT), 0.f));
	h.tick(6000);
	CHECK(closeTo(h.out(SplineLab::STEP_OUTPUT), 4.f / 12.f, 1e-3f));
	// Quantizer: C minor pentatonic has no D (2). The nearest notes are C (0) and D# (3).
	h.m.stepRange = 0;
	h.m.scale = 7;
	h.tick(1);
	float q = h.out(SplineLab::STEP_OUTPUT);
	CHECK(closeTo(q, 0.f) || closeTo(q, 3.f / 12.f));
	// The level knob has no effect on the step output.
	h.set(SplineLab::LEVEL_PARAM, 0.f);
	h.tick(1);
	CHECK(closeTo(h.out(SplineLab::STEP_OUTPUT), q));
	CHECK(closeTo(h.out(), 0.f));
}

static void testSaveAndLoad() {
	Harness h;
	splinelab::Curve curve;
	curve.count = 3;
	curve.set(0, 0.1f, 1.5f, splinelab::GATE_OFF);
	curve.set(1, 0.4f, -2.5f, splinelab::GATE_TRIGGER);
	curve.set(2, 0.9f, 4.f, splinelab::GATE_HOLD);
	h.m.setCurve(curve);
	h.m.clipMode = splinelab::CLIP_FOLD;
	h.m.scale = 3;
	h.m.root = 9;
	h.m.stepRange = 2;
	h.m.snap = true;
	h.m.grid = 24;
	h.m.setLevelCvMode(SplineLab::LEVEL_CV_VCA);
	json_t* saved = h.m.dataToJson();

	Harness restored;
	restored.m.dataFromJson(saved);
	json_decref(saved);
	splinelab::Curve loaded = restored.m.getCurve();
	CHECK(loaded.count == 3);
	CHECK(closeTo(loaded.nodes[0].x, 0.1f) && closeTo(loaded.nodes[0].y, 1.5f) && loaded.nodes[0].gate == splinelab::GATE_OFF);
	CHECK(closeTo(loaded.nodes[1].x, 0.4f) && closeTo(loaded.nodes[1].y, -2.5f) && loaded.nodes[1].gate == splinelab::GATE_TRIGGER);
	CHECK(closeTo(loaded.nodes[2].x, 0.9f) && closeTo(loaded.nodes[2].y, 4.f) && loaded.nodes[2].gate == splinelab::GATE_HOLD);
	CHECK(restored.m.clipMode == splinelab::CLIP_FOLD);
	CHECK(restored.m.scale == 3);
	CHECK(restored.m.root == 9);
	CHECK(restored.m.stepRange == 2);
	CHECK(restored.m.snap);
	CHECK(restored.m.grid == 24);
	CHECK(restored.m.levelCvMode == SplineLab::LEVEL_CV_VCA);
	// The audio thread gets the loaded curve.
	restored.tick(1);
	CHECK(restored.m.curveDsp.count == 3);

	// Bad data does not break the module.
	json_error_t error;
	json_t* bad = json_loads("{\"nodes\":[{\"x\":\"a\"},{\"y\":1e40},{}],\"clip\":99,\"scale\":-4,\"grid\":0}", 0, &error);
	CHECK(bad != NULL);
	Harness broken;
	broken.m.dataFromJson(bad);
	json_decref(bad);
	broken.tick(48000);
	CHECK(broken.m.getCurve().count == 3);
	CHECK(broken.m.clipMode == splinelab::CLIP_MODES - 1);
	CHECK(broken.m.scale == 0);
	CHECK(broken.m.grid == 2);
	CHECK(broken.m.levelCvMode == SplineLab::LEVEL_CV_ADD);  // a patch from before this setting

	// Reset gives the default curve.
	restored.m.onReset();
	CHECK(restored.m.getCurve().count == 4);
	CHECK(restored.m.clipMode == splinelab::CLIP_HARD);
	CHECK(!restored.m.snap);
}

static void testBadVoltages() {
	Harness h;
	h.set(SplineLab::RANGE_PARAM, 1.f);
	const float bad[5] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f};
	for (int i = 0; i < 5; ++i) {
		for (int input = 0; input < SplineLab::INPUTS_LEN; ++input)
			h.patch(input, bad[i]);
		h.tick(2000);
		for (int input = 0; input < SplineLab::INPUTS_LEN; ++input)
			h.unpatch(input);
		h.tick(2000);
		CHECK(h.out() >= -10.f && h.out() <= 10.f);
	}
	// Extreme shape settings at audio rate stay in the output range.
	h.patch(SplineLab::TENSION_INPUT, -10.f);
	h.patch(SplineLab::CONTINUITY_INPUT, 10.f);
	h.patch(SplineLab::BIAS_INPUT, -10.f);
	h.set(SplineLab::LEVEL_PARAM, 2.f);
	h.clearCounts();
	h.tick(20000);
	CHECK(h.maxOut <= 6.5f && h.minOut >= -6.5f);
}

int main() {
	testDefaultLfo();
	testFrequency();
	testVcoRange();
	testLevelAndClip();
	testCurveSwitchAndShapeCv();
	testPlayOnce();
	testClock();
	testClockAndVcoRange();
	testClockTempoChange();
	testPolyPitch();
	testPolySyncAndCv();
	testStepAndGateOutputs();
	testSaveAndLoad();
	testBadVoltages();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("SplineLab Rack module tests passed\n");
	return 0;
}
