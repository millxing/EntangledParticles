#pragma once
#include <cmath>
#include <vector>

// Engine of Haas: one delay line for each voice. No Rack code, so tests/test_haas_core.cpp can use it.
//
// The left output is the input. The right output is the input after a delay of 0 to 50 ms.
// The delay time goes through a smoothing filter (HAAS_SMOOTH_SECONDS), so a fast change of the knob
// or a step in the CV makes a short pitch glide, not a click.
// The read position between two samples uses 4-point (Catmull-Rom) interpolation, so a delay that is
// not a whole number of samples does not make the right side duller than the left side.

namespace haas {

static const float MAX_MS = 50.f;
static const float DEFAULT_MS = 20.f;
static const float SMOOTH_SECONDS = 0.01f;

static inline float clampValue(float v, float low, float high) {
	return v < low ? low : (v > high ? high : v);
}

static inline float finiteOr(float v, float fallback) {
	return std::isfinite(v) ? v : fallback;
}

// Delay time in ms: knob (ms) + CV (V) x depth (0 to 1). 10 V moves the delay through the full
// range of the knob (50 ms), so 1 V = 5 ms.
static inline float delayMs(float knobMs, float cvVolts, float depth) {
	return clampValue(knobMs + finiteOr(cvVolts, 0.f) * depth * (MAX_MS / 10.f), 0.f, MAX_MS);
}

struct DelayLine {
	std::vector<float> buffer;
	int mask = 0;
	int write = 0;
	float delay = 0.f;      // smoothed delay time in samples
	bool started = false;   // false: the next process() jumps to the target delay (no glide)

	// Makes the buffer long enough for `maxSamples` of delay, and clears it.
	void resize(float maxSamples) {
		int needed = (int) std::ceil(maxSamples) + 4;
		int length = 16;
		while (length < needed)
			length *= 2;
		buffer.assign(length, 0.f);
		mask = length - 1;
		reset();
	}

	void reset() {
		for (float& v : buffer)
			v = 0.f;
		write = 0;
		delay = 0.f;
		started = false;
	}

	// Longest delay (in samples) that the buffer can give.
	float capacity() const {
		return buffer.empty() ? 0.f : (float) (buffer.size() - 4);
	}

	// The sample `age` samples ago. Age 0 is the sample that process() wrote last.
	float at(int age) const {
		return buffer[(write - age) & mask];
	}

	// Writes `in`, then gives the sample `targetSamples` ago. `smoothing` is the one-pole coefficient
	// of the delay time (0 = no smoothing).
	float process(float in, float targetSamples, float smoothing) {
		if (buffer.empty())
			return in;
		targetSamples = clampValue(targetSamples, 0.f, capacity());
		if (!started) {
			delay = targetSamples;
			started = true;
		}
		else {
			delay = targetSamples + smoothing * (delay - targetSamples);
		}
		write = (write + 1) & mask;
		buffer[write] = in;

		int whole = (int) delay;
		float f = delay - whole;
		// x0 is `whole` samples ago, x1 one sample older. xm1 is one sample newer than x0 (with a delay
		// under one sample there is no newer sample, so x0 is used again).
		float xm1 = at(whole > 0 ? whole - 1 : 0);
		float x0 = at(whole);
		float x1 = at(whole + 1);
		float x2 = at(whole + 2);
		// Catmull-Rom from x0 (f = 0) to x1 (f = 1).
		float c1 = 0.5f * (x1 - xm1);
		float c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
		float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
		return ((c3 * f + c2) * f + c1) * f + x0;
	}
};

// Level match for the copies of a mono input. The copies have different delays, so they partly cancel when a
// mixer adds them, and the sum is quieter than the input. How much quieter depends on the sound and the delays, and
// it is different for L and R.
// For each side, this compares two powers of the same output samples:
// - the power of the sum of the copies, (sum of y)^2: what a mixer that adds the channels gives;
// - N x (sum of y^2): the power that the sum would have if all copies were in phase. Each copy is 1/N of the input,
//   so this is the level of the input, at the same moment as the copies.
// The gain is the square root of their ratio. The two powers come from the same samples, so a new note does not
// make a false boost, and the measurement can be fast (LEVEL_SECONDS). A gain is at least 1 and at most `maxGain`
// (sqrt(N): all copies fully out of phase), and it changes in about GAIN_SECONDS.
static const float LEVEL_SECONDS = 0.03f;
static const float GAIN_SECONDS = 0.015f;

struct LevelMatch {
	float sumPower[2] = {0.f, 0.f};  // L, R
	float refPower[2] = {0.f, 0.f};
	float gain[2] = {1.f, 1.f};

	void reset() {
		for (int side = 0; side < 2; ++side) {
			sumPower[side] = 0.f;
			refPower[side] = 0.f;
			gain[side] = 1.f;
		}
	}

	// For each side (0 = L, 1 = R): `sums` = the sum of the copies, `squares` = the sum of the squares of the copies.
	// `count` = number of copies. `levelCoef` and `gainCoef`: one-pole coefficients (see smoothingFor()) for
	// LEVEL_SECONDS and GAIN_SECONDS. After the call, gain[0] and gain[1] are the gains for L and R.
	void process(const float* sums, const float* squares, int count, float levelCoef, float gainCoef, float maxGain) {
		for (int side = 0; side < 2; ++side) {
			sumPower[side] += (1.f - levelCoef) * (sums[side] * sums[side] - sumPower[side]);
			refPower[side] += (1.f - levelCoef) * (count * squares[side] - refPower[side]);
			float target = gain[side];
			// With no signal (below about 1 mV), keep the gain as it is.
			if (refPower[side] > 1e-6f && sumPower[side] > 1e-12f)
				target = clampValue(std::sqrt(refPower[side] / sumPower[side]), 1.f, maxGain);
			gain[side] = target + gainCoef * (gain[side] - target);
		}
	}
};

// One-pole coefficient for the smoothing of the delay time.
static inline float smoothingFor(float sampleRate, float seconds = SMOOTH_SECONDS) {
	return std::exp(-1.f / (seconds * sampleRate));
}

}  // namespace haas
