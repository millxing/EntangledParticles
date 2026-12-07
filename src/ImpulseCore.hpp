#pragma once

// Engine of the Impulse module: attack-decay envelope with a SHAPE control.
// No Rack code is in this file, so the tests can run without Rack.
//
// The curves agree with measurements of the NYSTHI Poly AD:
//   attack:  level = (1 - e^(-k u)) / (1 - e^(-k))
//   decay:   level = (e^(-k u) - e^(-k)) / (1 - e^(-k))
// u is the part of the knob time that has passed (0 to 1). k comes from the SHAPE knob.
// A stage ends when the curve gets to its target (see ATTACK_END and DECAY_END), or when the
// knob time has passed. With a large k the curve gets to its target early, so the stage is
// shorter than the knob time.

#include <cmath>

namespace impulse {

static const int MAX_VOICES = 16;
static const float ATTACK_MIN_TIME = 0.001f;     // seconds, with the ATTACK knob at minimum
static const float DECAY_MIN_TIME = 0.035f;      // seconds, with the DECAY knob at minimum
static const float MAX_TIME = 10.f;              // seconds, with a time knob at maximum
static const float ATTACK_END = 0.999f; // the attack stage ends when its curve is at this level
static const float DECAY_END = 1e-4f;   // the decay stage ends when its curve is at this level
static const float EOC_PULSE = 0.001f;  // seconds

template <typename T>
inline T clampValue(T value, T low, T high) {
	return value < low ? low : (value > high ? high : value);
}

inline float finiteOr(float value, float fallback) {
	return std::isfinite(value) ? value : fallback;
}

// Time knob (0 to 1) to seconds: from `minTime` to 10 s. Each equal turn multiplies the time by the same amount.
inline float knobToSeconds(float knob, float minTime) {
	return minTime * std::pow(MAX_TIME / minTime, clampValue(knob, 0.f, 1.f));
}
// ATTACK knob: 1 ms to 10 s. 100 ms is at 50%.
inline float attackSeconds(float knob) {
	return knobToSeconds(knob, ATTACK_MIN_TIME);
}
// DECAY knob: 35 ms to 10 s. 108 ms is at 20%. A decay shorter than 35 ms is only a click.
inline float decaySeconds(float knob) {
	return knobToSeconds(knob, DECAY_MIN_TIME);
}

// SHAPE knob (0 to 1) to the curve constant k.
// Measured on the NYSTHI Poly AD: k = 0.7 at 0, 3.45 at 0.5, 21 at 1.
inline float curvature(float shape) {
	float s = clampValue(finiteOr(shape, 0.5f), 0.f, 1.f);
	return 0.7f * std::exp(2.98f * s + 0.42f * s * s);
}

// The two curves for one SHAPE setting.
struct Shape {
	float k = 1.f;
	float expK = 0.f;       // e^(-k)
	float norm = 1.f;       // 1 / (1 - e^(-k))
	float attackEnd = 1.f;  // part of the attack knob time that the attack stage uses
	float decayEnd = 1.f;   // part of the decay knob time that the decay stage uses

	Shape() {
		set(0.5f);
	}
	explicit Shape(float shape) {
		set(shape);
	}

	void set(float shape) {
		k = curvature(shape);
		expK = std::exp(-k);
		norm = 1.f / (1.f - expK);
		attackEnd = clampValue(-std::log(1.f - ATTACK_END * (1.f - expK)) / k, 0.f, 1.f);
		decayEnd = clampValue(-std::log(DECAY_END * (1.f - expK) + expK) / k, 0.f, 1.f);
	}

	// Level of the attack curve (0 to 1) at u.
	float attack(float u) const {
		return (1.f - std::exp(-k * u)) * norm;
	}
	// Level of the decay curve (1 to 0) at u.
	float decay(float u) const {
		return (std::exp(-k * u) - expK) * norm;
	}
};

// Input for trigger pulses. A trigger starts when the voltage goes above 1 V.
// The voltage must go below 0.1 V before the next trigger.
struct Trigger {
	bool high = true;  // true at the start: a voltage that is high when the patch loads is not a trigger

	bool process(float volts) {
		if (high) {
			if (volts <= 0.1f)
				high = false;
			return false;
		}
		if (volts >= 1.f) {
			high = true;
			return true;
		}
		return false;
	}
};

enum Stage {
	IDLE,
	ATTACK,
	DECAY
};

// One envelope.
struct Voice {
	int stage = IDLE;
	float phase = 0.f;    // part of the knob time that has passed in this stage
	float level = 0.f;    // output, 0 to 1
	float start = 0.f;    // level when the attack started
	float peak = 1.f;     // level at the end of the attack (the velocity)
	float eocTime = 0.f;  // seconds that remain of the end-of-cycle pulse
	bool eoc = false;

	void reset() {
		*this = Voice();
	}

	// Starts a cycle. The attack starts from the level at this moment, so there is no click.
	void trigger(float velocity) {
		start = level;
		peak = clampValue(finiteOr(velocity, 1.f), 0.f, 1.f);
		phase = 0.f;
		stage = ATTACK;
	}

	// Calculates one sample.
	// `velocity` is the peak for a cycle that starts here because `loop` is on.
	void process(const Shape& shape, float attackSeconds, float decaySeconds, float sampleTime, bool loop, float velocity) {
		if (eocTime > 0.f)
			eocTime -= sampleTime;
		eoc = eocTime > 0.f;

		if (stage == IDLE && loop)
			trigger(velocity);

		if (stage == ATTACK) {
			phase += sampleTime / attackSeconds;
			if (phase >= shape.attackEnd) {
				level = peak;
				phase = 0.f;
				stage = DECAY;
			}
			else {
				level = start + (peak - start) * shape.attack(phase);
			}
		}
		else if (stage == DECAY) {
			phase += sampleTime / decaySeconds;
			if (phase >= shape.decayEnd) {
				level = 0.f;
				phase = 0.f;
				stage = IDLE;
				eocTime = EOC_PULSE;
				eoc = true;
				if (loop)
					trigger(velocity);
			}
			else {
				level = peak * shape.decay(phase);
			}
		}
	}
};

}  // namespace impulse
