#pragma once

#include "FourierCore.hpp"
#include "HoskingCore.hpp"

namespace fourier2 {

constexpr int bands = 16;
// First partial in each drawbar. Give the low harmonics individual controls.
constexpr int first[bands + 1] = {1,2,3,4,5,6,7,8,9,13,19,29,45,73,121,225,513};

enum Model { STRING, BAR, SKIN };

// Musical approximations. The bar has roughly quadratic spacing. The skin
// starts with a set of close modes and becomes denser at high frequencies.
inline float ratio(int k, int model, float stretch) {
	if (model == STRING)
		return fourier::tensionRatio(k, stretch);
	if (k == 1) return 1.f;
	const float modes[] = {1.f, 1.59f, 2.14f, 2.30f, 2.65f, 2.92f, 3.16f, 3.50f};
	float r = model == BAR ? (k + 0.5f) * (k + 0.5f) / 2.25f
	                       : k <= 8 ? modes[k-1] : std::sqrt(12.25f + 1.6f * (k - 8));
	return 1.f + (r - 1.f) * (1.f + 0.45f * stretch);
}

// Short, causal version of Hosking's fractional filter. Interpolate between
// consecutive draws so that the band levels do not jump at the clock edge.
struct Motion {
	hosking::Series weights = hosking::filterWeights(0.42, 0.35);
	float from[bands]{}, to[bands]{};
	int seed = -1;
	uint64_t tick = 0;
	double phase = 0.;

	void advance(int newSeed, float seconds, bool restart) {
		if (restart || newSeed != seed) {
			seed = newSeed;
			tick = 0;
			phase = 1.;
			std::fill_n(to, bands, 0.5f);
		}
		if (phase >= 1.) {
			phase -= 1.;
			for (int b = 0; b < bands; ++b) {
				from[b] = to[b];
				double sum = 0.;
				for (int j = 0; j < 16; ++j)
					sum += weights[j] * (hosking::randomUnit(seed, tick + 16 - j, b) - 0.5);
				to[b] = 0.5f + 0.5f * std::tanh(2.5 * sum);
			}
			++tick;
		}
		phase += seconds / 0.65;
	}

	float gain(int b, float depth) const {
		float t = std::min(float(phase), 1.f);
		t *= t * (3.f - 2.f * t);
		return 1.f - depth * (from[b] + t * (to[b] - from[b]));
	}
};

// Reuse Fourier's phase bank, Nyquist fade and vectorized sample loop.
// Normalize the source BEFORE applying the drawbars and the decay. Otherwise
// automatic gain would undo a fade or bring a muted band back up.
struct Bank : fourier::Engine {
	float energy[bands]{};
	float fundamental = 0.f, fundStep = 0.f;

	// A quiet bank starts at a zero crossing with the full transient. An
	// overlapping strike keeps its phases and ramps from its current level.
	void startStrike() {
		resync();
		for (int n = 0; n < end; ++n) {
			ampOdd[n] += stepOdd[n] * fourier::BLOCK;
			ampEven[n] += stepEven[n] * fourier::BLOCK;
			stepOdd[n] = stepEven[n] = 0.f;
		}
		fundamental = 1.f;
		fundStep = 0.f;
	}

	void prepare(const fourier::Controls& c, float sampleRate, float rootInc, float lowInc,
	             float norm, int model, const float* levels, float age, float damping) {
		using namespace fourier;
		cut = cutoff(sampleRate);
		fadeScale = 1.f / (0.06f * cut);
		int count = int(std::ceil(c.partials));
		float factor = factorRatio(c.factor);
		float peaks[2]{}, power[2]{};
		int wanted = 1;
		for (int n = 0; n < count; ++n) {
			int k = n + 1;
			float r = fourier2::ratio(k, model, c.tension);
			if (factorApplies(k, c.bankLength)) r *= factor;
			ratio[n] = r;
			shape[n] = 0.f;
			if (std::fabs(r) * lowInc >= cut) continue;
			wanted = k;
			float a = std::min(c.partials - n, 1.f) * std::pow(float(k), -c.tilt)
			        * combGain(k, c.density, c.warp, c.peaking);
			shape[n] = a;
			float heard = a * gate(r * rootInc);
			Route route = bankRoute(k, c.bankLength);
			for (int out = 0; out < 2; ++out) {
				if (route == (out ? ODD : EVEN)) continue;
				peaks[out] += heard;
				power[out] += heard * heard;
			}
		}
		float gain[2];
		for (int i = 0; i < 2; ++i)
			gain[i] = LEVEL * norm / std::max(0.7071f, std::max(std::sqrt(0.5f * power[i]), peaks[i] / CREST));

		int nextEnd = std::max(wanted, wantedEnd);
		for (int n = end; n < nextEnd; ++n) {
			ampOdd[n] = ampEven[n] = 0.f;
			for (int v = 0; v < MAX_VOICES; ++v) {
				float p = ratio[n] * phase[v][0];
				phase[v][n] = p - std::floor(p);
			}
		}
		end = nextEnd;
		wantedEnd = wanted;
		std::fill_n(energy, bands, 0.f);
		// Age is elapsed time in units of DECAY. At age 1 the root is -60 dB.
		for (int n = 0, b = 0; n < end; ++n) {
			if (n + 1 == first[b+1]) ++b;
			float rate = 1.f + damping * (std::sqrt(float(n + 1)) - 1.f);
			float env = age <= 0.f ? 1.f : age * rate >= 2.f ? 0.f : std::exp(-6.907755f * age * rate);
			if (n == 0) fundStep = (env - fundamental) / BLOCK;
			float a = n < wanted ? shape[n] * levels[b] * env : 0.f;
			Route route = bankRoute(n + 1, c.bankLength);
			float left = route == EVEN ? 0.f : gain[0] * a;
			float right = route == ODD ? 0.f : gain[1] * a;
			stepOdd[n] = (left - ampOdd[n]) / BLOCK;
			stepEven[n] = (right - ampEven[n]) / BLOCK;
			float level = std::max(left, right) * gate(ratio[n] * rootInc);
			energy[b] += level * level;
		}
	}
};

} // namespace fourier2
