// Tests of the Growl engine. No Rack code is necessary.
// Run with: make test

#include "GrowlCore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace growl;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-4f) {
	return std::fabs(a - b) <= epsilon;
}

static const float RATE = 192000.f;  // 48 kHz with the 4x oversampling of the module

static Settings settings(int type, float amount = 0.f, float bias = 0.f, float mix = 1.f) {
	Settings s;
	s.type = type;
	s.amount = amount;
	s.bias = bias;
	s.mix = mix;
	return s;
}

// Result of a sine wave through one voice. The first half second is not measured.
struct Result {
	float peak = 0.f;
	float rms = 0.f;
	float mean = 0.f;
	bool finite = true;
};

static Result runSine(Voice& v, const Frame& f, float hz, float level, float seconds = 1.f) {
	Result r;
	int total = (int) (RATE * seconds);
	int skip = total / 2;
	double sum = 0., squares = 0.;
	for (int i = 0; i < total; ++i) {
		float in = level * std::sin(2.f * PI * hz * i / RATE);
		float out = v.process(in, f);
		if (!std::isfinite(out))
			r.finite = false;
		if (i >= skip) {
			r.peak = std::max(r.peak, std::fabs(out));
			sum += out;
			squares += (double) out * out;
		}
	}
	r.mean = (float) (sum / (total - skip));
	r.rms = (float) std::sqrt(squares / (total - skip));
	return r;
}

static void testCurveBasics() {
	Shards shards;
	shards.advance(0.3f, 1.f);
	for (int type = 0; type < SHAPER_COUNT; ++type) {
		for (int a = 0; a <= 10; ++a) {
			float amount = a / 10.f;
			// No signal in, no signal out.
			CHECK(closeTo(curve(type, 0.f, amount, &shards), 0.f, 1e-6f));
			for (int i = -1000; i <= 1000; ++i) {
				float u = i * 0.1f;
				float y = curve(type, u, amount, &shards);
				CHECK(std::isfinite(y));
				CHECK(std::fabs(y) <= 2.f);
			}
		}
	}
	// These curves do the same to the two halves of a wave.
	const int odd[] = {SOFT, CLIP, CRUSH, DIODE, POLY, FRACTAL, FOLD, NOISE};
	for (int type : odd)
		for (int a = 0; a <= 4; ++a)
			for (int i = 1; i <= 300; ++i) {
				float u = i * 0.013f;
				CHECK(closeTo(curve(type, -u, a / 4.f), -curve(type, u, a / 4.f), 1e-5f));
			}
}

static void testEachCurve() {
	// Soft sine: slope 1 at zero, flat from pi/2.
	CHECK(closeTo(curve(SOFT, 0.01f, 0.f), 0.01f, 1e-5f));
	CHECK(closeTo(curve(SOFT, 1.6f, 0.f), 1.f));
	CHECK(closeTo(curve(SOFT, 50.f, 0.f), 1.f));
	// Hard clip.
	CHECK(curve(CLIP, 0.7f, 0.f) == 0.7f);
	CHECK(curve(CLIP, 3.f, 0.f) == 1.f);
	CHECK(curve(CLIP, -3.f, 0.f) == -1.f);
	// Triangle fold.
	CHECK(closeTo(fold(0.5f), 0.5f) && closeTo(fold(1.f), 1.f) && closeTo(fold(1.5f), 0.5f));
	CHECK(closeTo(fold(2.f), 0.f) && closeTo(fold(3.f), -1.f) && closeTo(fold(4.f), 0.f));
	CHECK(closeTo(fold(-1.5f), -0.5f) && closeTo(fold(-3.f), 1.f));
	CHECK(closeTo(curve(FOLD, 2.5f, 0.f), -0.5f));
	// Diode: slope 1 at zero, then the level goes up slowly with no flat part.
	CHECK(closeTo(curve(DIODE, 0.001f, 0.f), 0.001f, 1e-6f));
	CHECK(curve(DIODE, 1.f, 0.f) < 0.6f);
	CHECK(curve(DIODE, 60.f, 0.f) > curve(DIODE, 30.f, 0.f));
	// Tube: slope 1 at zero. The top half clips at a lower level than the bottom half.
	CHECK(closeTo(curve(TUBE, 0.001f, 0.f), 0.001f, 1e-5f));
	CHECK(closeTo(curve(TUBE, 50.f, 0.f), 0.7247f, 1e-3f));
	CHECK(closeTo(curve(TUBE, -50.f, 0.f), -1.6128f, 1e-3f));
	// Rectifiers.
	CHECK(curve(HALF, -0.8f, 0.f) == 0.f);
	CHECK(closeTo(curve(HALF, 0.8f, 0.f), std::tanh(0.8f)));
	CHECK(closeTo(curve(FULL, -0.8f, 0.f), curve(FULL, 0.8f, 0.f)));
	CHECK(curve(FULL, -0.8f, 0.f) > 0.f);
	// Polynomial: at 0, 25, 50, 75, and 100 % the curve is the Chebyshev polynomial of order 1, 3, 5, 7, and 9.
	for (int i = -15; i <= 15; ++i) {
		float u = i * 0.1f;
		float v = clampValue(u, -1.f, 1.f);
		CHECK(closeTo(curve(POLY, u, 0.f), v, 1e-5f));
		CHECK(closeTo(curve(POLY, u, 0.25f), 3.f * v - 4.f * v * v * v, 1e-4f));
		CHECK(closeTo(curve(POLY, u, 0.5f), 16.f * std::pow(v, 5.f) - 20.f * v * v * v + 5.f * v, 1e-4f));
		CHECK(closeTo(curve(POLY, u, 1.f), std::sin(9.f * std::asin(v)), 1e-4f));
		// Between two orders: a mix of the two.
		CHECK(closeTo(curve(POLY, u, 0.125f), 0.5f * (curve(POLY, u, 0.f) + curve(POLY, u, 0.25f)), 1e-4f));
	}
	// A full-level sine wave in gives only that harmonic: at 50 %, harmonic 5.
	for (int i = 0; i < 200; ++i) {
		float angle = 2.f * PI * i / 200.f;
		CHECK(closeTo(curve(POLY, std::sin(angle), 0.5f), std::sin(5.f * angle), 2e-3f));
	}
	// Fractal: a straight line with a hard clip at 0 %.
	for (int i = -20; i <= 20; ++i)
		CHECK(closeTo(curve(FRACTAL, i * 0.1f, 0.f), clampValue(i * 0.1f, -1.f, 1.f), 1e-6f));
	// At 50 %, the large folds are almost at full height and the small folds are low.
	// At 100 %, the two sizes have the same height. Measured on the pieces of the formula.
	CHECK(closeTo(fractal(0.2f, 0.5f), 0.2f + 0.42f * fold(1.2f) + 0.08f * fold(6.f), 0.01f));
	CHECK(closeTo(fractal(0.04f, 1.f), 0.04f + 0.45f * fold(0.24f) + 0.45f * fold(1.2f), 1e-4f));
	// The folds stop at 6 V.
	float highest = 0.f;
	for (int i = -1000; i <= 1000; ++i)
		highest = std::max(highest, std::fabs(curve(FRACTAL, i * 0.001f, 1.f)));
	CHECK(highest == FRACTAL_LIMIT);
	// More AMOUNT gives more turns between up and down, and a longer line.
	int lastTurns = 0;
	float lastLength = 0.f;
	for (int a = 0; a <= 10; ++a) {
		int turns = 0;
		float length = 0.f, last = curve(FRACTAL, -1.5f, a / 10.f), lastStep = 0.f;
		for (int i = -2999; i <= 3000; ++i) {
			float y = curve(FRACTAL, i * 0.0005f, a / 10.f);
			float step = y - last;
			if (step * lastStep < 0.f)
				turns++;
			if (step != 0.f)
				lastStep = step;
			length += std::fabs(step);
			last = y;
		}
		CHECK(turns >= lastTurns);
		CHECK(length >= lastLength - 1e-3f);
		if (a == 0)
			CHECK(turns == 0 && closeTo(length, 2.f, 1e-3f));
		if (a == 5)
			CHECK(turns >= 12 && turns <= 24);
		if (a == 10)
			CHECK(turns >= 30 && length > 12.f);
		lastTurns = turns;
		lastLength = length;
	}
	// Louder than 5 V: flat.
	CHECK(curve(FRACTAL, 1.6f, 1.f) == 1.f && curve(FRACTAL, -1.6f, 0.5f) == -1.f);
}

static void testBitCrush() {
	// 0 %: 12 bits. No change that you can hear.
	for (int i = -100; i <= 100; ++i)
		CHECK(closeTo(curve(CRUSH, i * 0.01f, 0.f), i * 0.01f, 1e-3f));
	// More AMOUNT: fewer levels.
	int lastCount = 1 << 30;
	for (int a = 2; a <= 10; ++a) {
		std::set<float> levels;
		for (int i = -2000; i <= 2000; ++i)
			levels.insert(curve(CRUSH, i * 0.0005f, a / 10.f));
		CHECK((int) levels.size() <= lastCount);
		lastCount = (int) levels.size();
	}
	// At 50 %, you can see the steps on the display: 15 levels for each half of the wave.
	std::set<float> half;
	for (int i = 0; i <= 2000; ++i)
		half.insert(curve(CRUSH, i * 0.0005f, 0.5f));
	CHECK(half.size() >= 12 && half.size() <= 18);
	// 100 %: 1 bit. Only three levels are left.
	CHECK(lastCount == 3);
	CHECK(closeTo(curve(CRUSH, 0.9f, 1.f), 1.f) && curve(CRUSH, 0.1f, 1.f) == 0.f);
	// Louder than full level: a hard clip.
	CHECK(closeTo(curve(CRUSH, 7.f, 0.5f), 1.f, 1e-3f));
}

static void testAmountMakesMoreDistortion() {
	// A 2.5 V sine wave. With more AMOUNT, the output gets nearer to the clip level.
	const int types[] = {SOFT, CLIP, DIODE, TUBE};
	for (int type : types) {
		float last = 0.f;
		for (int a = 0; a <= 4; ++a) {
			Voice v;
			Result r = runSine(v, Frame(settings(type, a / 4.f), RATE), 220.f, 0.5f);
			CHECK(r.finite);
			CHECK(r.rms > last);
			last = r.rms;
		}
		CHECK(amountGain(type, 1.f) > 60.f && closeTo(amountGain(type, 0.f), 1.f));
	}
	// The rectifiers get less gain. They keep a signal at full AMOUNT.
	const int rectifiers[] = {HALF, FULL};
	for (int type : rectifiers) {
		CHECK(closeTo(amountGain(type, 0.f), 1.f) && closeTo(amountGain(type, 1.f), 7.94f, 0.01f));
		for (int a = 0; a <= 4; ++a) {
			Voice v;
			Result r = runSine(v, Frame(settings(type, a / 4.f), RATE), 220.f, 0.5f);
			CHECK(r.finite && r.rms > 0.1f);
		}
	}
	// Tri fold: more AMOUNT gives more folds, so the wave crosses zero more times.
	int crossings[2] = {0, 0};
	for (int k = 0; k < 2; ++k) {
		Voice v;
		Frame f(settings(FOLD, k == 0 ? 0.f : 1.f), RATE);
		float last = 0.f;
		for (int i = 0; i < (int) RATE; ++i) {
			float out = v.process(0.9f * std::sin(2.f * PI * 100.f * i / RATE), f);
			if (i > RATE / 2 && out * last < 0.f)
				crossings[k]++;
			last = out;
		}
	}
	CHECK(crossings[1] > 10 * crossings[0]);
}

static void testSilence() {
	// No signal in gives no signal out, with any curve, AMOUNT, and BIAS. NOISE and SHARDS included.
	for (int type = 0; type < SHAPER_COUNT; ++type)
		for (int a = 0; a <= 2; ++a)
			for (int b = -2; b <= 2; ++b) {
				Voice v;
				Settings s = settings(type, a / 2.f, b / 2.f);
				s.tone = 0.5f;
				s.compensate = true;
				Frame f(s, RATE);
				float peak = 0.f;
				for (int i = 0; i < 20000; ++i)
					peak = std::max(peak, std::fabs(v.process(0.f, f)));
				CHECK(peak == 0.f);
			}
}

static void testMix() {
	// MIX at 0 %: the output is the input, with no change.
	for (int type = 0; type < SHAPER_COUNT; ++type) {
		Voice v;
		Settings s = settings(type, 0.8f, 0.3f, 0.f);
		s.driveDb = 12.f;
		s.tone = -0.7f;
		Frame f(s, RATE);
		for (int i = 0; i < 5000; ++i) {
			float in = 0.9f * std::sin(0.01f * i);
			CHECK(v.process(in, f) == in);
		}
	}
	// MIX at 50 %: the middle between the input and the full effect.
	Voice wet, half;
	Frame fullFrame(settings(CLIP, 0.5f, 0.f, 1.f), RATE);
	Frame halfFrame(settings(CLIP, 0.5f, 0.f, 0.5f), RATE);
	for (int i = 0; i < 5000; ++i) {
		float in = 0.9f * std::sin(0.01f * i);
		CHECK(closeTo(half.process(in, halfFrame), 0.5f * (in + wet.process(in, fullFrame)), 1e-5f));
	}
}

static void testDrive() {
	// Quiet signal on the straight part of the hard clip: the output level follows DRIVE.
	const float db[] = {-24.f, -6.f, 0.f, 6.f, 24.f};
	for (float value : db) {
		Voice v;
		Settings s = settings(CLIP);
		s.driveDb = value;
		Result r = runSine(v, Frame(s, RATE), 440.f, 0.01f);
		CHECK(closeTo(r.peak, 0.01f * std::pow(10.f, value / 20.f), 0.01f * 0.01f * std::pow(10.f, value / 20.f) + 1e-6f));
	}
	// Out of range: the limits of the knob.
	Settings s = settings(CLIP);
	s.driveDb = 99.f;
	CHECK(closeTo(Frame(s, RATE).driveGain, dbToGain(DRIVE_MAX_DB), 1e-3f));
}

static float smallSignalGain(const Settings& s, float hz) {
	Voice v;
	Result r = runSine(v, Frame(s, RATE), hz, 0.001f, 2.f);
	return r.peak / 0.001f;
}

static void testTone() {
	// TONE at +100 %: highs +9 dB, lows -9 dB. At -100 %: the opposite. Measured far from the filter frequency.
	Settings s = settings(CLIP);
	s.tone = 1.f;
	s.toneHz = 2000.f;
	CHECK(closeTo(smallSignalGain(s, 30.f), dbToGain(-9.f), 0.02f));
	s.toneHz = 80.f;
	CHECK(closeTo(smallSignalGain(s, 15000.f), dbToGain(9.f), 0.05f));
	s.tone = -1.f;
	CHECK(closeTo(smallSignalGain(s, 15000.f), dbToGain(-9.f), 0.02f));
	s.toneHz = 2000.f;
	CHECK(closeTo(smallSignalGain(s, 30.f), dbToGain(9.f), 0.08f));
	// TONE at 0 %: no change at all.
	s.tone = 0.f;
	CHECK(closeTo(smallSignalGain(s, 30.f), 1.f, 0.02f));
	CHECK(closeTo(smallSignalGain(s, 15000.f), 1.f, 1e-3f));
	CHECK(!Frame(s, RATE).toneActive);

	// The HZ knob moves the point where the filter starts to work.
	s.tone = 1.f;
	s.toneHz = 80.f;
	float lowSetting = smallSignalGain(s, 400.f);
	s.toneHz = 2000.f;
	float highSetting = smallSignalGain(s, 400.f);
	CHECK(lowSetting > 1.5f * highSetting);
}

static void testToneCompensation() {
	// The mirrored filter is the exact inverse of the TONE filter: a quiet signal comes out with its level unchanged.
	const float tones[] = {-1.f, -0.4f, 0.6f, 1.f};
	const float notes[] = {100.f, 1000.f, 10000.f};
	for (float tone : tones)
		for (float hz : notes) {
			Settings s = settings(CLIP);
			s.tone = tone;
			s.toneHz = 500.f;
			s.compensate = true;
			CHECK(closeTo(smallSignalGain(s, hz), 1.f, 0.01f));
		}
	// With a loud signal, TONE still changes which part of the sound the shaper distorts.
	Settings s = settings(CLIP, 0.6f);
	s.compensate = true;
	s.toneHz = 500.f;
	s.tone = 1.f;
	Voice a, b;
	float highs = runSine(a, Frame(s, RATE), 60.f, 0.5f).rms;
	s.tone = -1.f;
	float lows = runSine(b, Frame(s, RATE), 60.f, 0.5f).rms;
	CHECK(std::fabs(highs - lows) > 0.05f);
}

static void testBias() {
	// BIAS at 0: a symmetric curve gives the same peak up and down.
	// BIAS above 0: the top of the wave clips first.
	Voice v;
	Frame f(settings(CLIP, 0.f, 0.25f), RATE);
	float top = 0.f, bottom = 0.f;
	for (int i = 0; i < (int) RATE; ++i) {
		float out = v.process(std::sin(2.f * PI * 200.f * i / RATE), f);
		if (i > RATE / 2) {
			top = std::max(top, out);
			bottom = std::min(bottom, out);
		}
	}
	CHECK(top - bottom < 1.6f);          // the wave is clipped on one side
	CHECK(top - bottom > 1.4f);
	// The DC blocker puts the wave around zero again.
	Voice v2;
	Result r = runSine(v2, f, 200.f, 1.f, 3.f);
	CHECK(std::fabs(r.mean) < 0.01f);

	// BIAS at the end of its range moves a 5 V signal fully into the flat part of the curve: no sound.
	const int flat[] = {SOFT, CLIP, CRUSH, POLY};
	for (int type : flat)
		for (int sign = -1; sign <= 1; sign += 2) {
			Voice quiet;
			Result q = runSine(quiet, Frame(settings(type, 0.5f, (float) sign), RATE), 200.f, 1.f);
			CHECK(q.peak < 1e-4f);
		}
	// A half-wave rectifier gives a DC level. The DC blocker removes it.
	Voice v3;
	Result h = runSine(v3, Frame(settings(HALF), RATE), 200.f, 1.f, 3.f);
	CHECK(std::fabs(h.mean) < 0.01f);
	CHECK(h.peak > 0.3f);
}

static Frame noisy50() {
	return Frame(settings(NOISE, 0.5f), RATE);
}

static void testNoise() {
	Frame clean(settings(NOISE, 0.f), RATE);
	Frame noisy(settings(NOISE, 0.6f), RATE);
	// The soft clip: slope 1 at zero, near 1 only for a very loud signal.
	CHECK(closeTo(softClip(0.001f), 0.001f, 1e-5f) && closeTo(softClip(1.f), 0.5f) && softClip(99.f) > 0.98f && softClip(99.f) < 1.f);
	// AMOUNT at 0: a soft clip with no noise.
	Voice v;
	for (int i = 0; i < 2000; ++i) {
		float in = 0.3f * std::sin(0.02f * i);
		CHECK(closeTo(v.process(in, clean), softClip(in), 0.02f));
	}
	// Two voices have different noise. The same voice gives the same noise after a reset.
	Voice a, b, c;
	a.reset(0);
	b.reset(1);
	c.reset(0);
	int different = 0;
	for (int i = 0; i < 2000; ++i) {
		float in = 0.3f * std::sin(0.02f * i);
		float outA = a.process(in, noisy);
		if (outA != b.process(in, noisy))
			different++;
		CHECK(outA == c.process(in, noisy));
	}
	CHECK(different > 1900);
	// The noise is a small part of the sound: at 50 %, less than a quarter of the level of the signal.
	Voice quiet, plain;
	Settings noNoise = settings(NOISE, 0.5f);
	double noisePower = 0., signalPower = 0.;
	for (int i = 0; i < 20000; ++i) {
		float in = std::sin(0.02f * i);
		float with = quiet.process(in, noisy50());
		float without = curve(NOISE, Frame(noNoise, RATE).gain * in, 0.5f);
		(void) plain;
		if (i > 10000) {
			noisePower += (with - without) * (with - without);
			signalPower += without * without;
		}
	}
	CHECK(noisePower > 0.002 * signalPower);
	CHECK(noisePower < 0.05 * signalPower);
	// When the signal stops, the noise stops.
	float peak = 0.f;
	for (int i = 0; i < (int) RATE; ++i) {
		float out = a.process(0.f, noisy);
		if (i > RATE / 2)
			peak = std::max(peak, std::fabs(out));
	}
	CHECK(peak < 1e-3f);
}

static void testShards() {
	// AMOUNT at 0: all slopes are 1, so the curve is a hard clip that does not move.
	Shards still;
	still.advance(1.234f, 0.f);
	for (int i = -30; i <= 30; ++i)
		CHECK(closeTo(still.eval(i * 0.1f), clampValue(i * 0.1f, -1.f, 1.f), 1e-5f));

	// AMOUNT at 100 %: the curve changes with time, goes through zero, and stays between -1 and +1.
	Shards moving;
	float before[41], change = 0.f, largestJump = 0.f;
	int jumps = 0, samples = 0;
	for (int i = 0; i <= 40; ++i)
		before[i] = moving.eval(i * 0.05f - 1.f);
	for (int step = 0; step < 100; ++step) {
		moving.advance(0.01f, 1.f);
		CHECK(moving.eval(0.f) == 0.f);
		float last = moving.eval(-1.5f);
		for (int i = -1499; i <= 1500; ++i) {
			float y = moving.eval(i * 0.001f);
			CHECK(std::fabs(y) <= 1.f);
			// In a piece, the line is straight: the largest slope is 4. A larger step is a jump between two pieces.
			if (std::fabs(y - last) > 0.0041f) {
				jumps++;
				largestJump = std::max(largestJump, std::fabs(y - last));
			}
			last = y;
		}
		samples++;
		// The slope of a piece stays between -2 and 4.
		for (int i = 0; i < SHARD_SEGMENTS; ++i)
			CHECK(moving.slope[i] >= -2.f && moving.slope[i] <= 4.f);
	}
	for (int i = 0; i <= 40; ++i)
		change = std::max(change, std::fabs(moving.eval(i * 0.05f - 1.f) - before[i]));
	CHECK(change > 0.1f);
	// There are jumps (the curve is broken), but only at the 8 places where two pieces meet
	// and at the 2 places where the last pieces meet the flat parts.
	CHECK(jumps > samples && jumps <= 10 * samples);
	CHECK(largestJump > 0.1f && largestJump < 0.68f);
	// Louder than 5 V: flat.
	CHECK(moving.eval(1.2f) == 1.f && moving.eval(-7.f) == -1.f);
	// A quiet signal with no BIAS stays in the middle piece, so it gets no jump.
	for (int i = -100; i <= 100; ++i)
		CHECK(closeTo(moving.eval(i * 0.001f), moving.slope[SHARD_SEGMENTS / 2] * i * 0.001f, 1e-6f));
	// AMOUNT at 50 %: the pieces move half as far.
	Shards half;
	for (int step = 0; step < 100; ++step) {
		half.advance(0.01f, 0.5f);
		for (int i = 0; i < SHARD_SEGMENTS; ++i)
			CHECK(half.slope[i] >= -0.5f && half.slope[i] <= 2.5f);
	}

	// Two voices have different curves.
	Voice a, b;
	a.reset(0);
	b.reset(1);
	Frame f(settings(SHARDS, 1.f), RATE);
	int different = 0;
	for (int i = 0; i < 5000; ++i) {
		float in = 0.05f * std::sin(0.01f * i);
		if (std::fabs(a.process(in, f) - b.process(in, f)) > 1e-3f)
			different++;
	}
	CHECK(different > 2500);
}

static void testLimitsAndBadNumbers() {
	const float bad[] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f};
	for (int type = 0; type < SHAPER_COUNT; ++type)
		for (int k = 0; k < 4; ++k) {
			Settings s = settings(type, 1.f, k < 2 ? 1.f : -1.f);
			s.driveDb = 24.f;
			s.tone = k % 2 == 0 ? 1.f : -1.f;
			s.compensate = true;
			Frame f(s, RATE);
			Voice v;
			for (int i = 0; i < 20000; ++i) {
				// A loud square wave, with a bad number now and then.
				float in = (i / 97) % 2 == 0 ? 10.f : -10.f;
				if (i % 1000 == 500)
					in = bad[(i / 1000) % 5];
				float out = v.process(in, f);
				CHECK(std::isfinite(out));
				CHECK(std::fabs(out) <= OUTPUT_LIMIT);
			}
			// After that, the voice is silent again when the signal stops.
			float last = 1.f;
			for (int i = 0; i < (int) (2.f * RATE); ++i)
				last = v.process(0.f, f);
			CHECK(std::fabs(last) < 1e-3f);
		}
	// Bad settings: the engine uses a safe value.
	Settings s;
	s.type = 99;
	s.driveDb = NAN;
	s.tone = INFINITY;
	s.toneHz = -5.f;
	s.amount = NAN;
	s.bias = -INFINITY;
	s.mix = NAN;
	Frame f(s, 0.f);
	Voice v;
	for (int i = 0; i < 1000; ++i)
		CHECK(std::isfinite(v.process(std::sin(0.1f * i), f)));
	CHECK(f.type == SHAPER_COUNT - 1);
}

static void testCompressor() {
	// Zero compressor: identical to off, zero GR.
	{
		Settings s = settings(CLIP, 0.f);
		s.compress = 0.f;
		Frame f(s, RATE);
		Voice v;
		Result r = runSine(v, f, 220.f, 0.5f, 0.5f);
		CHECK(closeTo(r.rms, 0.5f / std::sqrt(2.f), 0.005f));
		CHECK(closeTo(v.compGrDb, 0.f, 1e-5f));
	}
	// Turning COMP up compresses dynamic range and adds auto-makeup punch.
	{
		Settings sOff = settings(DIODE, 0.4f);
		sOff.compress = 0.f;
		Settings sOn = settings(DIODE, 0.4f);
		sOn.compress = 0.7f;
		Frame fOff(sOff, RATE), fOn(sOn, RATE);

		Voice vQuietOff, vLoudOff, vQuietOn, vLoudOn;
		Result qOff = runSine(vQuietOff, fOff, 220.f, 0.15f, 0.5f);
		Result lOff = runSine(vLoudOff, fOff, 220.f, 1.0f, 0.5f);
		Result qOn = runSine(vQuietOn, fOn, 220.f, 0.15f, 0.5f);
		Result lOn = runSine(vLoudOn, fOn, 220.f, 1.0f, 0.5f);

		// Auto-makeup brings up the quiet Diode output; loud signal gets gain reduction.
		CHECK(qOn.rms > qOff.rms * 1.4f);
		CHECK(vLoudOn.compGrDb < -5.f);
		// Dynamic range ratio (loud / quiet) is significantly tighter with COMP on.
		CHECK((lOn.rms / qOn.rms) < (lOff.rms / qOff.rms) * 0.7f);
	}
	// Silence stays silent even at COMP = 100%, and MIX = 0% stays dry.
	{
		Settings s = settings(SOFT, 0.5f, 0.f, 1.f);
		s.compress = 1.f;
		Frame f(s, RATE);
		Voice v;
		for (int i = 0; i < 4000; ++i)
			CHECK(v.process(0.f, f) == 0.f);

		s.mix = 0.f;
		Frame fDry(s, RATE);
		Voice vDry;
		Result rDry = runSine(vDry, fDry, 220.f, 0.4f, 0.3f);
		CHECK(closeTo(rDry.rms, 0.4f / std::sqrt(2.f), 0.005f));
	}
}

static void testSettingsCompare() {
	Settings a, b;
	CHECK(a == b);
	b.bias = 0.1f;
	CHECK(!(a == b));
	b = a;
	b.compress = 0.5f;
	CHECK(!(a == b));
}

int main() {
	testCurveBasics();
	testEachCurve();
	testBitCrush();
	testAmountMakesMoreDistortion();
	testSilence();
	testMix();
	testDrive();
	testTone();
	testToneCompensation();
	testBias();
	testNoise();
	testShards();
	testLimitsAndBadNumbers();
	testCompressor();
	testSettingsCompare();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Growl engine tests passed\n");
	return 0;
}
