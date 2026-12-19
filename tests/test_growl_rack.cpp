// Tests of the Growl Rack module without the Rack window: knobs, inputs, output, polyphony, save and load.
// Run with: make test-rack

#include "../src/Growl.cpp"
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

static const float RATE = 48000.f;

struct Harness {
	Growl m;
	Module::ProcessArgs args{};
	float peak[GROWL_VOICES];
	double squares[GROWL_VOICES];
	int samples = 0;

	Harness() {
		args.sampleRate = RATE;
		args.sampleTime = 1.f / RATE;
		// Rack sets channels to 0 on an output with no cable. 1 means "a cable is connected".
		m.outputs[Growl::OUT_OUTPUT].channels = 1;
		clear();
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
	float out(int channel = 0) {
		return m.outputs[Growl::OUT_OUTPUT].getVoltage(channel);
	}
	int channels() {
		return m.outputs[Growl::OUT_OUTPUT].getChannels();
	}
	void clear() {
		for (int c = 0; c < GROWL_VOICES; ++c) {
			peak[c] = 0.f;
			squares[c] = 0.;
		}
		samples = 0;
	}
	float rms(int channel = 0) {
		return samples > 0 ? (float) std::sqrt(squares[channel] / samples) : 0.f;
	}
	void tick() {
		m.process(args);
		++args.frame;
		CHECK(channels() >= 1 && channels() <= GROWL_VOICES);
		for (int c = 0; c < channels(); ++c) {
			CHECK(std::isfinite(out(c)));
			peak[c] = std::max(peak[c], std::fabs(out(c)));
			squares[c] += (double) out(c) * out(c);
		}
		++samples;
	}
	// A sine wave on all channels of IN. The first 100 ms are not measured.
	void sine(float volts, float hz = 220.f, float seconds = 0.5f) {
		int total = (int) (RATE * seconds);
		int inputChannels = std::max(1, (int) m.inputs[Growl::IN_INPUT].channels);
		for (int i = 0; i < total; ++i) {
			if (i == 4800)
				clear();
			for (int c = 0; c < inputChannels; ++c)
				m.inputs[Growl::IN_INPUT].setVoltage(volts * std::sin(2.f * M_PI * hz * i / RATE), c);
			tick();
		}
	}
};

static void testNoCables() {
	Harness h;
	for (int type = 0; type < growl::SHAPER_COUNT; ++type) {
		h.set(Growl::SHAPER_PARAM, (float) type);
		h.set(Growl::AMOUNT_PARAM, 1.f);
		h.clear();
		for (int i = 0; i < 4800; ++i)
			h.tick();
		CHECK(h.channels() == 1);
		CHECK(h.peak[0] == 0.f);
	}
}

static void testDefaults() {
	Harness h;
	CHECK(h.m.params[Growl::DRIVE_PARAM].getValue() == 0.f);
	CHECK(h.m.params[Growl::TONE_PARAM].getValue() == 0.f);
	CHECK(h.m.params[Growl::BIAS_PARAM].getValue() == 0.f);
	CHECK(h.m.params[Growl::MIX_PARAM].getValue() == 1.f);
	CHECK(h.m.params[Growl::SHAPER_PARAM].getValue() == 0.f);
	CHECK(h.m.params[Growl::BYPASS_PARAM].getValue() == 0.f);
	CHECK(h.m.params[Growl::COMP_PARAM].getValue() == 1.f);
	// The knobs at their defaults give these settings of the engine.
	float used[GROWL_KNOBS];
	for (int i = 0; i < GROWL_KNOBS; ++i)
		used[i] = h.m.knobPosition(i);
	growl::Settings s = growlSettings(0, used, false);
	CHECK(closeTo(s.driveDb, 0.f) && closeTo(s.tone, 0.f) && closeTo(s.bias, 0.f) && closeTo(s.mix, 1.f));
	CHECK(closeTo(s.toneHz, 180.f, 0.1f));
	CHECK(closeTo(s.amount, 0.f));
	// The ends of the knobs.
	const float low[GROWL_KNOBS] = {0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
	const float high[GROWL_KNOBS] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
	s = growlSettings(3, low, true);
	CHECK(closeTo(s.driveDb, -24.f) && closeTo(s.tone, -1.f) && closeTo(s.toneHz, 80.f, 0.01f) && s.amount == 0.f && closeTo(s.bias, -1.f) && s.mix == 0.f);
	CHECK(s.type == 3 && s.compensate);
	s = growlSettings(3, high, false);
	CHECK(closeTo(s.driveDb, 24.f) && closeTo(s.tone, 1.f) && closeTo(s.toneHz, 2000.f, 0.5f) && s.amount == 1.f && closeTo(s.bias, 1.f) && s.mix == 1.f);
	// The shaper switch has a name for each curve.
	SwitchQuantity* shaper = dynamic_cast<SwitchQuantity*>(h.m.paramQuantities[Growl::SHAPER_PARAM]);
	CHECK(shaper && (int) shaper->labels.size() == growl::SHAPER_COUNT);
	CHECK(shaper && shaper->getMaxValue() == growl::SHAPER_COUNT - 1);
}

static void testDistortion() {
	// A quiet sine wave through the hard clip with AMOUNT at 0: no change of level.
	Harness h;
	h.patch(Growl::IN_INPUT, 0.f);
	h.set(Growl::SHAPER_PARAM, growl::CLIP);
	h.set(Growl::AMOUNT_PARAM, 0.f);
	h.sine(2.f);
	CHECK(closeTo(h.peak[0], 2.f, 0.02f));
	CHECK(closeTo(h.rms(), 2.f / std::sqrt(2.f), 0.02f));
	// AMOUNT at 100 %: almost a square wave at 5 V.
	h.set(Growl::AMOUNT_PARAM, 1.f);
	h.sine(2.f);
	CHECK(h.rms() > 4.5f && h.rms() < 5.2f);
	CHECK(h.peak[0] < 7.f);
	// DRIVE makes a quiet signal clip, with AMOUNT at 0.
	h.set(Growl::AMOUNT_PARAM, 0.f);
	h.set(Growl::DRIVE_PARAM, 24.f);
	h.sine(2.f);
	CHECK(h.rms() > 4.f);
	h.set(Growl::DRIVE_PARAM, -24.f);
	h.sine(2.f);
	CHECK(closeTo(h.peak[0], 2.f * std::pow(10.f, -24.f / 20.f), 0.01f));
}

static void testEachShaperGivesADifferentSound() {
	std::vector<float> levels;
	for (int type = 0; type < growl::SHAPER_COUNT; ++type) {
		Harness h;
		h.patch(Growl::IN_INPUT, 0.f);
		h.set(Growl::SHAPER_PARAM, (float) type);
		h.set(Growl::AMOUNT_PARAM, 0.7f);
		h.sine(5.f);
		CHECK(h.rms() > 0.3f);
		CHECK(h.peak[0] <= 14.f);
		for (float other : levels)
			CHECK(std::fabs(other - h.rms()) > 1e-3f);
		levels.push_back(h.rms());
	}
}

static void testMixAtZeroIsTheInput() {
	// With MIX at 0 %, the output is the input (a few samples later). The other controls have no effect.
	Harness a, b;
	a.patch(Growl::IN_INPUT, 0.f);
	b.patch(Growl::IN_INPUT, 0.f);
	a.set(Growl::MIX_PARAM, 0.f);
	b.set(Growl::MIX_PARAM, 0.f);
	b.set(Growl::SHAPER_PARAM, growl::FOLD);
	b.set(Growl::AMOUNT_PARAM, 1.f);
	b.set(Growl::DRIVE_PARAM, 20.f);
	b.set(Growl::TONE_PARAM, 0.8f);
	b.set(Growl::BIAS_PARAM, -0.5f);
	for (int i = 0; i < 9600; ++i) {
		float volts = 4.f * std::sin(2.f * M_PI * 330.f * i / RATE);
		a.m.inputs[Growl::IN_INPUT].setVoltage(volts);
		b.m.inputs[Growl::IN_INPUT].setVoltage(volts);
		a.tick();
		b.tick();
		CHECK(a.out() == b.out());
	}
	a.sine(4.f, 330.f);
	CHECK(closeTo(a.rms(), 4.f / std::sqrt(2.f), 0.02f));
	// The delay of the module is 16 samples or less.
	Harness d;
	d.patch(Growl::IN_INPUT, 0.f);
	d.set(Growl::MIX_PARAM, 0.f);
	d.m.inputs[Growl::IN_INPUT].setVoltage(5.f);
	d.tick();
	d.m.inputs[Growl::IN_INPUT].setVoltage(0.f);
	int peakAt = 0;
	float peak = std::fabs(d.out());
	for (int i = 1; i < 40; ++i) {
		d.tick();
		if (std::fabs(d.out()) > peak) {
			peak = std::fabs(d.out());
			peakAt = i;
		}
	}
	CHECK(peakAt >= 14 && peakAt <= 16);
}

static void testPolyphony() {
	Harness h;
	h.patch(Growl::IN_INPUT, 0.f, 4);
	h.set(Growl::SHAPER_PARAM, growl::CLIP);
	h.set(Growl::AMOUNT_PARAM, 1.f);
	for (int i = 0; i < 9600; ++i) {
		float volts = std::sin(2.f * M_PI * 220.f * i / RATE);
		// Channel 3 has no signal. Channel 4 is quieter than channel 1.
		h.m.inputs[Growl::IN_INPUT].setVoltage(3.f * volts, 0);
		h.m.inputs[Growl::IN_INPUT].setVoltage(-3.f * volts, 1);
		h.m.inputs[Growl::IN_INPUT].setVoltage(0.f, 2);
		h.m.inputs[Growl::IN_INPUT].setVoltage(0.001f * volts, 3);
		h.tick();
		CHECK(closeTo(h.out(0), -h.out(1), 1e-4f));
	}
	CHECK(h.channels() == 4);
	CHECK(h.peak[0] > 4.f);
	CHECK(h.peak[2] == 0.f);
	CHECK(h.peak[3] > 0.01f && h.peak[3] < 1.f);
	// Fewer channels: the output follows.
	h.patch(Growl::IN_INPUT, 0.f, 2);
	h.tick();
	CHECK(h.channels() == 2);
	h.m.inputs[Growl::IN_INPUT].channels = 0;
	h.tick();
	CHECK(h.channels() == 1);
}

static void testCv() {
	// 10 V at a CV input moves the value through the full range of the knob:
	// AMOUNT at 0 % with +10 V gives the same sound as AMOUNT at 100 % with no cable.
	const int knobs[] = {Growl::DRIVE_PARAM, Growl::TONE_PARAM, Growl::FREQ_PARAM, Growl::AMOUNT_PARAM, Growl::BIAS_PARAM, Growl::MIX_PARAM};
	for (int id : knobs) {
		Harness byKnob, byCv, middle;
		Harness* all[3] = {&byKnob, &byCv, &middle};
		for (Harness* h : all) {
			h->patch(Growl::IN_INPUT, 0.f);
			h->set(Growl::SHAPER_PARAM, growl::SOFT);
			h->set(Growl::TONE_PARAM, 0.5f);
			h->set(Growl::AMOUNT_PARAM, 0.3f);
			h->set(Growl::BIAS_PARAM, 0.1f);
			h->set(Growl::MIX_PARAM, 0.9f);
		}
		ParamQuantity* quantity = byKnob.m.paramQuantities[id];
		byKnob.set(id, quantity->getMaxValue());
		byCv.set(id, quantity->getMinValue());
		middle.set(id, 0.5f * (quantity->getMinValue() + quantity->getMaxValue()));
		byCv.patch(id, 10.f);
		int different = 0;
		for (int i = 0; i < 4800; ++i) {
			float volts = 4.f * std::sin(2.f * M_PI * 220.f * i / RATE);
			for (Harness* h : all) {
				h->m.inputs[Growl::IN_INPUT].setVoltage(volts);
				h->tick();
			}
			CHECK(closeTo(byKnob.out(), byCv.out(), 1e-4f));
			if (std::fabs(byKnob.out() - middle.out()) > 1e-3f)
				different++;
		}
		// The knob has an effect.
		CHECK(different > 1000);
		// The values for the marks around the knob.
		CHECK(byCv.m.modulated[id].load() && closeTo(byCv.m.usedKnob[id], 1.f));
		CHECK(!byKnob.m.modulated[id].load() && closeTo(byKnob.m.usedKnob[id], 1.f));
		CHECK(closeTo(middle.m.usedKnob[id], 0.5f));
		// A negative voltage decreases the value. The value stops at the end of the knob.
		byCv.set(id, quantity->getMaxValue());
		byCv.patch(id, -5.f);
		byCv.tick();
		CHECK(closeTo(byCv.m.usedKnob[id], 0.5f));
		byCv.patch(id, -30.f);
		byCv.tick();
		CHECK(closeTo(byCv.m.usedKnob[id], 0.f));
	}

	// A polyphonic CV gives each voice its own value.
	Harness h;
	h.patch(Growl::IN_INPUT, 0.f, 2);
	h.set(Growl::SHAPER_PARAM, growl::CLIP);
	h.set(Growl::AMOUNT_PARAM, 0.f);
	h.patch(Growl::AMOUNT_INPUT, 0.f, 2);
	h.m.inputs[Growl::AMOUNT_INPUT].setVoltage(10.f, 1);
	h.sine(1.f);
	CHECK(closeTo(h.peak[0], 1.f, 0.02f));
	CHECK(h.rms(1) > 4.5f);
	// A mono CV goes to all voices.
	h.patch(Growl::AMOUNT_INPUT, 10.f, 1);
	h.sine(1.f);
	CHECK(h.rms(0) > 4.5f && h.rms(1) > 4.5f);
}

static void testBypassSwitch() {
	// With BYPASS on, the output is the clean signal: the same as MIX at 0 %.
	Harness h, dry;
	Harness* both[2] = {&h, &dry};
	for (Harness* each : both) {
		each->patch(Growl::IN_INPUT, 0.f);
		each->set(Growl::SHAPER_PARAM, growl::CLIP);
		each->set(Growl::AMOUNT_PARAM, 1.f);
	}
	dry.set(Growl::MIX_PARAM, 0.f);
	CHECK(h.m.params[Growl::BYPASS_PARAM].getValue() == 0.f);
	float last = 0.f, maxStep = 0.f;
	int same = 0;
	for (int i = 0; i < 9600; ++i) {
		float volts = 0.5f * std::sin(2.f * M_PI * 100.f * i / RATE);
		h.m.inputs[Growl::IN_INPUT].setVoltage(volts);
		dry.m.inputs[Growl::IN_INPUT].setVoltage(volts);
		if (i == 2400)
			h.set(Growl::BYPASS_PARAM, 1.f);
		if (i == 4800)
			h.set(Growl::BYPASS_PARAM, 0.f);
		h.tick();
		dry.tick();
		// 10 ms after the switch, the change is complete.
		if (i >= 2400 + 500 && i < 4800)
			CHECK(h.out() == dry.out());
		// Effect on: a 0.5 V sine wave comes out as a 5 V square wave.
		if ((i >= 1200 && i < 2400) || i >= 4800 + 500) {
			if (std::fabs(h.out()) > 3.f)
				same++;
		}
		// The switch makes no click: no jump larger than the jumps of the square wave.
		if (i >= 2400 && i < 4800 + 500)
			maxStep = std::max(maxStep, std::fabs(h.out() - last));
		last = h.out();
	}
	CHECK(same > 4500);
	CHECK(maxStep < 6.f);
	// The display and the marks of the MIX knob keep the knob value in bypass.
	h.set(Growl::BYPASS_PARAM, 1.f);
	for (int i = 0; i < 1000; ++i)
		h.tick();
	CHECK(closeTo(h.m.usedKnob[Growl::MIX_PARAM], 1.f));
	CHECK(h.m.wetLevel == 0.f);
	// Initialize sets the effect on again.
	h.m.onReset();
	CHECK(h.m.wetLevel == 1.f);
}

static void testToneCompensation() {
	Harness off, on;
	Harness* both[2] = {&off, &on};
	for (Harness* h : both) {
		h->patch(Growl::IN_INPUT, 0.f);
		h->set(Growl::SHAPER_PARAM, growl::CLIP);
		h->set(Growl::AMOUNT_PARAM, 0.f);
		h->set(Growl::TONE_PARAM, 1.f);
	}
	// The switch is on in a new module.
	off.set(Growl::COMP_PARAM, 0.f);
	// A quiet high note: TONE makes it louder. With the compensation on, the level stays the same.
	off.sine(0.2f, 8000.f);
	on.sine(0.2f, 8000.f);
	CHECK(closeTo(off.rms(), 0.2f * std::pow(10.f, 9.f / 20.f) / std::sqrt(2.f), 0.01f));
	CHECK(closeTo(on.rms(), 0.2f / std::sqrt(2.f), 0.002f));
}

static void testToneFrequencyHasAnEffect() {
	// A loud sawtooth wave through the soft sine. With the compensation on, the HZ knob changes the
	// level of the output by more than 4 dB between its two ends, with TONE at +50 %.
	// With the compensation off, the shaper removes most of the difference (less than 1.5 dB).
	float level[2][2];
	for (int comp = 0; comp < 2; ++comp)
		for (int end = 0; end < 2; ++end) {
			Harness h;
			h.patch(Growl::IN_INPUT, 0.f);
			h.set(Growl::AMOUNT_PARAM, 0.4f);
			h.set(Growl::TONE_PARAM, 0.5f);
			h.set(Growl::FREQ_PARAM, (float) end);
			h.set(Growl::COMP_PARAM, (float) comp);
			double phase = 0.;
			for (int i = 0; i < 48000; ++i) {
				if (i == 24000)
					h.clear();
				phase += 110. / RATE;
				if (phase >= 1.)
					phase -= 1.;
				h.m.inputs[Growl::IN_INPUT].setVoltage(5.f * (float) (2. * phase - 1.));
				h.tick();
			}
			level[comp][end] = 20.f * std::log10(h.rms());
		}
	CHECK(std::fabs(level[1][1] - level[1][0]) > 4.f);
	CHECK(std::fabs(level[0][1] - level[0][0]) < 1.5f);
}

static void testSaveAndLoad() {
	// Panel theme and display colour can be restored independently.
	Harness h;
	h.m.color = 2;
	CHECK(h.m.darkPanel);
	json_t* data = h.m.dataToJson();
	Harness restored;
	restored.m.dataFromJson(data);
	CHECK(restored.m.darkPanel && restored.m.color == 2);
	json_object_set_new(data, "darkPanel", json_false());
	restored.m.dataFromJson(data);
	CHECK(!restored.m.darkPanel && restored.m.color == 2);
	// Data with no look settings (a factory preset) keeps the look of the module.
	// (The Light theme for modules from before release 0.85 is in fromJson: see tests/test_menus.cpp.)
	restored.m.darkPanel = true;
	json_object_del(data, "darkPanel");
	restored.m.dataFromJson(data);
	CHECK(restored.m.darkPanel && restored.m.color == 2);
	json_object_del(data, "color");
	restored.m.dataFromJson(data);
	CHECK(restored.m.darkPanel && restored.m.color == 2);
	json_decref(data);
	// Initialize stops the sound of the old signal.
	h.patch(Growl::IN_INPUT, 0.f);
	h.sine(5.f);
	h.m.onReset();
	h.m.inputs[Growl::IN_INPUT].setVoltage(0.f);
	h.clear();
	for (int i = 0; i < 100; ++i)
		h.tick();
	CHECK(h.peak[0] == 0.f);
}

static void testSampleRates() {
	// The same result at each sample rate of Rack.
	const float rates[] = {44100.f, 48000.f, 96000.f, 192000.f};
	for (float rate : rates) {
		Harness h;
		h.args.sampleRate = rate;
		h.args.sampleTime = 1.f / rate;
		h.patch(Growl::IN_INPUT, 0.f);
		h.set(Growl::SHAPER_PARAM, growl::TUBE);
		h.set(Growl::AMOUNT_PARAM, 0.5f);
		h.set(Growl::TONE_PARAM, 0.5f);
		h.set(Growl::COMP_PARAM, 0.f);
		h.clear();
		int total = (int) rate;
		for (int i = 0; i < total; ++i) {
			if (i == total / 2)
				h.clear();
			h.m.inputs[Growl::IN_INPUT].setVoltage(3.f * std::sin(2.f * M_PI * 220.f * i / rate));
			h.tick();
		}
		CHECK(closeTo(h.rms(), 5.47f, 0.15f));
	}
}

static void testBadVoltages() {
	const float bad[] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 5000.f};
	for (int type = 0; type < growl::SHAPER_COUNT; ++type) {
		Harness h;
		h.set(Growl::SHAPER_PARAM, (float) type);
		for (float value : bad) {
			for (int id = 0; id < Growl::INPUTS_LEN; ++id)
				h.patch(id, value, 3);
			h.clear();
			for (int i = 0; i < 200; ++i)
				h.tick();
			// The wet signal stops at 12 V. The dry signal (MIX CV below zero) stops at 50 V.
			for (int c = 0; c < 3; ++c)
				CHECK(h.peak[c] <= 60.f);
		}
		// A very high voltage at IN only, with MIX at 100 %: 12 V, plus a small overshoot of the output filter.
		for (int id = 0; id < GROWL_KNOBS; ++id)
			h.patch(id, 0.f, 3);
		for (int i = 0; i < 200; ++i)
			h.tick();
		h.clear();
		for (int i = 0; i < 2000; ++i) {
			h.patch(Growl::IN_INPUT, (i / 50) % 2 == 0 ? 1e30f : -1e30f, 3);
			h.tick();
		}
		for (int c = 0; c < 3; ++c)
			CHECK(h.peak[c] <= 15.f);
		// Good voltages again: the module works again.
		for (int id = 0; id < GROWL_KNOBS; ++id)
			h.patch(id, 0.f, 3);
		h.patch(Growl::IN_INPUT, 0.f, 3);
		h.set(Growl::AMOUNT_PARAM, 0.5f);
		h.sine(5.f, 220.f, 1.f);
		for (int c = 0; c < 3; ++c)
			CHECK(h.rms(c) > 0.1f && h.peak[c] <= 15.f);
	}
}

static void testCompressorParam() {
	Harness off, on;
	off.patch(Growl::IN_INPUT, 0.f);
	on.patch(Growl::IN_INPUT, 0.f);
	off.set(Growl::SHAPER_PARAM, growl::DIODE);
	on.set(Growl::SHAPER_PARAM, growl::DIODE);
	off.set(Growl::AMOUNT_PARAM, 0.3f);
	on.set(Growl::AMOUNT_PARAM, 0.3f);
	CHECK(off.m.params[Growl::COMPRESS_PARAM].getValue() == 0.f);
	on.set(Growl::COMPRESS_PARAM, 0.75f);

	off.sine(1.5f);
	on.sine(1.5f);
	CHECK(off.m.compGrDb.load() == 0.f);
	CHECK(on.m.compGrDb.load() < -2.f);
	// Auto-makeup makes mid-level driven Diode noticeably louder & punchier.
	CHECK(on.rms() > off.rms() * 1.3f);
	CHECK(on.peak[0] <= 12.5f);
}

int main() {
	testNoCables();
	testDefaults();
	testDistortion();
	testEachShaperGivesADifferentSound();
	testMixAtZeroIsTheInput();
	testPolyphony();
	testCv();
	testBypassSwitch();
	testToneCompensation();
	testToneFrequencyHasAnEffect();
	testSaveAndLoad();
	testSampleRates();
	testBadVoltages();
	testCompressorParam();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Growl Rack module tests passed\n");
	return 0;
}
