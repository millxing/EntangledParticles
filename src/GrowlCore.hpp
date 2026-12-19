#pragma once

// Engine of the Growl module: drive, tone tilt, one waveshaper with AMOUNT and BIAS, dry/wet mix.
// No Rack code is in this file, so the tests can run without Rack.
//
// The structure follows the public description of the Ableton Roar effect (Single routing, one stage).
// Ableton does not publish the math of Roar. All curves in this file are new designs.
//
// Signal path of one voice (one sample):
//   in -> DRIVE gain -> TONE tilt -> shaper (AMOUNT, BIAS) -> DC blocker -> mirrored TONE (optional) -> COMP (optional) -> MIX with in
//
// Levels: 1.0 is 5 V. The module calls process() at the oversampled rate.

#include <cmath>
#include <cstdint>

namespace growl {

enum Shaper {
	SOFT,     // sine-shaped soft clip
	CLIP,     // hard clip
	CRUSH,    // bit reduction with a compander
	DIODE,    // logarithmic clip, with less high end
	TUBE,     // asymmetric soft clip
	HALF,     // half-wave rectifier
	FULL,     // full-wave rectifier
	POLY,     // odd Chebyshev polynomials (a 5 V sine wave in gives harmonic 1, 3, 5, 7, or 9)
	FRACTAL,  // a hard clip with triangle folds of two sizes on its slope
	FOLD,     // triangle wavefolder
	NOISE,    // a small quantity of noise added to the signal, then a soft clip
	SHARDS,   // a hard clip with its slope cut into nine pieces; the slope of each piece changes continuously
	SHAPER_COUNT
};

static const char* const SHAPER_NAMES[SHAPER_COUNT] = {
	"Soft sine", "Hard clip", "Bit crush", "Diode", "Tube", "Half rectify",
	"Full rectify", "Polynomial", "Fractal", "Tri fold", "Noise", "Shards",
};

static const float PI = 3.14159265358979f;
static const float DRIVE_MIN_DB = -24.f;
static const float DRIVE_MAX_DB = 24.f;
static const float TONE_MIN_HZ = 80.f;
static const float TONE_MAX_HZ = 2000.f;
static const float TONE_DEFAULT_HZ = 180.f;
static const float TONE_MAX_DB = 9.f;       // at TONE = 100%: highs +9 dB, lows -9 dB
static const float BIAS_OFFSET = 2.f;       // at BIAS = 100%, the signal moves by 2 (10 V) before the curve
static const float OUTPUT_LIMIT = 2.4f;     // 12 V
static const float INPUT_LIMIT = 10.f;      // 50 V
static const float DC_BLOCK_HZ = 5.f;
static const float DIODE_LOWPASS_HZ = 6000.f;
static const int SHARD_SEGMENTS = 9;        // an odd number, so the signal with no BIAS rests in the middle of a piece
static const float SHARD_DEPTH = 3.f;       // at full AMOUNT, the slope of a piece goes from -2 to +4
static const float NOISE_LEVEL = 0.2f;      // at full AMOUNT, the noise before the curve is 20 % of the signal level
static const float NOISE_FLUTTER = 0.06f;   // at full AMOUNT, the noise also moves the output level by 6 %
static const float FRACTAL_LIMIT = 1.2f;    // the folds of Fractal stop at 6 V
static const float COMP_ATTACK_SEC = 0.006f;   // 6 ms punch attack lets transients snap through before clamping
static const float COMP_RELEASE_SEC = 0.035f;  // 35 ms fast release brings up body and weight
static const float COMP_KNEE_DB = 10.f;        // smooth 10 dB quadratic soft knee
static const float COMP_MAX_THRESH_DROP_DB = 24.f;
static const float COMP_MAKEUP_RATIO = 0.85f;
static const float COMP_SOFT_CEIL = 1.6f;      // linear up to 8 V, softly rounds hot transient spikes toward 10 V
static const float COMP_SOFT_HEADROOM = 0.4f;  // 8 V + 2 V = 10 V ceiling
static const float LN10_OVER_20 = 0.1151292546497022842f;
static const float TWENTY_OVER_LN10 = 8.685889638065036553f;

template <typename T>
inline T clampValue(T value, T low, T high) {
	return value < low ? low : (value > high ? high : value);
}

inline float finiteOr(float value, float fallback) {
	return std::isfinite(value) ? value : fallback;
}

inline float dbToGain(float db) {
	return std::pow(10.f, db / 20.f);
}

// Triangle fold: the line y = u, reflected at +1 and -1. Period 4.
inline float fold(float u) {
	float t = std::fmod(u - 1.f, 4.f);
	if (t < 0.f)
		t += 4.f;
	return std::fabs(t - 2.f) - 1.f;
}

// Sine-shaped soft clip. Slope 1 at zero, flat at +1 and -1.
inline float softSine(float u) {
	return std::sin(clampValue(u, -0.5f * PI, 0.5f * PI));
}

// Very soft clip: slope 1 at zero, and it gets near +1 and -1 slowly.
inline float softClip(float u) {
	return u / (1.f + std::fabs(u));
}

// Fractal: a straight line with a hard clip at +1 and -1, plus triangle folds of two sizes on the slope.
// The large folds have three periods between -1 and +1. The small folds are five times narrower.
// The large folds come in over the first half of AMOUNT. The small folds come in over the second half,
// up to the same height as the large folds. The folds can go a small distance above the clip level.
// This follows the curve that the display of Ableton Roar shows for its Fractal shaper.
inline float fractal(float u, float amount) {
	float a = clampValue(amount, 0.f, 1.f);
	float rest = (1.f - a) * (1.f - a);
	float large = 0.45f * (1.f - rest * rest);
	float small = 0.45f * a * a * std::sqrt(a);
	float v = clampValue(u, -1.f, 1.f);
	return clampValue(v + large * fold(6.f * v) + small * fold(30.f * v), -FRACTAL_LIMIT, FRACTAL_LIMIT);
}

// Gain before the curve, from the AMOUNT knob (0 to 1). Some curves use AMOUNT for a different purpose.
inline float amountGain(int type, float amount) {
	switch (type) {
		case CRUSH:    // AMOUNT sets the number of bits
		case POLY:     // AMOUNT sets the harmonic
		case FRACTAL:  // AMOUNT sets the height of the folds
			return 1.f;
		case FOLD:
			return dbToGain(26.f * amount);  // 1 to 20: the number of folds
		case HALF:
		case FULL:
			// Less gain than the clip curves. With much gain, a rectified wave is almost flat, and a flat wave has no sound.
			return dbToGain(18.f * amount);  // 1 to 8
		case NOISE:
			return dbToGain(40.f * amount);  // 1 to 100; the curve of Noise is very soft
		case SHARDS:
			return dbToGain(20.f * amount);  // 1 to 10
		default:
			return dbToGain(36.f * amount);  // 1 to 63
	}
}

// The curve of SHARDS: a straight line with a hard clip at +1 and -1. The line between -1 and +1 is cut into
// nine pieces. Each piece turns around its center, so its slope changes but its center stays on the line.
// Where two pieces with different slopes meet, the curve has a jump. The slope of each piece goes up and
// down at its own speed (0.5 Hz to 5 Hz). This follows the curve that the display of Ableton Roar shows for its Shards shaper.
struct Shards {
	float phase[SHARD_SEGMENTS];
	float slope[SHARD_SEGMENTS];

	Shards() {
		seed(1);
	}

	// Each voice starts at different phases, so the channels of a polyphonic (or stereo) cable are different.
	void seed(uint32_t value) {
		uint32_t state = value * 2654435761u + 12345u;
		for (int i = 0; i < SHARD_SEGMENTS; ++i) {
			state = state * 1664525u + 1013904223u;
			phase[i] = (float) (state >> 8) / 16777216.f;
		}
		build(0.f);
	}

	void advance(float seconds, float amount) {
		// The speeds go from 0.5 Hz to 5 Hz. Pieces that are side by side get speeds that are far apart.
		float rate = 0.5f;
		for (int i = 0; i < SHARD_SEGMENTS; ++i) {
			int segment = (4 * i) % SHARD_SEGMENTS;
			phase[segment] += rate * seconds;
			phase[segment] -= std::floor(phase[segment]);
			rate *= 1.3335f;
		}
		build(amount);
	}

	void build(float amount) {
		for (int i = 0; i < SHARD_SEGMENTS; ++i) {
			float wave = 4.f * std::fabs(phase[i] - 0.5f) - 1.f;  // triangle, -1 to +1
			slope[i] = 1.f + SHARD_DEPTH * amount * wave;
		}
	}

	float eval(float u) const {
		if (u >= 1.f)
			return 1.f;
		if (u <= -1.f)
			return -1.f;
		const float width = 2.f / SHARD_SEGMENTS;
		int i = clampValue((int) ((u + 1.f) / width), 0, SHARD_SEGMENTS - 1);
		float center = (i - SHARD_SEGMENTS / 2) * width;  // exactly 0 for the middle piece
		return clampValue(center + slope[i] * (u - center), -1.f, 1.f);
	}
};

// One point of a curve. `u` is the signal after the AMOUNT gain and the BIAS offset.
// `shards` is necessary only for SHARDS. NOISE is the curve without the noise.
inline float curve(int type, float u, float amount, const Shards* shards = nullptr) {
	switch (type) {
		case SOFT:
			return softSine(u);
		case CLIP:
			return clampValue(u, -1.f, 1.f);
		case CRUSH: {
			// 12 bits at AMOUNT 0, 8 bits at 25 %, 5 bits at 50 %, 1 bit at 100 %.
			// The compander keeps more detail in quiet signals.
			const float mu = 8.f;
			const float logMu = 2.19722458f;  // ln(1 + mu)
			float rest = 1.f - clampValue(amount, 0.f, 1.f);
			float levels = std::pow(2.f, 11.f * rest * std::sqrt(rest));
			float v = clampValue(u, -1.f, 1.f);
			float sign = v < 0.f ? -1.f : 1.f;
			float compressed = std::log1p(mu * std::fabs(v)) / logMu;
			float stepped = clampValue(std::round(compressed * levels) / levels, 0.f, 1.f);
			return sign * std::expm1(stepped * logMu) / mu;
		}
		case DIODE:
			return std::asinh(4.f * u) / 4.f;
		case TUBE: {
			// The top half clips at +0.72, the bottom half at -1.61.
			const float q = 0.4f;
			const float tq = 0.37994896f;  // tanh(q)
			return (std::tanh(u + q) - tq) / (1.f - tq * tq);
		}
		case HALF:
			return std::tanh(u > 0.f ? u : 0.f);
		case FULL:
			return std::tanh(std::fabs(u));
		case POLY: {
			// With phi = arcsin(u), the odd Chebyshev polynomial of order n is sin(n phi).
			// A 5 V sine wave in gives only harmonic n. Louder than 5 V: a hard clip.
			float phi = std::asin(clampValue(u, -1.f, 1.f));
			float position = 4.f * clampValue(amount, 0.f, 1.f);
			int step = clampValue((int) position, 0, 3);
			float part = position - step;
			float low = std::sin((2 * step + 1) * phi);
			float high = std::sin((2 * step + 3) * phi);
			return low + (high - low) * part;
		}
		case FRACTAL:
			return fractal(u, amount);
		case FOLD:
			return fold(u);
		case NOISE:
			return softClip(u);
		case SHARDS:
			return shards ? shards->eval(u) : clampValue(u, -1.f, 1.f);
		default:
			return u;
	}
}

// Settings of one voice, in the units of the knobs.
struct Settings {
	int type = SOFT;
	float driveDb = 0.f;              // -24 to +24
	float tone = 0.f;                 // -1 to +1
	float toneHz = TONE_DEFAULT_HZ;   // 80 to 2000
	float amount = 0.f;               // 0 to 1
	float bias = 0.f;                 // -1 to +1
	float mix = 1.f;                  // 0 (dry) to 1 (wet)
	bool compensate = false;          // mirrored TONE filter after the shaper
	float compress = 0.f;             // 0 (off) to 1 (post-shaper punch compressor)

	bool operator==(const Settings& other) const {
		return type == other.type && driveDb == other.driveDb && tone == other.tone && toneHz == other.toneHz
			&& amount == other.amount && bias == other.bias && mix == other.mix && compensate == other.compensate
			&& compress == other.compress;
	}
};

// Settings changed to the numbers that process() uses. Make a new one when a setting or the sample rate changes.
struct Frame {
	int type = SOFT;
	float amount = 0.f;
	float driveGain = 1.f;
	float toneHigh = 1.f;       // gain of the highs
	float toneDelta = 0.f;      // gain of the lows minus gain of the highs
	float toneCoef = 0.f;       // one-pole coefficient of the TONE filter
	float toneInvDen = 1.f;     // 1 / (toneHigh + toneDelta * toneCoef), for the mirrored filter
	bool toneActive = false;
	bool compensate = false;
	float gain = 1.f;           // gain before the curve
	float offset = 0.f;         // BIAS offset, after the gain
	float reference = 0.f;      // curve height at the offset (the output with no signal)
	float mix = 1.f;
	float dcCoef = 0.f;
	float diodeCoef = 1.f;
	float envAttack = 1.f;      // NOISE: the noise level follows the signal level
	float envRelease = 1.f;
	float sampleTime = 1.f / 48000.f;
	// Post-shaper punch compressor.
	float compAmount = 0.f;
	float compBlend = 0.f;
	float compThreshDb = 0.f;
	float compSlope = -0.75f;   // (1/ratio) - 1
	float compMakeupLin = 1.f;
	float compAtkCoef = 1.f;    // 4x fast asymmetric peak-power follower
	float compRelCoef = 1.f;
	float compSmoothCoef = 1.f; // 1x attack smoothing LPF

	Frame() {}
	Frame(const Settings& s, float sampleRate) {
		float rate = sampleRate > 1.f ? sampleRate : 48000.f;
		sampleTime = 1.f / rate;
		type = clampValue(s.type, 0, SHAPER_COUNT - 1);
		amount = clampValue(finiteOr(s.amount, 0.f), 0.f, 1.f);
		driveGain = dbToGain(clampValue(finiteOr(s.driveDb, 0.f), DRIVE_MIN_DB, DRIVE_MAX_DB));

		float tone = clampValue(finiteOr(s.tone, 0.f), -1.f, 1.f);
		float hz = clampValue(finiteOr(s.toneHz, TONE_DEFAULT_HZ), TONE_MIN_HZ, TONE_MAX_HZ);
		toneActive = tone != 0.f;
		compensate = s.compensate && toneActive;
		toneHigh = dbToGain(TONE_MAX_DB * tone);
		toneDelta = dbToGain(-TONE_MAX_DB * tone) - toneHigh;
		// The corner of the low-pass is moved, so that the middle of the change from lows to highs is at `hz`
		// for each TONE value. (With the corner at `hz`, the middle moves down when TONE goes up.)
		toneCoef = 1.f - std::exp(-2.f * PI * hz * toneHigh * sampleTime);
		toneInvDen = 1.f / (toneHigh + toneDelta * toneCoef);

		gain = amountGain(type, amount);
		offset = gain * BIAS_OFFSET * clampValue(finiteOr(s.bias, 0.f), -1.f, 1.f);
		reference = type == SHARDS ? 0.f : curve(type, offset, amount);
		mix = clampValue(finiteOr(s.mix, 1.f), 0.f, 1.f);
		dcCoef = 1.f - std::exp(-2.f * PI * DC_BLOCK_HZ * sampleTime);
		diodeCoef = 1.f - std::exp(-2.f * PI * DIODE_LOWPASS_HZ * sampleTime);
		envAttack = 1.f - std::exp(-sampleTime / 0.001f);
		envRelease = 1.f - std::exp(-sampleTime / 0.05f);

		compAmount = clampValue(finiteOr(s.compress, 0.f), 0.f, 1.f);
		compBlend = clampValue(compAmount / 0.05f, 0.f, 1.f);
		compThreshDb = -COMP_MAX_THRESH_DROP_DB * compAmount;
		float ratio = 4.f + 4.f * compAmount;
		float invRatio = 1.f / ratio;
		compSlope = invRatio - 1.f;
		float makeupDb = COMP_MAKEUP_RATIO * (-compThreshDb) * (1.f - invRatio);
		compMakeupLin = dbToGain(makeupDb);
		compAtkCoef = 1.f - std::exp(-sampleTime / (0.25f * COMP_ATTACK_SEC));
		compRelCoef = 1.f - std::exp(-sampleTime / COMP_RELEASE_SEC);
		compSmoothCoef = 1.f - std::exp(-sampleTime / COMP_ATTACK_SEC);
	}
};

// Height of the curve for the input `x` (after DRIVE and TONE), with AMOUNT and BIAS included. For the display.
inline float curveAt(const Frame& f, float x, const Shards* shards = nullptr) {
	return curve(f.type, f.gain * x + f.offset, f.amount, shards);
}

// The state of one voice (one channel of a polyphonic cable).
struct Voice {
	float toneLow = 0.f;     // low-pass of the TONE filter
	float mirrorLow = 0.f;   // low-pass of the mirrored TONE filter
	float dc = 0.f;          // the DC level that the DC blocker removes
	float diodeLow = 0.f;
	float env = 0.f;         // signal level, for NOISE
	float compPower = 0.f;   // squared-signal peak-power follower for post-shaper compressor
	float compSmooth = 0.f;  // smooth 1x attack LPF stage
	float compGrDb = 0.f;    // last gain reduction in dB (<= 0), for the display meter
	uint32_t random = 1;
	Shards shards;

	Voice() {
		reset(0);
	}

	void reset(int channel) {
		toneLow = mirrorLow = dc = diodeLow = env = 0.f;
		compPower = compSmooth = compGrDb = 0.f;
		random = 0x9E3779B9u * (uint32_t) (channel + 1);
		shards.seed((uint32_t) channel + 1);
	}

	// White noise, -1 to +1.
	float noise() {
		random ^= random << 13;
		random ^= random >> 17;
		random ^= random << 5;
		return (float) (random >> 8) / 8388608.f - 1.f;
	}

	// One sample. `in` and the result: 1.0 is 5 V.
	float process(float in, const Frame& f) {
		in = clampValue(finiteOr(in, 0.f), -INPUT_LIMIT, INPUT_LIMIT);
		float x = in * f.driveGain;

		// TONE: a low shelf and the opposite gain for the highs.
		if (f.toneActive) {
			toneLow += f.toneCoef * (x - toneLow);
			x = f.toneHigh * x + f.toneDelta * toneLow;
		}
		else {
			toneLow = x;
		}

		// Shaper.
		float u = f.gain * x + f.offset;
		float y;
		if (f.type == NOISE) {
			// The noise level follows the signal level, so there is no noise when there is no signal.
			float level = std::fabs(x);
			env += (level > env ? f.envAttack : f.envRelease) * (level - env);
			// Most of the noise goes in before the curve. A small part changes the level after the curve,
			// so you can also hear it on the loud, flat parts of the wave.
			y = softClip(u + f.gain * NOISE_LEVEL * f.amount * env * noise()) - f.reference;
			y *= 1.f + NOISE_FLUTTER * f.amount * noise();
		}
		else if (f.type == SHARDS) {
			shards.advance(f.sampleTime, f.amount);
			y = shards.eval(u) - shards.eval(f.offset);
		}
		else {
			y = curve(f.type, u, f.amount) - f.reference;
		}

		// DC blocker: a rectifier, a BIAS offset, or the Tube curve can make a DC level.
		dc += f.dcCoef * (y - dc);
		y -= dc;

		if (f.type == DIODE) {
			diodeLow += f.diodeCoef * (y - diodeLow);
			y = diodeLow;
		}

		// Mirrored TONE filter: the exact inverse of the TONE filter.
		if (f.compensate) {
			float restored = (y - f.toneDelta * (1.f - f.toneCoef) * mirrorLow) * f.toneInvDen;
			mirrorLow += f.toneCoef * (restored - mirrorLow);
			y = restored;
		}
		else {
			mirrorLow = y;
		}

		// Post-shaper punch compressor with auto-makeup.
		if (f.compAmount > 0.f) {
			float p = y * y;
			float coef = p > compPower ? f.compAtkCoef : f.compRelCoef;
			compPower += coef * (p - compPower);
			if (compPower < 1e-18f)
				compPower = 0.f;
			compSmooth += f.compSmoothCoef * (compPower - compSmooth);
			if (compSmooth < 1e-18f)
				compSmooth = 0.f;

			float rms = std::sqrt(compSmooth);
			float levelDb = TWENTY_OVER_LN10 * std::log(rms > 1e-9f ? rms : 1e-9f);
			float over = levelDb - f.compThreshDb;
			float halfW = 0.5f * COMP_KNEE_DB;
			float grDb = 0.f;
			if (over >= halfW) {
				grDb = f.compSlope * over;
			} else if (over > -halfW) {
				float kx = over + halfW;
				grDb = f.compSlope * (kx * kx) / (2.f * COMP_KNEE_DB);
			}
			compGrDb = grDb * f.compBlend;
			float gain = std::exp(grDb * LN10_OVER_20) * f.compMakeupLin;
			float yComp = y * gain;
			float ay = std::fabs(yComp);
			if (ay > COMP_SOFT_CEIL) {
				float excess = (ay - COMP_SOFT_CEIL) / COMP_SOFT_HEADROOM;
				float limited = COMP_SOFT_CEIL + COMP_SOFT_HEADROOM * std::tanh(excess);
				yComp = yComp < 0.f ? -limited : limited;
			}
			y += f.compBlend * (yComp - y);
		} else {
			compPower = 0.f;
			compSmooth = 0.f;
			compGrDb = 0.f;
		}

		y = clampValue(y, -OUTPUT_LIMIT, OUTPUT_LIMIT);
		if (!std::isfinite(y)) {
			toneLow = mirrorLow = dc = diodeLow = env = 0.f;
			compPower = compSmooth = compGrDb = 0.f;
			y = 0.f;
		}
		return in + f.mix * (y - in);
	}
};

}  // namespace growl
