#pragma once
// Fourier engine: additive oscillator with up to 512 sine partials per voice and up to 5 voices.
// This file has no Rack code, so the tests can use it alone (make test).
//
// The design comes from the published description of a hardware harmonic-cluster oscillator:
//   amplitude of partial k = k^-TILT x comb(k), for k = 1 .. PARTIALS
//   frequency of partial k = f0 x tension(k) x factor (bank)
// All the formulas below are our own.

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fourier {

static const int MAX_PARTIALS = 512;
static const int MAX_VOICES = 5;
static const int BLOCK = 32;      // samples between two updates of the controls
static const int BANDS = 12;      // bands of the spectrum display
static const float C4 = 261.6256f;
static const float MIN_HZ = 0.5f;
static const float MAX_HZ = 21000.f;
static const float LEVEL = 2.45f;  // output scale: a full sawtooth is about +-5 V
static const float CREST = 8.f;    // limit for the level of very bright spectra (see Engine::beginBlock)

// Lower edges (Hz) of display bands 2 to 12. Band 1 is below 35 Hz. Each band is about 0.8 octave.
static const float BAND_EDGES[BANDS - 1] = {35.f, 63.f, 113.f, 204.f, 367.f, 661.f, 1190.f, 2140.f, 3850.f, 6940.f, 12500.f};

inline float clampf(float x, float lo, float hi) {
	return std::min(std::max(x, lo), hi);
}

// sin(2 pi x) for any x. Error is less than 4e-6 (about -108 dB).
// Written without branches, so the compiler can use SIMD in the loops of Engine::step.
inline float sin2pi(float x) {
	float t = x - std::floor(x + 0.5f);            // -0.5 .. 0.5
	float a = std::fabs(t);
	float folded = a > 0.25f ? 0.5f - a : a;      // 0 .. 0.25, same sine value as a
	float y = folded * 6.28318531f;               // 0 .. pi/2
	float y2 = y * y;
	float s = y * (1.f + y2 * (-1.f / 6.f + y2 * (1.f / 120.f + y2 * (-1.f / 5040.f + y2 * (1.f / 362880.f)))));
	return t < 0.f ? -s : s;
}

// ---------------------------------------------------------------------------
// Knob and CV values to engine values
// ---------------------------------------------------------------------------

// PARTIALS knob (0..1) to number of partials (1..512). Exponential, so each part of the travel has the same musical effect.
inline float partialsFromKnob(float v) {
	return std::pow(512.f, clampf(v, 0.f, 1.f));
}

// TILT knob (0..1) to exponent gamma of k^-gamma: 3 (dull) .. 1 at the centre (sawtooth) .. 0 (flat, bright).
inline float tiltFromKnob(float v) {
	v = clampf(v, 0.f, 1.f);
	return v < 0.5f ? 3.f - 4.f * v : 2.f * (1.f - v);
}

// TENSION knob (-1..1). A small dead zone at the centre makes it easy to set exact harmonics.
static const float TENSION_DEAD_ZONE = 0.04f;
inline float tensionFromKnob(float v) {
	v = clampf(v, -1.f, 1.f);
	float a = std::fabs(v);
	if (a <= TENSION_DEAD_ZONE)
		return 0.f;
	float u = (a - TENSION_DEAD_ZONE) / (1.f - TENSION_DEAD_ZONE);
	return v < 0.f ? -u : u;
}

// SPREAD (0..1) to the largest detune of the unison voices, in semitones (0 .. 12).
// Cubic: the first part of the travel gives slow beating, the end gives intervals.
inline float detuneFromSpread(float v) {
	v = clampf(v, 0.f, 1.f);
	return 12.f * v * v * v;
}

// Detune (semitones) of voice i (0 = root) when `voices` voices play and the largest detune is d.
// Voices 2 and 4 go down, voices 3 and 5 go up. With 5 voices, voices 2 and 3 get half the detune.
inline float voiceDetune(int i, int voices, float d) {
	if (i <= 0 || voices < 2)
		return 0.f;
	int pairs = voices / 2;                 // 1 for 2 or 3 voices, 2 for 4 or 5 voices
	int pair = (i + 1) / 2;                 // 1 for voices 2 and 3, 2 for voices 4 and 5
	float amount = d * (float) pair / (float) pairs;
	return (i % 2 == 1) ? -amount : amount;
}

// HARMONIC FACTOR step (-7..7) to frequency multiplier: 1/8 .. 1/2, 1, 2 .. 8.
inline float factorRatio(int step) {
	if (step > 0)
		return (float) (step + 1);
	if (step < 0)
		return 1.f / (float) (1 - step);
	return 1.f;
}

// Frequency of partial k (1-based) as a multiple of the fundamental, with TENSION u (-1..1).
// u = 0: k (harmonic series).
// u > 0: k x sqrt(1 + B (k^2 - 1)), the partials spread apart (a stiff string, metallic).
// u < 0: k x (1 - C (k - 1)), the partials come nearer; with much negative tension the series
//        turns back, goes below the fundamental and past zero (the sine then turns the other way).
// Partial 1 is always 1.
inline float tensionRatio(int k, float u) {
	float kf = (float) k;
	if (u > 0.f) {
		float b = 0.05f * u * u * u;
		return kf * std::sqrt(1.f + b * (kf * kf - 1.f));
	}
	if (u < 0.f) {
		float c = -0.02f * u * u * u;  // u < 0, so c > 0
		return kf * (1.f - c * (kf - 1.f));
	}
	return kf;
}

// Comb response for partial k (1-based). density = number of notches (0..256) over the 512 partials,
// warp (0..1) puts the notches nearer together at the bottom, peaking (0..1) goes from narrow notches
// to wide notches with narrow peaks. Partial 1 is always on a peak.
// With density 256 and no warp, every even partial is removed (a sawtooth becomes a square wave).
inline float combGain(int k, float density, float warp, float peaking) {
	if (density <= 0.f || k <= 1)
		return 1.f;
	float x = (float) (k - 1) / (float) (MAX_PARTIALS - 1);    // 0..1
	float q = 1.f - 0.8f * clampf(warp, 0.f, 1.f);             // 1 (linear) .. 0.2 (dense at the bottom)
	float xw = q < 1.f ? std::pow(x, q) : x;
	float theta = 3.14159265f * density / (float) MAX_PARTIALS * (float) (MAX_PARTIALS - 1) * xw;
	float c = std::fabs(std::cos(theta));
	float power = std::exp2(8.f * clampf(peaking, 0.f, 1.f) - 4.f);  // 1/16 .. 16, 1 at the centre
	return std::pow(c, power);
}

// Output (bank) of partial k (1-based) for BANK LENGTH `length` (-8..8).
// 0: both outputs. Else partials from 2 up go in groups of |length|: groups 1, 3, 5 ... go to EVEN,
// groups 2, 4, 6 ... go to ODD. The fundamental is always on both outputs.
enum Route { BOTH = 0, ODD = 1, EVEN = 2 };
inline Route bankRoute(int k, int length) {
	if (k <= 1 || length == 0)
		return BOTH;
	int group = (k - 2) / std::abs(length);
	return group % 2 == 0 ? EVEN : ODD;
}

// True if HARMONIC FACTOR changes the frequency of partial k. Positive BANK LENGTH: the EVEN bank,
// negative: the ODD bank, 0: all partials. Never the fundamental.
inline bool factorApplies(int k, int length) {
	if (k <= 1)
		return false;
	if (length == 0)
		return true;
	Route r = bankRoute(k, length);
	return length > 0 ? r == EVEN : r == ODD;
}

// Spectrum settings for one block (values after the knob mappings above).
struct Controls {
	float partials = 512.f;  // 1..512, a fraction fades the last partial in
	float tilt = 1.f;        // gamma, 0..3
	float tension = 0.f;     // -1..1
	float density = 0.f;     // 0..256 notches
	float warp = 0.f;        // 0..1
	float peaking = 0.5f;    // 0..1
	int bankLength = 0;      // -8..8
	int factor = 0;          // -7..7
};

// ---------------------------------------------------------------------------
// Engine
// ---------------------------------------------------------------------------

struct Engine {
	// Per partial (index n = partial k - 1).
	float ratio[MAX_PARTIALS];      // frequency / fundamental (can be negative with much negative tension)
	float ampOdd[MAX_PARTIALS];     // amplitude now, in volts, at the ODD output
	float ampEven[MAX_PARTIALS];
	float stepOdd[MAX_PARTIALS];    // change for each sample, so the amplitudes move smoothly in a block
	float stepEven[MAX_PARTIALS];
	float shape[MAX_PARTIALS];      // scratch: amplitude before routing
	float phase[MAX_VOICES][MAX_PARTIALS];
	int end = 0;                    // partials 0 .. end-1 are calculated in this block
	int wantedEnd = 0;              // partials that can be heard with the targets of this block
	float cut = 0.4375f;            // highest frequency / sample rate
	float fadeScale = 1.f;          // slope of the fade below `cut`
	float bandDb[BANDS];            // spectrum display, dB re 5 V peak (root voice, no FM)

	Engine() {
		reset();
	}

	void reset() {
		for (int n = 0; n < MAX_PARTIALS; ++n) {
			ratio[n] = (float) (n + 1);
			ampOdd[n] = ampEven[n] = 0.f;
			stepOdd[n] = stepEven[n] = 0.f;
		}
		std::memset(phase, 0, sizeof(phase));
		end = wantedEnd = 0;
		for (int b = 0; b < BANDS; ++b)
			bandDb[b] = -120.f;
	}

	// All sines of all voices start again at phase 0 (the waveform is as when the module starts).
	void resync() {
		std::memset(phase, 0, sizeof(phase));
	}

	// Highest frequency that the engine makes: 21 kHz, or a little below Nyquist at low sample rates.
	static float cutoff(float sampleRate) {
		return std::min(MAX_HZ / sampleRate, 0.46f);
	}

	// Gain of a partial at normalized frequency |f| (cycles per sample): 1 below the fade, 0 above `cut`.
	inline float gate(float f) const {
		return clampf((cut - std::fabs(f)) * fadeScale, 0.f, 1.f);
	}

	// Call at the start of each block (every BLOCK samples).
	// rootInc: frequency of the root voice / sample rate, without FM (for the level and the display).
	// lowInc:  the lowest frequency / sample rate that any voice can have in this block. Partials that
	//          are above `cut` even at this frequency are not calculated. 0 = calculate all partials.
	// voiceNorm: 1/voices for voices in unison, 1/sqrt(voices) for detuned voices.
	void beginBlock(const Controls& c, float sampleRate, float rootInc, float lowInc, float voiceNorm) {
		cut = cutoff(sampleRate);
		fadeScale = 1.f / (0.06f * cut);
		float partials = clampf(c.partials, 1.f, (float) MAX_PARTIALS);
		int count = std::min((int) std::ceil(partials), MAX_PARTIALS);
		float fr = factorRatio(c.factor);
		float rootAbs = std::fabs(rootInc);
		lowInc = std::fabs(lowInc);

		// Frequencies and amplitudes before routing.
		float sumOdd = 0.f, sumEven = 0.f, sum2Odd = 0.f, sum2Even = 0.f;
		int newWanted = 1;
		for (int n = 0; n < count; ++n) {
			int k = n + 1;
			float r = tensionRatio(k, c.tension);
			if (factorApplies(k, c.bankLength))
				r *= fr;
			ratio[n] = r;
			float weight = clampf(partials - (float) n, 0.f, 1.f);
			float a = weight * std::pow((float) k, -c.tilt) * combGain(k, c.density, c.warp, c.peaking);
			shape[n] = a;
			if (a > 0.f && (lowInc <= 0.f || std::fabs(r) * lowInc < cut))
				newWanted = k;
			// The level is set from the partials that can be heard now.
			float heard = a * gate(r * rootAbs);
			Route route = bankRoute(k, c.bankLength);
			if (route != EVEN) {
				sumOdd += heard;
				sum2Odd += heard * heard;
			}
			if (route != ODD) {
				sumEven += heard;
				sum2Even += heard * heard;
			}
		}
		for (int n = count; n < MAX_PARTIALS; ++n)
			shape[n] = 0.f;

		// Level: the RMS of each output is the same for any spectrum (as a louder spectrum would make the
		// fundamental quieter on a hardware VCO, too). For spectra with many partials of nearly the same
		// level, the sum of amplitudes / CREST sets the level instead, so the peaks stay near +-10 V.
		float gainOdd = LEVEL * voiceNorm / std::max(std::max(std::sqrt(0.5f * sum2Odd), sumOdd / CREST), 1e-6f);
		float gainEven = LEVEL * voiceNorm / std::max(std::max(std::sqrt(0.5f * sum2Even), sumEven / CREST), 1e-6f);

		// Partials that come into the calculation now: start at zero level, and at the phase that
		// keeps a harmonic waveform the same as before (partial k at k x phase of the fundamental).
		int newEnd = std::max(newWanted, wantedEnd);  // partials that go out fade to zero in this block first
		for (int n = end; n < newEnd; ++n) {
			ampOdd[n] = ampEven[n] = 0.f;
			for (int v = 0; v < MAX_VOICES; ++v) {
				float p = ratio[n] * phase[v][0];
				phase[v][n] = p - std::floor(p);
			}
		}
		end = newEnd;
		wantedEnd = newWanted;

		const float inv = 1.f / (float) BLOCK;
		for (int n = 0; n < end; ++n) {
			Route route = bankRoute(n + 1, c.bankLength);
			float targetOdd = route != EVEN ? shape[n] * gainOdd : 0.f;
			float targetEven = route != ODD ? shape[n] * gainEven : 0.f;
			stepOdd[n] = (targetOdd - ampOdd[n]) * inv;
			stepEven[n] = (targetEven - ampEven[n]) * inv;
		}

		// Spectrum display: power in each band (root voice, both outputs, no FM).
		float power[BANDS] = {};
		for (int n = 0; n < count; ++n) {
			float a = shape[n] * std::max(gainOdd, gainEven) * gate(ratio[n] * rootAbs);
			if (a <= 0.f)
				continue;
			float hz = std::fabs(ratio[n]) * rootAbs * sampleRate;
			int b = 0;
			while (b < BANDS - 1 && hz >= BAND_EDGES[b])
				++b;
			power[b] += 0.5f * a * a;
		}
		for (int b = 0; b < BANDS; ++b)
			bandDb[b] = power[b] > 0.f ? 10.f * std::log10(power[b] / 12.5f) : -120.f;  // 12.5 = power of a 5 V sine
	}

	// One sample. inc[v]: frequency of voice v / sample rate, with FM (can be negative: through-zero FM).
	void step(const float* inc, int voices, float& odd, float& even) {
		float o = 0.f, e = 0.f;
		const int count = end;
		const float* __restrict r = ratio;
		const float* __restrict ao = ampOdd;
		const float* __restrict ae = ampEven;
		const float cutValue = cut, scale = fadeScale;
		for (int v = 0; v < voices; ++v) {
			float* __restrict ph = phase[v];
			const float iv = inc[v];
			for (int n = 0; n < count; ++n) {
				float f = r[n] * iv;
				float p = ph[n] + f;
				p -= std::floor(p);
				ph[n] = p;
				float g = std::min(std::max((cutValue - std::fabs(f)) * scale, 0.f), 1.f);
				float s = sin2pi(p) * g;
				o += ao[n] * s;
				e += ae[n] * s;
			}
		}
		for (int n = 0; n < count; ++n) {
			ampOdd[n] += stepOdd[n];
			ampEven[n] += stepEven[n];
		}
		odd = o;
		even = e;
	}

	// Phase (0..1) of the fundamental of the root voice.
	float rootPhase() const {
		return phase[0][0];
	}
};

// Output limit: no change below 8 V, then a smooth curve to 10 V.
inline float softLimit(float x) {
	float a = std::fabs(x);
	if (a <= 8.f)
		return x;
	float y = 8.f + 2.f * std::tanh((a - 8.f) * 0.5f);
	return x < 0.f ? -y : y;
}

// PolyBLEP correction for a step at phase 0, for a phase t (0..1) that moves dt (> 0) each sample.
inline float polyBlep(float t, float dt) {
	if (dt <= 0.f)
		return 0.f;
	dt = std::min(dt, 0.5f);
	if (t < dt) {
		t /= dt;
		return t + t - t * t - 1.f;
	}
	if (t > 1.f - dt) {
		t = (t - 1.f) / dt;
		return t * t + t + t + 1.f;
	}
	return 0.f;
}

// Square wave (+-1) with less aliasing, for phase p (0..1) and phase step dt (any sign).
inline float squareWave(float p, float dt) {
	float a = std::fabs(dt);
	float s = p < 0.5f ? 1.f : -1.f;
	float q = p + 0.5f;
	q -= std::floor(q);
	return s + polyBlep(p, a) - polyBlep(q, a);
}

// One-pole high-pass filter (the LIN FM input is AC-coupled).
struct HighPass {
	float y = 0.f, x1 = 0.f;
	float process(float x, float cutoffHz, float sampleRate) {
		float k = 1.f / (1.f + 6.28318531f * cutoffHz / sampleRate);
		y = k * (y + x - x1);
		x1 = x;
		return y;
	}
};

}  // namespace fourier
