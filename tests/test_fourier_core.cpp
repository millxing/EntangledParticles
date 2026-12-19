// Tests of the Fourier engine. No Rack code is necessary.
// Run with: make test

#include "FourierCore.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace fourier;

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

static const float RATE = 48000.f;
static const float F0 = 187.5f;     // 256 samples per cycle, so a test window has whole cycles
static const int PERIOD = 256;

struct Signal {
	std::vector<float> outA, outB;
};

// Runs the engine with fixed controls. The first `settle` samples are not kept.
static Signal run(const Controls& c, int samples, float hz = F0, int voices = 1, const float* detune = nullptr, int settle = 4 * BLOCK) {
	Engine e;
	float inc[MAX_VOICES];
	for (int v = 0; v < voices; ++v)
		inc[v] = hz * std::pow(2.f, (detune ? detune[v] : 0.f) / 12.f) / RATE;
	Signal s;
	float norm = voices > 1 ? 1.f / std::sqrt((float) voices) : 1.f;
	for (int i = 0; i < settle + samples; ++i) {
		if (i % BLOCK == 0)
			e.beginBlock(c, RATE, inc[0], inc[0] * 0.5f, norm);
		float a, b;
		e.step(inc, voices, a, b);
		if (i >= settle) {
			s.outA.push_back(a);
			s.outB.push_back(b);
		}
	}
	return s;
}

// Amplitude (peak volts) of frequency hz in x.
static float amplitude(const std::vector<float>& x, float hz) {
	double re = 0, im = 0;
	double w = 2.0 * M_PI * hz / RATE;
	for (size_t i = 0; i < x.size(); ++i) {
		re += x[i] * std::cos(w * i);
		im += x[i] * std::sin(w * i);
	}
	return (float) (2.0 * std::sqrt(re * re + im * im) / x.size());
}

static float peak(const std::vector<float>& x) {
	float m = 0.f;
	for (float v : x)
		m = std::max(m, std::fabs(v));
	return m;
}

static void testSine() {
	float worst = 0.f;
	for (int i = -20000; i <= 20000; ++i) {
		float x = i / 7919.f;
		worst = std::max(worst, std::fabs(sin2pi(x) - (float) std::sin(2.0 * M_PI * x)));
	}
	CHECK(worst < 5e-6f);
}

static void testMappings() {
	CHECK(closeTo(partialsFromKnob(0.f), 1.f, 1e-4f));
	CHECK(closeTo(partialsFromKnob(1.f), 512.f, 1e-2f));
	CHECK(closeTo(tiltFromKnob(0.f), 3.f, 1e-6f));
	CHECK(closeTo(tiltFromKnob(0.5f), 1.f, 1e-6f));
	CHECK(closeTo(tiltFromKnob(1.f), 0.f, 1e-6f));
	CHECK(stretchFromKnob(0.03f) == 0.f);
	CHECK(stretchFromKnob(-0.03f) == 0.f);
	CHECK(closeTo(stretchFromKnob(1.f), 1.f, 1e-6f));
	CHECK(closeTo(stretchFromKnob(-1.f), -1.f, 1e-6f));
	CHECK(multRatio(0) == 1.f && multRatio(1) == 2.f && multRatio(7) == 8.f);
	CHECK(closeTo(multRatio(-1), 0.5f, 1e-6f) && closeTo(multRatio(-7), 0.125f, 1e-6f));
	// Voices 2 and 4 down, 3 and 5 up.
	CHECK(voiceDetune(0, 5, 1.f) == 0.f);
	CHECK(voiceDetune(1, 3, 1.f) == -1.f && voiceDetune(2, 3, 1.f) == 1.f);
	CHECK(voiceDetune(1, 5, 1.f) == -0.5f && voiceDetune(2, 5, 1.f) == 0.5f);
	CHECK(voiceDetune(3, 5, 1.f) == -1.f && voiceDetune(4, 5, 1.f) == 1.f);
	// Stretch: fundamental fixed, harmonic at 0, spread above 0, compressed below 0, folds at the minimum.
	for (float u : {-1.f, -0.3f, 0.f, 0.4f, 1.f})
		CHECK(stretchRatio(1, u) == 1.f);
	CHECK(stretchRatio(7, 0.f) == 7.f);
	CHECK(stretchRatio(10, 0.5f) > 10.f && stretchRatio(10, 1.f) > stretchRatio(10, 0.5f));
	CHECK(stretchRatio(10, -0.5f) < 10.f);
	CHECK(stretchRatio(100, -1.f) < 0.f);
	// Comb: no change with 0 notches; every even partial removed at 256; fundamental always 1.
	CHECK(combGain(5, 0.f, 0.f, 0.5f) == 1.f);
	CHECK(combGain(1, 256.f, 1.f, 1.f) == 1.f);
	for (int k = 2; k < 40; ++k)
		CHECK(k % 2 == 0 ? combGain(k, 256.f, 0.f, 0.5f) < 1e-3f : combGain(k, 256.f, 0.f, 0.5f) > 0.999f);
	// Resonance: narrow notches at minimum (most partials near 1), wide notches at maximum.
	float lowPeak = 0.f, highPeak = 0.f;
	for (int k = 2; k < 200; ++k) {
		lowPeak += combGain(k, 20.f, 0.f, 0.f);
		highPeak += combGain(k, 20.f, 0.f, 1.f);
	}
	CHECK(lowPeak > 0.8f * 198.f);
	CHECK(highPeak < 0.3f * 198.f);
	// Split, as in the manual example: 3 gives OUT B 2,3,4,8,9,10 and OUT A 5,6,7,11,12,13.
	CHECK(splitRoute(1, 3) == BOTH);
	for (int k : {2, 3, 4, 8, 9, 10})
		CHECK(splitRoute(k, 3) == OUT_B);
	for (int k : {5, 6, 7, 11, 12, 13})
		CHECK(splitRoute(k, 3) == OUT_A);
	for (int k = 2; k < 20; ++k)
		CHECK(splitRoute(k, 1) == (k % 2 == 0 ? OUT_B : OUT_A));
	CHECK(splitRoute(5, 0) == BOTH);
	CHECK(multApplies(4, 3) && !multApplies(5, 3));
	CHECK(!multApplies(4, -3) && multApplies(5, -3));
	CHECK(multApplies(5, 0) && !multApplies(1, 0));
}

// Default: a sawtooth. Partial k has amplitude 1/k of the fundamental. Both outputs are the same.
static void testSawtooth() {
	Controls c;
	Signal s = run(c, PERIOD * 64);
	float a1 = amplitude(s.outA, F0);
	CHECK(a1 > 1.f);
	for (int k = 2; k <= 12; ++k)
		CHECK(closeTo(amplitude(s.outA, F0 * k) / a1, 1.f / k, 0.01f));
	float diff = 0.f;
	for (size_t i = 0; i < s.outA.size(); ++i)
		diff = std::max(diff, std::fabs(s.outA[i] - s.outB[i]));
	CHECK(diff < 1e-5f);
	// About +-5 V.
	float p = peak(s.outA);
	CHECK(p > 4.f && p < 6.5f);
}

static void testPartialCount() {
	Controls c;
	c.partials = 5.f;
	Signal s = run(c, PERIOD * 64);
	float a1 = amplitude(s.outA, F0);
	CHECK(closeTo(amplitude(s.outA, F0 * 5) / a1, 0.2f, 0.01f));
	CHECK(amplitude(s.outA, F0 * 6) / a1 < 1e-3f);
	c.partials = 1.f;
	s = run(c, PERIOD * 64);
	a1 = amplitude(s.outA, F0);
	CHECK(amplitude(s.outA, F0 * 2) / a1 < 1e-3f);
	// One sine: the RMS level stays the same as for the sawtooth (volume compensation): peak = 2.45 x sqrt 2.
	CHECK(closeTo(peak(s.outA), LEVEL * std::sqrt(2.f), 0.05f));
}

static void testTilt() {
	Controls c;
	c.tilt = 0.f;  // flat
	c.partials = 16.f;
	Signal s = run(c, PERIOD * 64);
	float a1 = amplitude(s.outA, F0);
	CHECK(closeTo(amplitude(s.outA, F0 * 9) / a1, 1.f, 0.02f));
	c.tilt = 3.f;
	s = run(c, PERIOD * 64);
	a1 = amplitude(s.outA, F0);
	CHECK(closeTo(amplitude(s.outA, F0 * 2) / a1, 0.125f, 0.01f));
}

// 256 notches: sawtooth to square wave (odd partials only).
static void testSquare() {
	Controls c;
	c.notches = 256.f;
	Signal s = run(c, PERIOD * 64);
	float a1 = amplitude(s.outA, F0);
	for (int k = 2; k <= 12; ++k) {
		float rel = amplitude(s.outA, F0 * k) / a1;
		if (k % 2 == 0)
			CHECK(rel < 2e-3f);
		else
			CHECK(closeTo(rel, 1.f / k, 0.01f));
	}
}

// Split 1, mult x2: OUT B has partials 2, 4, 6 at twice their frequency; OUT A has 1, 3, 5.
static void testSplit() {
	Controls c;
	c.split = 1;
	Signal s = run(c, PERIOD * 64);
	float a1 = amplitude(s.outA, F0), b1 = amplitude(s.outB, F0);
	CHECK(a1 > 1.f && b1 > 1.f);
	CHECK(amplitude(s.outA, F0 * 2) / a1 < 1e-3f);
	CHECK(amplitude(s.outA, F0 * 3) / a1 > 0.2f);
	CHECK(amplitude(s.outB, F0 * 2) / b1 > 0.3f);
	CHECK(amplitude(s.outB, F0 * 3) / b1 < 1e-3f);

	c.mult = 1;  // x2
	s = run(c, PERIOD * 64);
	b1 = amplitude(s.outB, F0);
	a1 = amplitude(s.outA, F0);
	CHECK(amplitude(s.outB, F0 * 4) / b1 > 0.3f);   // partial 2 moved to 4 x F0
	CHECK(amplitude(s.outB, F0 * 2) / b1 < 1e-3f);
	CHECK(closeTo(amplitude(s.outA, F0 * 3) / a1, 1.f / 3.f, 0.01f));  // OUT A unchanged

	c.split = -1;  // MULT goes to the partials of OUT A
	s = run(c, PERIOD * 64);
	a1 = amplitude(s.outA, F0);
	CHECK(amplitude(s.outA, F0 * 6) / a1 > 0.2f);    // partial 3 moved to 6 x F0
	CHECK(amplitude(s.outA, F0 * 3) / a1 < 1e-3f);
}

// No partial above 21 kHz: at 4.5 kHz, partial 5 is at 22.5 kHz and partial 6 (27 kHz) would alias to 21 kHz.
static void testAliasing() {
	Controls c;
	Signal s = run(c, 48000, 4500.f);
	float a1 = amplitude(s.outA, 4500.f);
	CHECK(closeTo(amplitude(s.outA, 18000.f) / a1, 0.25f, 0.01f));  // partial 4 is there, at full level
	CHECK(amplitude(s.outA, 22500.f) / a1 < 1e-4f);  // partial 5 is not
	CHECK(amplitude(s.outA, 21000.f) / a1 < 1e-4f);  // partial 6 is not
	// The level does not fall because most partials are above 21 kHz.
	CHECK(peak(s.outA) > 3.f);
}

// The peak level stays near +-10 V for random settings (with the soft limit at the output).
static void testLevels() {
	std::srand(1);
	float worst = 0.f, quietest = 100.f;
	for (int t = 0; t < 40; ++t) {
		Controls c;
		c.partials = partialsFromKnob(std::rand() / (float) RAND_MAX);
		c.tilt = tiltFromKnob(std::rand() / (float) RAND_MAX);
		c.stretch = stretchFromKnob(2.f * std::rand() / (float) RAND_MAX - 1.f);
		c.notches = 256.f * std::rand() / (float) RAND_MAX;
		c.skew = std::rand() / (float) RAND_MAX;
		c.resonance = std::rand() / (float) RAND_MAX;
		c.split = std::rand() % 17 - 8;
		c.mult = std::rand() % 15 - 7;
		float hz = 30.f * std::pow(2.f, 7.f * std::rand() / (float) RAND_MAX);
		Signal s = run(c, 9600, hz);
		float p = std::max(peak(s.outA), peak(s.outB));
		worst = std::max(worst, softLimit(p));
		quietest = std::min(quietest, p);
	}
	CHECK(worst <= 10.f);
	CHECK(quietest > 1.f);
	CHECK(softLimit(5.f) == 5.f && softLimit(-30.f) < -9.9f && softLimit(30.f) <= 10.f);
}

// A sudden change of the controls does not make a click: the amplitudes move over one block.
static void testSmoothChange() {
	Engine e;
	float inc[1] = {F0 / RATE};
	Controls c;
	float last = 0.f, worstStep = 0.f, normalStep = 0.f;
	for (int i = 0; i < 4800; ++i) {
		if (i == 2400)
			c.partials = 1.f;  // 512 partials to 1 at once
		if (i % BLOCK == 0)
			e.beginBlock(c, RATE, inc[0], inc[0] * 0.5f, 1.f);
		float a, b;
		e.step(inc, 1, a, b);
		float d = std::fabs(a - last);
		if (i > 200 && i < 2400)
			normalStep = std::max(normalStep, d);
		if (i >= 2400 && i < 2400 + 2 * BLOCK)
			worstStep = std::max(worstStep, d);
		last = a;
	}
	// The sawtooth itself has a large jump each cycle, so compare with that.
	CHECK(worstStep <= normalStep * 1.05f);
}

// Detuned unison voices beat; resync puts all phases back to 0.
static void testVoicesAndResync() {
	Controls c;
	c.partials = 1.f;
	float detune[3] = {0.f, -0.5f, 0.5f};
	Signal s = run(c, 48000, F0, 3, detune);
	CHECK(amplitude(s.outA, F0 * std::pow(2.f, 0.5f / 12.f)) > 0.3f);
	CHECK(amplitude(s.outA, F0 * std::pow(2.f, -0.5f / 12.f)) > 0.3f);
	Engine e;
	float inc[3] = {0.01f, 0.011f, 0.009f};
	e.beginBlock(c, RATE, inc[0], inc[0] * 0.5f, 1.f);
	float a, b;
	for (int i = 0; i < 100; ++i)
		e.step(inc, 3, a, b);
	CHECK(e.rootPhase() > 0.f);
	e.resync();
	CHECK(e.rootPhase() == 0.f && e.phase[2][0] == 0.f);
}

// Through-zero FM: a negative frequency turns the phase backwards, with no error.
static void testThroughZero() {
	Engine e;
	Controls c;
	float inc[1] = {-0.01f};
	e.beginBlock(c, RATE, 0.01f, 0.f, 1.f);
	float a, b;
	for (int i = 0; i < 1000; ++i) {
		e.step(inc, 1, a, b);
		CHECK(std::isfinite(a));
	}
	CHECK(e.rootPhase() >= 0.f && e.rootPhase() < 1.f);
	CHECK(closeTo(e.rootPhase(), 0.f, 1e-3f) || closeTo(e.rootPhase(), 1.f, 1e-3f));  // 1000 x -0.01 = -10 cycles
}

static void testSquareOutput() {
	// No aliasing correction far from the edges, and a smooth step at the edges.
	CHECK(squareWave(0.25f, 0.01f) == 1.f);
	CHECK(squareWave(0.75f, 0.01f) == -1.f);
	CHECK(std::fabs(squareWave(0.001f, 0.01f)) < 1.f);
	CHECK(std::fabs(squareWave(0.501f, -0.01f)) < 1.f);
}

static void testDisplay() {
	Engine e;
	Controls c;
	float inc = 100.f / RATE;  // 100 Hz: band 3 (63-113 Hz)
	c.partials = 1.f;
	e.beginBlock(c, RATE, inc, inc * 0.5f, 1.f);
	int loudest = 0;
	for (int b = 1; b < BANDS; ++b)
		if (e.bandDb[b] > e.bandDb[loudest])
			loudest = b;
	CHECK(loudest == 2);
	CHECK(e.bandDb[5] < -100.f);
	// A sine of 2.45 x sqrt 2 V peak is about -3.2 dB re 5 V peak.
	CHECK(closeTo(e.bandDb[2], 20.f * std::log10(LEVEL * std::sqrt(2.f) / 5.f), 0.1f));
}

// Speed: 5 voices x 512 partials at 20 Hz (all partials below 21 kHz). Prints the share of one CPU core.
static void testSpeed() {
	Engine e;
	Controls c;
	c.tilt = 0.5f;
	float inc[MAX_VOICES];
	for (int v = 0; v < MAX_VOICES; ++v)
		inc[v] = 20.f * (1.f + 0.003f * v) / RATE;
	float sink = 0.f;
	int samples = 48000;
	auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < samples; ++i) {
		if (i % BLOCK == 0)
			e.beginBlock(c, RATE, inc[0], 0.f, 1.f / std::sqrt(5.f));
		float a, b;
		e.step(inc, MAX_VOICES, a, b);
		sink += a + b;
	}
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("speed: 1 s of 5 voices x 512 partials took %.1f ms (%.0f%% of one core) [%g]\n", seconds * 1000.0, seconds * 100.0, sink * 0.f);
	CHECK(e.end == MAX_PARTIALS);
}

int main() {
	testSine();
	testMappings();
	testSawtooth();
	testPartialCount();
	testTilt();
	testSquare();
	testSplit();
	testAliasing();
	testLevels();
	testSmoothChange();
	testVoicesAndResync();
	testThroughZero();
	testSquareOutput();
	testDisplay();
	testSpeed();
	if (failures) {
		std::printf("Fourier core: %d FAILED\n", failures);
		return 1;
	}
	std::printf("Fourier core: all tests passed\n");
	return 0;
}
