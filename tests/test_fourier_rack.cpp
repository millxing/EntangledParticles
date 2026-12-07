// Tests of the Fourier Rack module without the Rack window: knobs, inputs, outputs, voices, save and load.
// Run with: make test-rack

#include "../src/Fourier.cpp"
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

static bool closeTo(float a, float b, float epsilon) {
	return std::fabs(a - b) <= epsilon;
}

struct Harness {
	Fourier m;
	Module::ProcessArgs args{};

	explicit Harness(float rate = 48000.f) {
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		// Rack sets channels to 0 on an output with no cable. 1 means "a cable is connected".
		for (int i = 0; i < Fourier::OUTPUTS_LEN; ++i)
			m.outputs[i].channels = 1;
		// Rack ignores a button that is down at the first sample, so run one sample first.
		m.process(args);
	}
	void set(int param, float value) {
		m.params[param].setValue(value);
	}
	void patch(int input, float volts, int channels = 1) {
		m.inputs[input].channels = channels;
		for (int c = 0; c < channels; ++c)
			m.inputs[input].voltages[c] = volts;
	}
	float out(int id) {
		return m.outputs[id].getVoltage();
	}
	// Runs n samples and returns the output `id` of each sample.
	std::vector<float> run(int n, int id = Fourier::ODD_OUTPUT) {
		std::vector<float> x;
		for (int i = 0; i < n; ++i) {
			m.process(args);
			x.push_back(out(id));
		}
		return x;
	}
	void press() {
		set(Fourier::VOICES_PARAM, 1.f);
		m.process(args);
		set(Fourier::VOICES_PARAM, 0.f);
		m.process(args);
	}
};

static float peak(const std::vector<float>& x) {
	float p = 0.f;
	for (float v : x)
		p = std::max(p, std::fabs(v));
	return p;
}

// Frequency from rising zero crossings.
static float frequency(const std::vector<float>& x, float rate) {
	int first = -1, last = -1, count = 0;
	for (size_t i = 1; i < x.size(); ++i) {
		if (x[i - 1] < 0.f && x[i] >= 0.f) {
			if (first < 0)
				first = (int) i;
			last = (int) i;
			++count;
		}
	}
	if (count < 2)
		return 0.f;
	return (count - 1) * rate / (float) (last - first);
}

static float amplitude(const std::vector<float>& x, float hz, float rate) {
	double re = 0, im = 0, w = 2.0 * M_PI * hz / rate;
	for (size_t i = 0; i < x.size(); ++i) {
		re += x[i] * std::cos(w * i);
		im += x[i] * std::sin(w * i);
	}
	return (float) (2.0 * std::sqrt(re * re + im * im) / x.size());
}

static void testDefault() {
	Harness h;
	std::vector<float> odd = h.run(48000);
	CHECK(peak(odd) > 4.f && peak(odd) < 7.f);
	std::vector<float> fund = h.run(48000, Fourier::FUND_OUTPUT);
	CHECK(closeTo(peak(fund), 3.f, 0.01f));
	CHECK(closeTo(frequency(fund, 48000.f), fourier::C4, 0.5f));
	CHECK(h.m.shownVoices == 1);
	CHECK(h.m.lights[Fourier::VOICES_LIGHT + 1].getBrightness() == 1.f);  // green
	CHECK(h.m.lights[Fourier::VOICES_LIGHT + 0].getBrightness() == 0.f);
	CHECK(!h.m.modulated[Fourier::PARTIALS_PARAM]);
}

static void testPitch() {
	Harness h;
	h.patch(Fourier::PITCH_INPUT, 1.f);
	std::vector<float> fund = h.run(48000, Fourier::FUND_OUTPUT);
	CHECK(closeTo(frequency(fund, 48000.f), 2.f * fourier::C4, 1.f));
	h.patch(Fourier::PITCH_INPUT, 0.f);
	h.set(Fourier::COARSE_PARAM, -1.f);
	h.set(Fourier::FINE_PARAM, 1.f);  // +1 semitone
	fund = h.run(48000, Fourier::FUND_OUTPUT);
	CHECK(closeTo(frequency(fund, 48000.f), 0.5f * fourier::C4 * std::pow(2.f, 1.f / 12.f), 0.5f));
	// The display shows the frequency.
	CHECK(closeTo(h.m.shownHz, 0.5f * fourier::C4 * std::pow(2.f, 1.f / 12.f), 0.1f));
	// Exponential FM does nothing at depth 0, 1 V/oct at full depth.
	h.set(Fourier::COARSE_PARAM, 0.f);
	h.set(Fourier::FINE_PARAM, 0.f);
	h.patch(Fourier::EXP_FM_INPUT, 1.f);
	fund = h.run(24000, Fourier::FUND_OUTPUT);
	CHECK(closeTo(frequency(fund, 48000.f), fourier::C4, 1.f));
	h.set(Fourier::EXP_FM_PARAM, 1.f);
	fund = h.run(24000, Fourier::FUND_OUTPUT);
	CHECK(closeTo(frequency(fund, 48000.f), 2.f * fourier::C4, 2.f));
}

static void testVoicesButton() {
	Harness h;
	h.press();
	CHECK(h.m.voiceMode == 1);
	h.run(64);
	CHECK(h.m.shownVoices == 3);
	CHECK(h.m.lights[Fourier::VOICES_LIGHT + 0].getBrightness() == 1.f);  // orange
	CHECK(h.m.lights[Fourier::VOICES_LIGHT + 1].getBrightness() > 0.3f);
	h.press();
	h.run(64);
	CHECK(h.m.shownVoices == 5);
	h.press();
	h.run(64);
	CHECK(h.m.shownVoices == 1);
	// The press restarts the phases.
	h.run(1000);
	h.press();
	CHECK(h.m.engine.rootPhase() < 0.02f);
}

// Three detuned voices: the level stays about the same, and the voices beat.
static void testSpread() {
	Harness h;
	h.set(Fourier::PARTIALS_PARAM, 0.f);  // one sine per voice
	float single = peak(h.run(48000));
	h.m.voiceMode = 1;
	h.set(Fourier::SPREAD_PARAM, 0.3f);   // 0.324 semitone
	std::vector<float> x = h.run(96000);
	float d = fourier::detuneFromSpread(0.3f);
	CHECK(amplitude(x, fourier::C4 * std::pow(2.f, d / 12.f), 48000.f) > 0.5f);
	CHECK(amplitude(x, fourier::C4 * std::pow(2.f, -d / 12.f), 48000.f) > 0.5f);
	CHECK(peak(x) < 2.f * single);
	// No spread: three voices in phase, the same level as one voice.
	h.set(Fourier::SPREAD_PARAM, 0.f);
	h.press();
	h.press();
	h.press();  // 3 -> 5 -> 1 -> 3 voices, phases in sync
	CHECK(h.m.voiceMode == 1);
	CHECK(closeTo(peak(h.run(4800)), single, 0.05f));
}

// CHORD: 3 channels give 3 voices at 0, +4, +7 semitones.
static void testChord() {
	Harness h;
	h.set(Fourier::PARTIALS_PARAM, 0.f);
	h.m.inputs[Fourier::CHORD_INPUT].channels = 3;
	h.m.inputs[Fourier::CHORD_INPUT].voltages[0] = 0.f;
	h.m.inputs[Fourier::CHORD_INPUT].voltages[1] = 4.f / 12.f + 0.01f;  // rounded to 4 semitones
	h.m.inputs[Fourier::CHORD_INPUT].voltages[2] = 7.f / 12.f;
	std::vector<float> x = h.run(48000);
	CHECK(h.m.shownVoices == 3);
	for (int semis : {0, 4, 7})
		CHECK(amplitude(x, fourier::C4 * std::pow(2.f, semis / 12.f), 48000.f) > 0.5f);
	CHECK(amplitude(x, fourier::C4 * std::pow(2.f, 5 / 12.f), 48000.f) < 0.05f);
	CHECK(peak(x) <= 10.f);
}

// BANK LENGTH 1: ODD has partials 1, 3, 5 ..., EVEN has 1, 2, 4 ...
static void testBank() {
	Harness h;
	h.set(Fourier::BANK_PARAM, 1.f);
	h.run(256);
	std::vector<float> odd, even;
	for (int i = 0; i < 48000; ++i) {
		h.m.process(h.args);
		odd.push_back(h.out(Fourier::ODD_OUTPUT));
		even.push_back(h.out(Fourier::EVEN_OUTPUT));
	}
	float f = fourier::C4;
	CHECK(amplitude(odd, 2.f * f, 48000.f) < 0.01f);
	CHECK(amplitude(odd, 3.f * f, 48000.f) > 0.5f);
	CHECK(amplitude(even, 2.f * f, 48000.f) > 0.5f);
	CHECK(amplitude(even, 3.f * f, 48000.f) < 0.01f);
	CHECK(h.m.shownBank == 1);
	// A CV moves the bank length: +5 V x 1.6 = +8.
	h.patch(Fourier::BANK_INPUT, 5.f);
	h.run(64);
	CHECK(h.m.shownBank == 8);
	CHECK(h.m.modulated[Fourier::BANK_PARAM]);
	CHECK(closeTo(h.m.used[Fourier::BANK_PARAM], 1.f, 1e-6f));
}

// The CVs: 10 V = the full travel of a 0..1 knob; DENSITY CV is scaled by its trimpot.
static void testCvs() {
	Harness h;
	h.patch(Fourier::PARTIALS_INPUT, -5.f);
	h.run(64);
	CHECK(closeTo(h.m.shownPartials, fourier::partialsFromKnob(0.5f), 0.01f));
	CHECK(closeTo(h.m.used[Fourier::PARTIALS_PARAM], 0.5f, 1e-6f));
	h.patch(Fourier::DENSITY_INPUT, 5.f);
	h.set(Fourier::DENSITY_CV_PARAM, 0.5f);
	h.run(64);
	CHECK(closeTo(h.m.used[Fourier::DENSITY_PARAM], 0.25f, 1e-6f));
	h.patch(Fourier::TENSION_INPUT, -5.f);
	h.run(64);
	CHECK(closeTo(h.m.shownTension, -1.f, 1e-6f));
	h.patch(Fourier::FACTOR_INPUT, 2.f);  // 2 x 1.4 = 2.8 -> step 3 = x4
	h.run(64);
	CHECK(h.m.shownFactor == 3);
	// Bad voltages do no harm.
	h.patch(Fourier::TILT_INPUT, NAN);
	h.patch(Fourier::PITCH_INPUT, INFINITY);
	std::vector<float> x = h.run(4800);
	for (float v : x)
		CHECK(std::isfinite(v));
}

// Through-zero linear FM: the outputs stay finite and in range, and the sound changes.
static void testLinearFm() {
	Harness h;
	std::vector<float> plain = h.run(4800);
	h.set(Fourier::LIN_FM_PARAM, 1.f);
	h.m.inputs[Fourier::LIN_FM_INPUT].channels = 1;
	std::vector<float> fm;
	float phase = 0.f;
	for (int i = 0; i < 48000; ++i) {
		phase += 523.25f / 48000.f;
		h.m.inputs[Fourier::LIN_FM_INPUT].voltages[0] = 5.f * std::sin(2.f * M_PI * phase);
		h.m.process(h.args);
		fm.push_back(h.out(Fourier::ODD_OUTPUT));
	}
	for (float v : fm)
		CHECK(std::isfinite(v) && std::fabs(v) <= 10.f);
	CHECK(amplitude(fm, fourier::C4, 48000.f) < 0.5f * amplitude(plain, fourier::C4, 48000.f));
}

static void testSquareFund() {
	Harness h;
	h.m.fundSquare = true;
	std::vector<float> x = h.run(48000, Fourier::FUND_OUTPUT);
	int high = 0;
	for (float v : x)
		if (v > 2.9f)
			++high;
	CHECK(high > 20000 && high < 26000);
	CHECK(closeTo(frequency(x, 48000.f), fourier::C4, 0.5f));
}

static void testSync() {
	Harness h;
	h.run(1000);
	h.patch(Fourier::SYNC_INPUT, 10.f);
	h.m.process(h.args);
	CHECK(h.m.engine.rootPhase() < 0.01f);
	// The menu item asks the audio thread.
	h.patch(Fourier::SYNC_INPUT, 10.f);
	h.run(1000);
	h.m.resyncRequest = true;
	h.m.process(h.args);
	CHECK(h.m.engine.rootPhase() < 0.01f);
	CHECK(!h.m.resyncRequest);
}

static void testSaveLoad() {
	Harness a;
	a.m.voiceMode = 2;
	a.m.fundSquare = true;
	json_t* j = a.m.dataToJson();
	Harness b;
	b.m.dataFromJson(j);
	json_decref(j);
	CHECK(b.m.voiceMode == 2);
	CHECK(b.m.fundSquare);
	b.run(64);
	CHECK(b.m.shownVoices == 5);
	b.m.onReset();
	CHECK(b.m.voiceMode == 0 && !b.m.fundSquare);
}

static void testQuantities() {
	Harness h;
	h.set(Fourier::FACTOR_PARAM, -7.f);
	CHECK(h.m.getParamQuantity(Fourier::FACTOR_PARAM)->getDisplayValueString() == "1:8");
	h.set(Fourier::FACTOR_PARAM, 2.f);
	CHECK(h.m.getParamQuantity(Fourier::FACTOR_PARAM)->getDisplayValueString() == "x3");
	h.set(Fourier::BANK_PARAM, 3.f);
	CHECK(h.m.getParamQuantity(Fourier::BANK_PARAM)->getDisplayValueString() == "+3");
	h.set(Fourier::PARTIALS_PARAM, 0.f);
	CHECK(h.m.getParamQuantity(Fourier::PARTIALS_PARAM)->getDisplayValueString() == "1.0");
}

static void testSampleRates() {
	for (float rate : {44100.f, 96000.f, 192000.f}) {
		Harness h(rate);
		h.set(Fourier::COARSE_PARAM, 4.f);  // 4.2 kHz: most partials are above the cut
		std::vector<float> x = h.run((int) rate / 4);
		CHECK(peak(x) > 3.f && peak(x) <= 10.f);
		CHECK(amplitude(x, 4.f * 16.f * fourier::C4, rate) > 0.3f);
	}
}

int main() {
	testDefault();
	testPitch();
	testVoicesButton();
	testSpread();
	testChord();
	testBank();
	testCvs();
	testLinearFm();
	testSquareFund();
	testSync();
	testSaveLoad();
	testQuantities();
	testSampleRates();
	if (failures) {
		std::printf("Fourier rack: %d FAILED\n", failures);
		return 1;
	}
	std::printf("Fourier rack: all tests passed\n");
	return 0;
}
