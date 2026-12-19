// Tests of the Impulse Rack module without the Rack window: knobs, inputs, outputs, polyphony, save and load.
// Run with: make test-rack

#include "../src/Impulse.cpp"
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

static const int VOICES = impulse::MAX_VOICES;

struct Harness {
	Impulse m;
	Module::ProcessArgs args{};
	float maxEnv[VOICES];
	float maxOut[VOICES];
	int eocEdges[VOICES];
	bool lastEoc[VOICES];
	float maxStep = 0.f;  // largest change of ENV channel 1 between two samples
	float lastEnv = 0.f;

	Harness() {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		// Short times, so the tests are quick: 10 ms attack and 100 ms decay.
		set(Impulse::ATTACK_PARAM, 0.25f);
		set(Impulse::DECAY_PARAM, 0.18565f);
		for (int i = 0; i < VOICES; ++i)
			lastEoc[i] = false;
		// Rack sets channels to 0 on an output with no cable. 1 means "a cable is connected".
		for (int i = 0; i < Impulse::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
		clearCounts();
	}
	float out(int id, int channel = 0) {
		return m.outputs[id].getVoltage(channel);
	}
	int channels(int id) {
		return m.outputs[id].getChannels();
	}
	void set(int param, float value) {
		m.params[param].setValue(value);
	}
	// Rack sets channels to 0 on an input with no cable.
	void patch(int input, float volts, int channelCount = 1) {
		m.inputs[input].channels = channelCount;
		for (int c = 0; c < channelCount; ++c)
			m.inputs[input].setVoltage(volts, c);
	}
	void unpatch(int input) {
		for (int c = 0; c < VOICES; ++c)
			m.inputs[input].setVoltage(0.f, c);
		m.inputs[input].channels = 0;
	}
	void clearCounts() {
		for (int i = 0; i < VOICES; ++i) {
			maxEnv[i] = 0.f;
			maxOut[i] = 0.f;
			eocEdges[i] = 0;
		}
		maxStep = 0.f;
	}
	void tick(int count = 1) {
		for (int i = 0; i < count; ++i) {
			m.process(args);
			++args.frame;
			for (int id = 0; id < Impulse::OUTPUTS_LEN; ++id) {
				CHECK(channels(id) >= 1 && channels(id) <= VOICES);
				for (int c = 0; c < channels(id); ++c)
					CHECK(std::isfinite(out(id, c)));
			}
			for (int c = 0; c < channels(Impulse::ENV_OUTPUT); ++c) {
				maxEnv[c] = std::max(maxEnv[c], out(Impulse::ENV_OUTPUT, c));
				maxOut[c] = std::max(maxOut[c], std::fabs(out(Impulse::OUT_OUTPUT, c)));
				bool eoc = out(Impulse::EOC_OUTPUT, c) > 5.f;
				if (eoc && !lastEoc[c])
					eocEdges[c]++;
				lastEoc[c] = eoc;
			}
			maxStep = std::max(maxStep, std::fabs(out(Impulse::ENV_OUTPUT) - lastEnv));
			lastEnv = out(Impulse::ENV_OUTPUT);
		}
	}
	// A 1 ms trigger pulse on one channel of TRIG. The other channels stay as they are.
	void pulse(int channel = 0) {
		m.inputs[Impulse::TRIG_INPUT].setVoltage(10.f, channel);
		tick(48);
		m.inputs[Impulse::TRIG_INPUT].setVoltage(0.f, channel);
	}
	// Number of samples from a trigger to the end-of-cycle pulse of channel 1.
	int cycleSamples() {
		clearCounts();
		m.inputs[Impulse::TRIG_INPUT].setVoltage(10.f, 0);
		int samples = 0;
		while (eocEdges[0] == 0 && samples < 48000 * 30) {
			tick(1);
			++samples;
			if (samples == 48)
				m.inputs[Impulse::TRIG_INPUT].setVoltage(0.f, 0);
		}
		m.inputs[Impulse::TRIG_INPUT].setVoltage(0.f, 0);
		tick(100);
		return samples;
	}
};

static void testNoCables() {
	Harness h;
	h.tick(48000);
	CHECK(h.channels(Impulse::ENV_OUTPUT) == 1);
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 1);
	CHECK(h.channels(Impulse::EOC_OUTPUT) == 1);
	CHECK(h.maxEnv[0] == 0.f && h.maxOut[0] == 0.f && h.eocEdges[0] == 0);
}

static void testEnvelopeAndVca() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.patch(Impulse::IN_INPUT, 5.f);
	h.tick(10);
	h.clearCounts();
	h.pulse();
	// The VCA output is the input multiplied by the envelope, at each sample.
	for (int i = 0; i < 9600; ++i) {
		h.tick(1);
		CHECK(closeTo(h.out(Impulse::OUT_OUTPUT), 5.f * h.out(Impulse::ENV_OUTPUT) / 10.f, 1e-4f));
	}
	CHECK(closeTo(h.maxEnv[0], 10.f, 1e-4f));
	CHECK(closeTo(h.maxOut[0], 5.f, 1e-4f));
	CHECK(h.eocEdges[0] == 1);
	CHECK(h.out(Impulse::ENV_OUTPUT) == 0.f);
	CHECK(h.out(Impulse::OUT_OUTPUT) == 0.f);
	CHECK(h.maxStep < 0.1f);

	// A negative input gives a negative output.
	h.patch(Impulse::IN_INPUT, -3.f);
	h.clearCounts();
	h.pulse();
	h.tick(600);
	CHECK(h.out(Impulse::OUT_OUTPUT) < 0.f);
	CHECK(closeTo(h.maxOut[0], 3.f, 1e-4f));

	// No cable at IN: no output.
	h.tick(9600);
	h.unpatch(Impulse::IN_INPUT);
	h.clearCounts();
	h.pulse();
	h.tick(9600);
	CHECK(closeTo(h.maxEnv[0], 10.f, 1e-4f));
	CHECK(h.maxOut[0] == 0.f);
}

static void testCycleTimeAndShape() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.tick(10);
	// 10 ms attack and 100 ms decay with SHAPE at 0: the cycle is 110 ms.
	h.set(Impulse::SHAPE_PARAM, 0.f);
	int linear = h.cycleSamples();
	CHECK(std::abs(linear - 5280) < 30);
	CHECK(closeTo(h.m.shownAttack, 0.01f, 1e-5f));
	CHECK(closeTo(h.m.shownDecay, 0.1f, 1e-4f));
	// With SHAPE at 1, the stages are shorter: 0.329 x 10 ms + 0.439 x 100 ms.
	h.set(Impulse::SHAPE_PARAM, 1.f);
	int exponential = h.cycleSamples();
	CHECK(std::abs(exponential - 2266) < 30);
}

static void testTimeKnobsAndCv() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.set(Impulse::SHAPE_PARAM, 0.f);
	h.tick(10);
	int base = h.cycleSamples();
	// +1 V at the decay CV moves the knob 10% of its range: the time is 285.7^0.1 = 1.760 times longer.
	h.patch(Impulse::DECAY_INPUT, 1.f);
	int longer = h.cycleSamples();
	CHECK(closeTo((longer - 480.f) / (base - 480.f), 1.760f, 0.02f));
	// The values for the marks around the knob: the knob setting plus the voltage, of voice 1.
	CHECK(h.m.decayModulated && !h.m.attackModulated);
	CHECK(closeTo(h.m.usedDecayKnob, 0.28565f, 1e-4f));
	CHECK(closeTo(h.m.usedAttackKnob, 0.25f, 1e-6f));
	// A negative voltage makes the time shorter.
	h.patch(Impulse::DECAY_INPUT, -1.f);
	int shorter = h.cycleSamples();
	CHECK(closeTo((shorter - 480.f) / (base - 480.f), 1.f / 1.760f, 0.02f));
	h.unpatch(Impulse::DECAY_INPUT);
	h.tick(1);
	CHECK(!h.m.decayModulated);
	CHECK(closeTo(h.m.usedDecayKnob, 0.18565f, 1e-6f));
	// The attack CV.
	h.patch(Impulse::ATTACK_INPUT, 2.5f);
	int slowAttack = h.cycleSamples();
	CHECK(closeTo((slowAttack - (base - 480.f)) / 480.f, 10.f, 0.2f));
	// The limits of the knob range are the limits with CV also: 1 ms and 10 s.
	h.patch(Impulse::ATTACK_INPUT, -10.f);
	h.patch(Impulse::DECAY_INPUT, -10.f);
	int shortest = h.cycleSamples();
	CHECK(std::abs(shortest - 1728) <= 5);  // 1 ms attack and 35 ms decay
	CHECK(h.m.usedAttackKnob == 0.f && h.m.usedDecayKnob == 0.f);
	CHECK(closeTo(h.m.shownAttack, 0.001f, 1e-6f));
	h.patch(Impulse::ATTACK_INPUT, 10.f);
	h.tick(1);
	CHECK(closeTo(h.m.shownAttack, 10.f, 1e-3f));
}

static void testShapeCv() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.tick(10);
	// The voltage adds to the knob: 10 V is the full range. Knob at 0 with +10 V is the same as knob at 1.
	h.set(Impulse::SHAPE_PARAM, 0.f);
	int linear = h.cycleSamples();
	CHECK(!h.m.shapeModulated);
	h.patch(Impulse::SHAPE_INPUT, 10.f);
	int exponential = h.cycleSamples();
	CHECK(std::abs(linear - 5280) < 30);
	CHECK(std::abs(exponential - 2266) < 30);
	CHECK(h.m.shapeModulated);
	CHECK(closeTo(h.m.usedShapeKnob, 1.f, 1e-6f));
	// +5 V is half of the range: the same as the knob at 0.5.
	h.patch(Impulse::SHAPE_INPUT, 5.f);
	int cvHalf = h.cycleSamples();
	h.unpatch(Impulse::SHAPE_INPUT);
	h.set(Impulse::SHAPE_PARAM, 0.5f);
	int knobHalf = h.cycleSamples();
	CHECK(cvHalf == knobHalf);
	CHECK(!h.m.shapeModulated);
	CHECK(closeTo(h.m.usedShapeKnob, 0.5f, 1e-6f));
	// A negative voltage decreases the shape. The limits are 0 and 1.
	h.set(Impulse::SHAPE_PARAM, 1.f);
	h.patch(Impulse::SHAPE_INPUT, -10.f);
	CHECK(std::abs(h.cycleSamples() - linear) <= 1);
	h.patch(Impulse::SHAPE_INPUT, -30.f);
	CHECK(std::abs(h.cycleSamples() - linear) <= 1);
	CHECK(h.m.usedShapeKnob == 0.f);
	h.patch(Impulse::SHAPE_INPUT, 30.f);
	CHECK(std::abs(h.cycleSamples() - exponential) <= 1);

	// A polyphonic CV: each voice has its own shape. Voice 1 gets 0 V and voice 2 gets 10 V.
	Harness p;
	p.set(Impulse::SHAPE_PARAM, 0.f);
	p.patch(Impulse::TRIG_INPUT, 0.f, 2);
	p.patch(Impulse::SHAPE_INPUT, 0.f, 2);
	p.m.inputs[Impulse::SHAPE_INPUT].setVoltage(10.f, 1);
	p.tick(10);
	p.clearCounts();
	p.patch(Impulse::TRIG_INPUT, 10.f, 2);
	int ended[2] = {0, 0};
	for (int sample = 1; sample <= 9600; ++sample) {
		p.tick(1);
		for (int c = 0; c < 2; ++c)
			if (ended[c] == 0 && p.eocEdges[c] == 1)
				ended[c] = sample;
	}
	CHECK(std::abs(ended[0] - 5280) < 30);
	CHECK(std::abs(ended[1] - 2266) < 30);
	CHECK(closeTo(p.maxEnv[0], 10.f, 1e-4f) && closeTo(p.maxEnv[1], 10.f, 1e-4f));

	// A CV that moves during the cycle: the envelope stays in its range and the cycle ends.
	Harness w;
	w.patch(Impulse::TRIG_INPUT, 0.f);
	w.patch(Impulse::SHAPE_INPUT, 0.f);
	w.tick(10);
	w.clearCounts();
	w.patch(Impulse::TRIG_INPUT, 10.f);
	for (int sample = 0; sample < 9600; ++sample) {
		w.patch(Impulse::SHAPE_INPUT, 5.f + 5.f * std::sin(sample * 0.01f));
		w.tick(1);
		CHECK(w.out(Impulse::ENV_OUTPUT) >= 0.f && w.out(Impulse::ENV_OUTPUT) <= 10.f);
	}
	CHECK(w.eocEdges[0] == 1);
	CHECK(closeTo(w.maxEnv[0], 10.f, 1e-4f));
}

static void testVelocity() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.patch(Impulse::IN_INPUT, 8.f);
	h.tick(10);
	const float volts[5] = {10.f, 5.f, 2.f, 15.f, -3.f};
	const float peak[5] = {10.f, 5.f, 2.f, 10.f, 0.f};
	for (int i = 0; i < 5; ++i) {
		h.patch(Impulse::VEL_INPUT, volts[i]);
		h.clearCounts();
		h.pulse();
		h.tick(9600);
		CHECK(closeTo(h.maxEnv[0], peak[i], 1e-4f));
		CHECK(closeTo(h.maxOut[0], 8.f * peak[i] / 10.f, 1e-4f));
		CHECK(h.eocEdges[0] == 1);
	}
	// The velocity is read at the trigger. A change during the cycle has no effect on that cycle.
	h.patch(Impulse::VEL_INPUT, 4.f);
	h.clearCounts();
	h.pulse();
	h.patch(Impulse::VEL_INPUT, 10.f);
	h.tick(9600);
	CHECK(closeTo(h.maxEnv[0], 4.f, 1e-4f));
}

static void testPolyphony() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.patch(Impulse::IN_INPUT, 2.f);  // a mono signal goes to all voices
	h.tick(10);
	for (int id = 0; id < Impulse::OUTPUTS_LEN; ++id)
		CHECK(h.channels(id) == 4);
	// A trigger on channel 3 starts voice 3 only.
	h.clearCounts();
	h.pulse(2);
	h.tick(9600);
	for (int c = 0; c < 4; ++c) {
		CHECK(closeTo(h.maxEnv[c], c == 2 ? 10.f : 0.f, 1e-4f));
		CHECK(closeTo(h.maxOut[c], c == 2 ? 2.f : 0.f, 1e-4f));
		CHECK(h.eocEdges[c] == (c == 2 ? 1 : 0));
	}
	// A polyphonic audio signal: each voice gets its channel.
	h.m.inputs[Impulse::IN_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::IN_INPUT].setVoltage(1.f + c, c);
	// A velocity for each voice.
	h.m.inputs[Impulse::VEL_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::VEL_INPUT].setVoltage(10.f - 2.f * c, c);
	h.clearCounts();
	h.patch(Impulse::TRIG_INPUT, 10.f, 4);
	h.tick(48);
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.tick(9600);
	for (int c = 0; c < 4; ++c) {
		float velocity = 1.f - 0.2f * c;
		CHECK(closeTo(h.maxEnv[c], 10.f * velocity, 1e-4f));
		CHECK(closeTo(h.maxOut[c], (1.f + c) * velocity, 1e-4f));
		CHECK(h.eocEdges[c] == 1);
	}
	// A time CV for each voice: voice 2 gets a decay that is longer.
	h.m.inputs[Impulse::DECAY_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::DECAY_INPUT].setVoltage(c == 1 ? 3.f : 0.f, c);
	h.clearCounts();
	h.patch(Impulse::TRIG_INPUT, 10.f, 4);
	h.tick(48);
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.tick(9600);
	CHECK(h.eocEdges[0] == 1 && h.eocEdges[2] == 1 && h.eocEdges[3] == 1);
	CHECK(h.eocEdges[1] == 0);
	CHECK(h.out(Impulse::ENV_OUTPUT, 1) > 0.f);
	CHECK(h.out(Impulse::ENV_OUTPUT, 0) == 0.f);

	// Fewer channels at TRIG: the voices that go away stop.
	h.patch(Impulse::TRIG_INPUT, 0.f, 1);
	h.tick(1);
	CHECK(h.channels(Impulse::ENV_OUTPUT) == 1);
	CHECK(h.m.voices[1].stage == impulse::IDLE && h.m.voices[1].level == 0.f);

	// All 16 channels.
	h.unpatch(Impulse::DECAY_INPUT);
	h.patch(Impulse::TRIG_INPUT, 0.f, 16);
	h.tick(10);
	h.clearCounts();
	h.patch(Impulse::TRIG_INPUT, 10.f, 16);
	h.tick(48);
	h.patch(Impulse::TRIG_INPUT, 0.f, 16);
	h.tick(48000);
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 16);
	for (int c = 0; c < 16; ++c)
		CHECK(h.eocEdges[c] == 1);
}

static void testOneVoiceMixesAudio() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.patch(Impulse::IN_INPUT, 1.5f, 3);  // three channels of 1.5 V
	h.tick(10);
	h.clearCounts();
	h.pulse();
	h.tick(9600);
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 1);
	CHECK(closeTo(h.maxOut[0], 4.5f, 1e-4f));
}

static void testSumOut() {
	Harness h;
	h.m.sumOut = true;
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.m.inputs[Impulse::IN_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::IN_INPUT].setVoltage(1.f + c, c);  // 1, 2, 3, 4 V
	// A different decay time for each voice, so the envelopes are different.
	h.m.inputs[Impulse::DECAY_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::DECAY_INPUT].setVoltage(0.5f * c, c);
	h.tick(10);
	// OUT has one channel. ENV and EOC stay polyphonic.
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 1);
	CHECK(h.channels(Impulse::ENV_OUTPUT) == 4);
	CHECK(h.channels(Impulse::EOC_OUTPUT) == 4);
	h.clearCounts();
	h.patch(Impulse::TRIG_INPUT, 10.f, 4);
	float maxSum = 0.f;
	for (int i = 0; i < 20000; ++i) {
		if (i == 48)
			h.patch(Impulse::TRIG_INPUT, 0.f, 4);
		h.tick(1);
		// OUT is the sum of the four voices, with no change of level.
		float expected = 0.f;
		for (int c = 0; c < 4; ++c)
			expected += (1.f + c) * h.out(Impulse::ENV_OUTPUT, c) / 10.f;
		CHECK(closeTo(h.out(Impulse::OUT_OUTPUT), expected, 1e-4f));
		maxSum = std::max(maxSum, h.out(Impulse::OUT_OUTPUT));
	}
	CHECK(closeTo(maxSum, 10.f, 0.05f));  // 1 + 2 + 3 + 4 V at the peak
	for (int c = 0; c < 4; ++c)
		CHECK(h.eocEdges[c] == 1);
	// A trigger on one channel: OUT gives that voice only.
	h.clearCounts();
	h.pulse(2);
	h.tick(20000);
	CHECK(closeTo(h.maxOut[0], 3.f, 1e-4f));
	// Sum off: four channels again.
	h.m.sumOut = false;
	h.tick(1);
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 4);
	// Sum with one voice: no change.
	h.m.sumOut = true;
	h.patch(Impulse::TRIG_INPUT, 0.f, 1);
	h.patch(Impulse::IN_INPUT, 5.f, 1);
	h.unpatch(Impulse::DECAY_INPUT);
	h.tick(10);
	h.clearCounts();
	h.pulse();
	h.tick(9600);
	CHECK(h.channels(Impulse::OUT_OUTPUT) == 1);
	CHECK(closeTo(h.maxOut[0], 5.f, 1e-4f));
}

static void testMonophonic() {
	Harness h;
	h.m.monophonic = true;
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.patch(Impulse::IN_INPUT, 1.f, 4);
	h.m.inputs[Impulse::VEL_INPUT].channels = 4;
	for (int c = 0; c < 4; ++c)
		h.m.inputs[Impulse::VEL_INPUT].setVoltage(2.f + 2.f * c, c);  // 2, 4, 6, 8 V
	h.tick(10);
	for (int id = 0; id < Impulse::OUTPUTS_LEN; ++id)
		CHECK(h.channels(id) == 1);
	// A trigger on any channel starts the one voice. The velocity comes from that channel.
	for (int c = 0; c < 4; ++c) {
		h.clearCounts();
		h.pulse(c);
		h.tick(9600);
		CHECK(h.channels(Impulse::ENV_OUTPUT) == 1);
		CHECK(closeTo(h.maxEnv[0], 2.f + 2.f * c, 1e-4f));
		CHECK(closeTo(h.maxOut[0], 4.f * (2.f + 2.f * c) / 10.f, 1e-4f));  // the four audio channels are mixed
		CHECK(h.eocEdges[0] == 1);
	}
	// Polyphonic again: four voices.
	h.m.monophonic = false;
	h.tick(1);
	CHECK(h.channels(Impulse::ENV_OUTPUT) == 4);
}

static void testLoop() {
	Harness h;
	h.set(Impulse::SHAPE_PARAM, 0.f);
	h.m.loop = true;
	// No trigger cable: one voice runs. The cycle is 110 ms.
	h.tick(48000);
	CHECK(h.eocEdges[0] == 9);
	CHECK(closeTo(h.maxEnv[0], 10.f, 1e-4f));
	// With four channels at TRIG, four voices run.
	h.patch(Impulse::TRIG_INPUT, 0.f, 4);
	h.clearCounts();
	h.tick(48000);
	for (int c = 0; c < 4; ++c)
		CHECK(h.eocEdges[c] >= 8 && h.eocEdges[c] <= 10);
	// A trigger starts the cycle again.
	h.patch(Impulse::TRIG_INPUT, 0.f, 1);
	h.tick(2000);
	h.clearCounts();
	h.pulse();
	CHECK(h.m.voices[0].stage == impulse::ATTACK || h.m.voices[0].phase < 0.02f);
	// Loop off: the envelope stops at the end of the cycle.
	h.m.loop = false;
	h.tick(48000);
	h.clearCounts();
	h.tick(48000);
	CHECK(h.eocEdges[0] == 0 && h.maxEnv[0] == 0.f);
}

static void testRetriggerHasNoClick() {
	Harness h;
	h.patch(Impulse::TRIG_INPUT, 0.f);
	h.tick(10);
	h.pulse();
	h.tick(1500);  // in the decay stage
	float before = h.out(Impulse::ENV_OUTPUT);
	CHECK(before > 1.f && before < 9.f);
	h.clearCounts();
	h.pulse();
	h.tick(9600);
	CHECK(h.maxStep < 0.1f);
	CHECK(closeTo(h.maxEnv[0], 10.f, 1e-4f));
}

static void testEnvelopeOutputRange() {
	const float peaks[] = {2.5f, 5.f, 10.f};
	for (int range = 0; range < 3; ++range) {
		Harness h;
		h.m.envRange = range;
		h.patch(Impulse::TRIG_INPUT, 0.f, 2);
		h.patch(Impulse::VEL_INPUT, 10.f, 2);
		h.m.inputs[Impulse::VEL_INPUT].setVoltage(5.f, 1);
		h.patch(Impulse::IN_INPUT, 4.f);
		h.tick();
		h.patch(Impulse::TRIG_INPUT, 10.f, 2);
		h.tick(9600);

		CHECK(h.channels(Impulse::ENV_OUTPUT) == 2);
		CHECK(closeTo(h.maxEnv[0], peaks[range], 1e-4f));
		CHECK(closeTo(h.maxEnv[1], peaks[range] / 2.f, 1e-4f));
		CHECK(closeTo(h.maxOut[0], 4.f, 1e-4f));
		CHECK(closeTo(h.maxOut[1], 2.f, 1e-4f));
		CHECK(h.eocEdges[0] == 1 && h.eocEdges[1] == 1);
		CHECK(h.out(Impulse::ENV_OUTPUT, 0) == 0.f && h.out(Impulse::ENV_OUTPUT, 1) == 0.f);
	}
}

static void testSaveAndLoad() {
	Harness h;
	CHECK(!h.m.loop && !h.m.monophonic && !h.m.sumOut);
	CHECK(h.m.envRange == IMPULSE_DEFAULT_ENV_RANGE);
	h.m.loop = true;
	h.m.monophonic = true;
	h.m.sumOut = true;
	h.m.envRange = 1;
	json_t* saved = h.m.dataToJson();
	Harness restored;
	restored.m.dataFromJson(saved);
	json_decref(saved);
	CHECK(restored.m.loop && restored.m.monophonic && restored.m.sumOut);
	CHECK(restored.m.envRange == 1);

	// Bad data does not break the module.
	json_error_t error;
	json_t* bad = json_loads("{\"loop\":\"yes\",\"monophonic\":\"yes\",\"sumOut\":3,\"envRange\":3}", 0, &error);
	CHECK(bad != NULL);
	restored.m.dataFromJson(bad);
	json_decref(bad);
	CHECK(!restored.m.loop && !restored.m.monophonic && !restored.m.sumOut);
	CHECK(restored.m.envRange == IMPULSE_DEFAULT_ENV_RANGE);

	// A patch from the first version: Loop was parameter 3 (a switch), and the data has no "loop" key.
	const char* const oldParams[2] = {
		"[{\"id\":0,\"value\":0.3},{\"id\":2,\"value\":0.7},{\"id\":3,\"value\":1.0}]",
		"[{\"id\":0,\"value\":0.3},{\"id\":2,\"value\":0.7},{\"id\":3,\"value\":0.0}]",
	};
	for (int i = 0; i < 2; ++i) {
		Harness old;
		old.m.loop = i == 1;  // the opposite of the saved setting
		json_t* paramsJ = json_loads(oldParams[i], 0, &error);
		json_t* dataJ = json_loads("{\"monophonic\":false,\"sumOut\":false}", 0, &error);
		CHECK(paramsJ != NULL && dataJ != NULL);
		// Not paramsFromJson: Rack's part of that function needs the Rack engine.
		old.m.loopFromOldParams(paramsJ);
		old.m.dataFromJson(dataJ);
		json_decref(paramsJ);
		json_decref(dataJ);
		CHECK(old.m.loop == (i == 0));
	}
	json_t* empty = json_object();
	h.m.dataFromJson(empty);
	json_decref(empty);
	CHECK(!h.m.monophonic);
	CHECK(h.m.envRange == IMPULSE_DEFAULT_ENV_RANGE);

	// Reset stops the voices and restores the menu defaults.
	h.m.monophonic = true;
	h.m.sumOut = true;
	h.m.loop = true;
	h.m.envRange = 0;
	h.tick(100);
	CHECK(h.out(Impulse::ENV_OUTPUT) > 0.f);
	h.m.onReset();
	h.tick(1);
	CHECK(!h.m.loop && !h.m.monophonic && !h.m.sumOut);
	CHECK(h.m.envRange == IMPULSE_DEFAULT_ENV_RANGE);
	CHECK(h.out(Impulse::ENV_OUTPUT) == 0.f);
}

static void testBadVoltages() {
	Harness h;
	const float bad[5] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f};
	for (int i = 0; i < 5; ++i) {
		for (int input = 0; input < Impulse::INPUTS_LEN; ++input)
			h.patch(input, bad[i], 3);
		h.tick(2000);
		for (int input = 0; input < Impulse::INPUTS_LEN; ++input)
			h.patch(input, 0.f, 3);
		h.tick(2000);
		for (int input = 0; input < Impulse::INPUTS_LEN; ++input)
			h.unpatch(input);
		h.tick(2000);
		CHECK(h.out(Impulse::ENV_OUTPUT) >= 0.f && h.out(Impulse::ENV_OUTPUT) <= 10.f);
	}
	// Bad voltages at the time and velocity inputs, with a good trigger and audio signal.
	for (int i = 0; i < 3; ++i) {
		Harness g;
		g.patch(Impulse::TRIG_INPUT, 0.f);
		g.patch(Impulse::IN_INPUT, 5.f);
		g.patch(Impulse::ATTACK_INPUT, bad[i]);
		g.patch(Impulse::DECAY_INPUT, bad[i]);
		g.patch(Impulse::VEL_INPUT, bad[i]);
		g.patch(Impulse::SHAPE_INPUT, bad[i]);
		g.tick(10);
		g.pulse();
		g.tick(9600);
		CHECK(g.maxEnv[0] <= 10.f && g.maxOut[0] <= 5.f);
	}
}

static void testDefaults() {
	Impulse m;
	CHECK(closeTo(1000.f * impulse::attackSeconds(m.params[Impulse::ATTACK_PARAM].getValue()), 1.f));
	CHECK(closeTo(1000.f * impulse::decaySeconds(m.params[Impulse::DECAY_PARAM].getValue()), 300.f));
}

int main() {
	testDefaults();
	testNoCables();
	testEnvelopeAndVca();
	testCycleTimeAndShape();
	testTimeKnobsAndCv();
	testShapeCv();
	testVelocity();
	testPolyphony();
	testOneVoiceMixesAudio();
	testSumOut();
	testMonophonic();
	testLoop();
	testRetriggerHasNoClick();
	testEnvelopeOutputRange();
	testSaveAndLoad();
	testBadVoltages();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Impulse Rack module tests passed\n");
	return 0;
}
