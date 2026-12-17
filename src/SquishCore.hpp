#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Clean-room MIT DSP engine for Squish (polyphonic feed-forward RMS compressor).
// No Rack headers here so the engine can be tested standalone with `make test`.

namespace squish {

static const int MAX_CHANNELS = 16;

// VCV Rack standard full-scale reference: 0 dB = 10 V (so +/-5 V nominal audio is -6 dB).
static const float REF_VOLTS = 10.f;
static const float THRESH_MIN_DB = -40.f;
static const float THRESH_MAX_DB = 0.f;
static const float THRESH_DEFAULT_DB = -12.f;
static const float MAKEUP_MIN_DB = 0.f;
static const float MAKEUP_MAX_DB = 24.f;
static const float MAKEUP_DEFAULT_DB = 0.f;
static const float MIX_DEFAULT = 1.f;
static const float BYPASS_FADE_SECONDS = 0.01f;
static const float PARAM_SMOOTH_SECONDS = 0.005f;
static const float SC_HPF_HZ = 80.f;
static const float SOFT_KNEE_DB = 12.f;

// Output soft limit: linear up to 8 V, then a tanh bend that never reaches 10 V.
// Same curve as the Growl compressor ceiling (GrowlCore.hpp), here in volts.
static const float OUT_SOFT_CEIL_VOLTS = 8.f;
static const float OUT_SOFT_HEADROOM_VOLTS = 2.f;

static const float LN10_OVER_20 = 0.1151292546497022842f;
static const float TWENTY_OVER_LN10 = 8.685889638065036553f;
static const float TWO_PI = 6.2831853071795864769f;

enum RatioId {
	RATIO_4 = 0,
	RATIO_8 = 1,
	RATIO_20 = 2,
	RATIO_LIMIT = 3,
	RATIO_COUNT = 4
};

enum KneeId {
	KNEE_SOFT = 0,
	KNEE_HARD = 1,
	KNEE_COUNT = 2
};

enum AttackId {
	ATTACK_QUICK = 0,
	ATTACK_SLOW = 1,
	ATTACK_COUNT = 2
};

enum ReleaseId {
	RELEASE_QUICK = 0,
	RELEASE_SLOW = 1,
	RELEASE_COUNT = 2
};

enum LinkId {
	LINK_AUTO = 0,
	LINK_INDEPENDENT = 1,
	LINK_STEREO_PAIRS = 2,
	LINK_ALL = 3,
	LINK_COUNT = 4
};

static const char* const RATIO_LABELS[RATIO_COUNT] = {"4:1", "8:1", "20:1", "LIM"};
static const char* const RATIO_MENU_NAMES[RATIO_COUNT] = {"4:1", "8:1", "20:1", "Limiter (inf:1)"};
static const char* const KNEE_LABELS[KNEE_COUNT] = {"SOFT", "HARD"};
static const char* const KNEE_MENU_NAMES[KNEE_COUNT] = {"Soft (12 dB)", "Hard (0 dB)"};
static const char* const ATTACK_MENU_NAMES[ATTACK_COUNT] = {"Quick (0.5 ms)", "Slow (40 ms)"};
static const char* const RELEASE_MENU_NAMES[RELEASE_COUNT] = {"Quick (15 ms)", "Slow (300 ms)"};
static const char* const LINK_MENU_NAMES[LINK_COUNT] = {
	"Auto (link 2ch stereo)",
	"Independent (per channel)",
	"Stereo pairs (1-2, 3-4...)",
	"All channels linked"
};

static inline float clampf(float x, float lo, float hi) {
	return x < lo ? lo : (x > hi ? hi : x);
}

static inline int clampi(int x, int lo, int hi) {
	return x < lo ? lo : (x > hi ? hi : x);
}

static inline float finiteOr(float x, float fallback = 0.f) {
	return std::isfinite(x) ? x : fallback;
}

static inline float dbToGain(float db) {
	return std::exp(db * LN10_OVER_20);
}

static inline float gainToDb(float gain) {
	return TWENTY_OVER_LN10 * std::log(std::max(gain, 1e-12f));
}

static inline float attackSeconds(int attackId) {
	return clampi(attackId, 0, ATTACK_COUNT - 1) == ATTACK_SLOW ? 0.040f : 0.0005f;
}

static inline float releaseSeconds(int releaseId) {
	return clampi(releaseId, 0, RELEASE_COUNT - 1) == RELEASE_SLOW ? 0.300f : 0.015f;
}

static inline float ratioSlope(int ratioId) {
	switch (clampi(ratioId, 0, RATIO_COUNT - 1)) {
		case RATIO_4:     return 0.25f;
		case RATIO_8:     return 0.125f;
		case RATIO_20:    return 0.05f;
		case RATIO_LIMIT: return 0.f;
		default:          return 0.25f;
	}
}

static inline float kneeWidthDb(int kneeId) {
	return clampi(kneeId, 0, KNEE_COUNT - 1) == KNEE_HARD ? 0.f : SOFT_KNEE_DB;
}

// One-pole exponential coefficient for time constant `tau` seconds.
static inline float onePoleCoeff(float tauSeconds, float sampleRate) {
	if (tauSeconds <= 0.f || sampleRate <= 0.f)
		return 1.f;
	return 1.f - std::exp(-1.f / (tauSeconds * sampleRate));
}

// Static gain reduction in dB (<= 0) for a detector level `levelDb` (ref REF_VOLTS).
// Uses a C1-continuous quadratic soft knee when `kneeDb > 0`.
static inline float gainReductionDb(float levelDb, float threshDb, int ratioId, int kneeId) {
	const float invR = ratioSlope(ratioId);
	const float slope = invR - 1.f;  // negative
	const float W = kneeWidthDb(kneeId);
	const float over = levelDb - threshDb;

	if (W <= 0.f) {
		return over > 0.f ? slope * over : 0.f;
	}
	const float halfW = 0.5f * W;
	if (over <= -halfW)
		return 0.f;
	if (over >= halfW)
		return slope * over;
	const float x = over + halfW;
	return slope * (x * x) / (2.f * W);
}

// Static transfer function (output dB for a given input dB), used for plotting the LCD curve.
static inline float transferOutDb(float inDb, float threshDb, int ratioId, int kneeId) {
	return inDb + gainReductionDb(inDb, threshDb, ratioId, kneeId);
}

enum OutputLimitId {
	OUTPUT_LIMIT_SOFT,
	OUTPUT_LIMIT_OFF,
	OUTPUT_LIMIT_COUNT
};
static const char* const OUTPUT_LIMIT_MENU_NAMES[OUTPUT_LIMIT_COUNT] = {"Soft (\xC2\xB1""10 V)", "Off"};
static const char* const OUTPUT_LIMIT_LABELS[OUTPUT_LIMIT_COUNT] = {"Soft", "Off"};

// Identity for |x| <= 8 V. Above 8 V, approaches +/-10 V and never exceeds it.
static inline float softLimitVolts(float x) {
	float ax = std::fabs(x);
	if (!(ax > OUT_SOFT_CEIL_VOLTS))
		return x;
	float limited = OUT_SOFT_CEIL_VOLTS
		+ OUT_SOFT_HEADROOM_VOLTS * std::tanh((ax - OUT_SOFT_CEIL_VOLTS) / OUT_SOFT_HEADROOM_VOLTS);
	// Guard against float rounding at huge inputs.
	limited = std::min(limited, OUT_SOFT_CEIL_VOLTS + OUT_SOFT_HEADROOM_VOLTS);
	return x < 0.f ? -limited : limited;
}

struct Settings {
	float threshDb = THRESH_DEFAULT_DB;
	float makeupDb = MAKEUP_DEFAULT_DB;
	float mix = MIX_DEFAULT;
	bool useSidechain = false;
	bool bypassed = false;
	bool scHpf = false;
	int ratioId = RATIO_4;
	int kneeId = KNEE_SOFT;
	int attackId = ATTACK_QUICK;
	int releaseId = RELEASE_QUICK;
	int linkId = LINK_AUTO;
	int outputLimitId = OUTPUT_LIMIT_SOFT;
};

struct ChannelDetector {
	// 1-pole high-pass filter state for optional 80 Hz sidechain HPF.
	float hpfPrevX = 0.f;
	float hpfPrevY = 0.f;
	// Pseudo-RMS squared-power envelope + ripple-smoothing second stage.
	float powerEnv = 0.f;
	float smoothPower = 0.f;

	void reset() {
		hpfPrevX = 0.f;
		hpfPrevY = 0.f;
		powerEnv = 0.f;
		smoothPower = 0.f;
	}

	// Filter detector voltage (optional 80 Hz HPF) and return squared power.
	float stepInputPower(float detVolts, bool scHpf, float hpfAlpha) {
		float d = finiteOr(detVolts, 0.f);
		if (scHpf) {
			float y = hpfAlpha * (hpfPrevY + d - hpfPrevX);
			hpfPrevX = d;
			hpfPrevY = y;
			d = y;
		} else {
			hpfPrevX = d;
			hpfPrevY = 0.f;
		}
		return d * d;
	}

	// Step the asymmetric peak-power follower and smooth attack LPF on squared power `p`.
	float stepEnvelope(float p, float atkCoeff, float relCoeff, float rippleCoeff) {
		float coeff = (p > powerEnv) ? atkCoeff : relCoeff;
		powerEnv += coeff * (p - powerEnv);
		if (powerEnv < 1e-18f)
			powerEnv = 0.f;
		// Second-stage LPF at 1x attack smooths carrier ripple while preserving transient punch.
		smoothPower += rippleCoeff * (powerEnv - smoothPower);
		if (smoothPower < 1e-18f)
			smoothPower = 0.f;
		return smoothPower;
	}
};

struct Engine {
	ChannelDetector detectors[MAX_CHANNELS];
	float grDb[MAX_CHANNELS];
	float envDb[MAX_CHANNELS];

	float sampleRate = 48000.f;
	float hpfAlpha = 0.98958f;
	float paramCoeff = 0.004f;
	float bypassStep = 0.002f;

	// Cached attack/release coefficients.
	int cachedAttack = -1;
	int cachedRelease = -1;
	float atkCoeff = 0.f;
	float relCoeff = 0.f;
	float rippleCoeff = 0.f;

	// Smoothed continuous parameters to prevent zipper noise & clicks.
	float smoothMakeupLin = 1.f;
	float smoothMix = MIX_DEFAULT;
	float activeFade = 1.f;  // 1 = active, 0 = bypassed
	bool initialized = false;
	int activeChannels = 1;

	Engine() {
		reset();
		setSampleRate(48000.f);
	}

	void reset() {
		for (int c = 0; c < MAX_CHANNELS; ++c) {
			detectors[c].reset();
			grDb[c] = 0.f;
			envDb[c] = -96.f;
		}
		smoothMakeupLin = 1.f;
		smoothMix = MIX_DEFAULT;
		activeFade = 1.f;
		initialized = false;
		activeChannels = 1;
	}

	void resetChannel(int c) {
		if (c >= 0 && c < MAX_CHANNELS) {
			detectors[c].reset();
			grDb[c] = 0.f;
			envDb[c] = -96.f;
		}
	}

	void setSampleRate(float rate) {
		sampleRate = rate > 1.f ? rate : 48000.f;
		hpfAlpha = std::exp(-TWO_PI * SC_HPF_HZ / sampleRate);
		paramCoeff = onePoleCoeff(PARAM_SMOOTH_SECONDS, sampleRate);
		bypassStep = 1.f / std::max(BYPASS_FADE_SECONDS * sampleRate, 1.f);
		cachedAttack = -1;
		cachedRelease = -1;
	}

	void updateTimeConstants(int attackId, int releaseId) {
		int a = clampi(attackId, 0, ATTACK_COUNT - 1);
		int r = clampi(releaseId, 0, RELEASE_COUNT - 1);
		if (a == cachedAttack && r == cachedRelease)
			return;
		cachedAttack = a;
		cachedRelease = r;

		float atkSec = attackSeconds(a);
		float relSec = releaseSeconds(r);
		// Fast asymmetric peak-power follower (4x faster than attack) feeding a smooth 1x attack LPF:
		// grabs transients crisply on quick attack, lets the initial snap through before clamping on
		// slow attack, and suppresses low-frequency carrier ripple without dulling punch.
		float lagAtkSec = 0.25f * atkSec;
		float rippleSec = atkSec;
		float lagRelSec = relSec;

		atkCoeff = onePoleCoeff(lagAtkSec, sampleRate);
		relCoeff = onePoleCoeff(lagRelSec, sampleRate);
		rippleCoeff = onePoleCoeff(rippleSec, sampleRate);
	}

	// Process `channels` (1..MAX_CHANNELS) audio samples in one frame.
	// `detIn` is already resolved per channel (either `in` or sidechain voltage).
	void processFrame(const float* in, const float* detIn, float* out, int channels, const Settings& s) {
		channels = clampi(channels, 1, MAX_CHANNELS);
		for (int c = channels; c < activeChannels; ++c)
			resetChannel(c);
		activeChannels = channels;

		updateTimeConstants(s.attackId, s.releaseId);

		float targetMakeupLin = dbToGain(clampf(s.makeupDb, MAKEUP_MIN_DB, MAKEUP_MAX_DB));
		float targetMix = clampf(s.mix, 0.f, 1.f);
		float targetActive = s.bypassed ? 0.f : 1.f;
		if (!initialized) {
			smoothMakeupLin = targetMakeupLin;
			smoothMix = targetMix;
			activeFade = targetActive;
			initialized = true;
		} else {
			smoothMakeupLin += paramCoeff * (targetMakeupLin - smoothMakeupLin);
			smoothMix += paramCoeff * (targetMix - smoothMix);
			activeFade += clampf(targetActive - activeFade, -bypassStep, bypassStep);
		}

		// Compute per-channel detector input power (with optional 80 Hz HPF).
		float rawPower[MAX_CHANNELS];
		for (int c = 0; c < channels; ++c) {
			rawPower[c] = detectors[c].stepInputPower(detIn[c], s.scHpf, hpfAlpha);
		}

		// Link detector power via RMS (mean-square) averaging before the envelope follower so
		// wide stereo signals are not over-compressed compared to centered mono.
		int link = clampi(s.linkId, 0, LINK_COUNT - 1);
		bool pairLink = (link == LINK_STEREO_PAIRS) || (link == LINK_AUTO && channels == 2);
		float feedPower[MAX_CHANNELS];

		if (link == LINK_ALL && channels > 1) {
			float sumP = 0.f;
			for (int c = 0; c < channels; ++c)
				sumP += rawPower[c];
			float avgP = sumP / channels;
			for (int c = 0; c < channels; ++c)
				feedPower[c] = avgP;
		} else if (pairLink && channels > 1) {
			for (int c = 0; c < channels; c += 2) {
				if (c + 1 < channels) {
					float avgP = 0.5f * (rawPower[c] + rawPower[c + 1]);
					feedPower[c] = avgP;
					feedPower[c + 1] = avgP;
				} else {
					feedPower[c] = rawPower[c];
				}
			}
		} else {
			for (int c = 0; c < channels; ++c)
				feedPower[c] = rawPower[c];
		}

		float linkedPower[MAX_CHANNELS];
		for (int c = 0; c < channels; ++c) {
			linkedPower[c] = detectors[c].stepEnvelope(feedPower[c], atkCoeff, relCoeff, rippleCoeff);
		}

		const float threshDb = clampf(s.threshDb, THRESH_MIN_DB, THRESH_MAX_DB);
		const float invRef = 1.f / REF_VOLTS;

		for (int c = 0; c < channels; ++c) {
			float dry = finiteOr(in[c], 0.f);
			float rms = std::sqrt(std::max(linkedPower[c], 0.f));
			float levelDb = gainToDb(rms * invRef);
			float reductionDb = gainReductionDb(levelDb, threshDb, s.ratioId, s.kneeId);
			envDb[c] = levelDb;
			grDb[c] = reductionDb;

			float gain = dbToGain(reductionDb);
			// Makeup gain is applied to the wet signal before blending dry/wet.
			float wet = dry * gain * smoothMakeupLin;
			float blended = dry + smoothMix * (wet - dry);
			// The soft limit acts on the effect side only, so a bypassed module is exactly IN.
			if (s.outputLimitId == OUTPUT_LIMIT_SOFT)
				blended = softLimitVolts(blended);
			out[c] = dry + activeFade * (blended - dry);
		}
	}
};

}  // namespace squish
