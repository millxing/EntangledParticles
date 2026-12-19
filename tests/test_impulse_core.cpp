// Tests of the Impulse engine. No Rack code is necessary.
// Run with: make test

#include "ImpulseCore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace impulse;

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

static const float RATE = 48000.f;
static const float DT = 1.f / RATE;

// Result of one cycle (or of a fixed number of samples).
struct Run {
	int peakSample = -1;   // first sample at the maximum level
	int idleSample = -1;   // first sample with the voice idle
	int eocEdges = 0;
	int firstEoc = -1;     // sample of the first end-of-cycle pulse
	int lastEoc = -1;      // sample of the last end-of-cycle pulse
	int eocSamples = 0;
	float maxLevel = 0.f;
	float maxStep = 0.f;   // largest change of level between two samples
	bool upThenDown = true;
};

static Run run(Voice& v, const Shape& shape, float attack, float decay, int samples, bool loop = false, float velocity = 1.f, float dt = DT) {
	Run r;
	float last = v.level;
	bool lastEoc = false;
	bool down = false;
	for (int i = 0; i < samples; ++i) {
		v.process(shape, attack, decay, dt, loop, velocity);
		CHECK(std::isfinite(v.level));
		if (v.level > r.maxLevel) {
			r.maxLevel = v.level;
			r.peakSample = i;
		}
		r.maxStep = std::max(r.maxStep, std::fabs(v.level - last));
		if (v.level < last)
			down = true;
		else if (v.level > last && down)
			r.upThenDown = false;
		last = v.level;
		if (v.eoc && !lastEoc) {
			r.eocEdges++;
			if (r.firstEoc < 0)
				r.firstEoc = i;
			r.lastEoc = i;
		}
		if (v.eoc)
			r.eocSamples++;
		lastEoc = v.eoc;
		if (r.idleSample < 0 && v.stage == IDLE)
			r.idleSample = i;
	}
	return r;
}

static void testTimeKnob() {
	// ATTACK: 1 ms to 10 s, with 100 ms at 50%.
	CHECK(closeTo(attackSeconds(0.f), 0.001f, 1e-7f));
	CHECK(closeTo(attackSeconds(0.5f), 0.1f, 1e-5f));
	CHECK(closeTo(attackSeconds(1.f), 10.f, 1e-3f));
	CHECK(closeTo(attackSeconds(-3.f), 0.001f, 1e-7f));
	CHECK(closeTo(attackSeconds(7.f), 10.f, 1e-3f));
	// DECAY: 35 ms to 10 s, with 108 ms at 20%.
	CHECK(closeTo(decaySeconds(0.f), 0.035f, 1e-7f));
	CHECK(closeTo(decaySeconds(0.2f), 0.1084f, 1e-4f));
	CHECK(closeTo(decaySeconds(0.5f), 0.5916f, 1e-3f));
	CHECK(closeTo(decaySeconds(1.f), 10.f, 1e-3f));
	CHECK(closeTo(decaySeconds(-3.f), 0.035f, 1e-7f));
	CHECK(closeTo(decaySeconds(7.f), 10.f, 1e-3f));
}

static void testCurvature() {
	// Values measured on the NYSTHI Poly AD.
	CHECK(closeTo(curvature(0.f), 0.7f, 0.01f));
	CHECK(closeTo(curvature(0.5f), 3.45f, 0.03f));
	CHECK(closeTo(curvature(1.f), 21.f, 0.15f));
	float last = 0.f;
	for (int i = 0; i <= 100; ++i) {
		float k = curvature(i / 100.f);
		CHECK(k > last);
		last = k;
	}
	// Bad values do not break the curve.
	CHECK(closeTo(curvature(-5.f), curvature(0.f)));
	CHECK(closeTo(curvature(5.f), curvature(1.f)));
	CHECK(std::isfinite(curvature(NAN)));
}

static void testCurves() {
	for (int i = 0; i <= 10; ++i) {
		Shape s(i / 10.f);
		CHECK(closeTo(s.attack(0.f), 0.f));
		CHECK(closeTo(s.attack(1.f), 1.f));
		CHECK(closeTo(s.decay(0.f), 1.f));
		CHECK(closeTo(s.decay(1.f), 0.f, 1e-6f));
		CHECK(s.attackEnd > 0.f && s.attackEnd <= 1.f);
		CHECK(s.decayEnd > 0.f && s.decayEnd <= 1.f);
		// A stage ends when its curve gets to the target.
		CHECK(closeTo(s.attack(s.attackEnd), ATTACK_END, 2e-4f));
		CHECK(closeTo(s.decay(s.decayEnd), DECAY_END, 2e-5f));
		// The curves go in one direction only. (A steep curve is flat at its end, to the precision of the numbers.)
		for (int j = 1; j <= 100; ++j) {
			CHECK(s.attack(j / 100.f) >= s.attack((j - 1) / 100.f));
			CHECK(s.decay(j / 100.f) <= s.decay((j - 1) / 100.f));
		}
		CHECK(s.attack(0.1f) > s.attack(0.05f) && s.decay(0.1f) < s.decay(0.05f));
	}
	// SHAPE 0 is almost linear: the level at the half of a stage is near 0.5.
	Shape linear(0.f);
	CHECK(closeTo(linear.attack(0.5f), 0.587f, 0.01f));
	CHECK(closeTo(linear.decay(0.5f), 0.413f, 0.01f));
	CHECK(linear.attackEnd > 0.99f && linear.decayEnd > 0.99f);
	// SHAPE 0.5.
	Shape middle(0.5f);
	CHECK(closeTo(middle.attack(0.5f), 0.849f, 0.01f));
	CHECK(closeTo(middle.decay(0.5f), 0.151f, 0.01f));
	CHECK(middle.attackEnd > 0.95f && middle.decayEnd > 0.95f);
	// SHAPE 1: the stages are much shorter than the knob times.
	Shape exponential(1.f);
	CHECK(closeTo(exponential.attackEnd, 0.329f, 0.01f));
	CHECK(closeTo(exponential.decayEnd, 0.439f, 0.01f));
}

static void testCycle() {
	Shape shape(0.5f);
	Voice v;
	// Nothing happens without a trigger.
	Run idle = run(v, shape, 0.1f, 0.15f, 1000);
	CHECK(idle.maxLevel == 0.f && v.stage == IDLE && idle.eocEdges == 0);

	v.trigger(1.f);
	CHECK(v.stage == ATTACK);
	Run r = run(v, shape, 0.1f, 0.15f, 20000);
	int attackSamples = (int) std::round(0.1f * shape.attackEnd * RATE);
	int cycleSamples = attackSamples + (int) std::round(0.15f * shape.decayEnd * RATE);
	CHECK(closeTo(r.maxLevel, 1.f, 1e-6f));
	CHECK(std::abs(r.peakSample - attackSamples) <= 2);
	CHECK(std::abs(r.idleSample - cycleSamples) <= 3);
	CHECK(r.upThenDown);
	CHECK(v.level == 0.f && v.stage == IDLE);
	// One end-of-cycle pulse of 1 ms.
	CHECK(r.eocEdges == 1);
	CHECK(std::abs(r.eocSamples - 48) <= 1);
	// No large step at the two ends of a stage.
	CHECK(r.maxStep < 0.002f);
}

static void testSampleRates() {
	// The cycle takes the same time at all sample rates.
	const float rates[3] = {44100.f, 48000.f, 192000.f};
	for (int i = 0; i < 3; ++i) {
		Shape shape(0.7f);
		Voice v;
		v.trigger(1.f);
		Run r = run(v, shape, 0.02f, 0.05f, (int) rates[i], false, 1.f, 1.f / rates[i]);
		float seconds = r.idleSample / rates[i];
		CHECK(closeTo(seconds, 0.02f * shape.attackEnd + 0.05f * shape.decayEnd, 1e-4f));
	}
}

static void testVelocity() {
	Shape shape(0.5f);
	const float velocities[4] = {1.f, 0.5f, 0.2f, 0.f};
	for (int i = 0; i < 4; ++i) {
		Voice v;
		v.trigger(velocities[i]);
		Run r = run(v, shape, 0.01f, 0.05f, 10000);
		CHECK(closeTo(r.maxLevel, velocities[i], 1e-6f));
		CHECK(r.eocEdges == 1);
	}
	// Velocities out of range, and bad values.
	Voice v;
	v.trigger(3.f);
	CHECK(v.peak == 1.f);
	v.trigger(-1.f);
	CHECK(v.peak == 0.f);
	v.trigger(NAN);
	CHECK(v.peak == 1.f);
}

static void testRetrigger() {
	Shape shape(0.5f);
	Voice v;
	v.trigger(1.f);
	run(v, shape, 0.05f, 0.5f, 4000);  // in the decay stage now
	CHECK(v.stage == DECAY);
	float before = v.level;
	CHECK(before > 0.2f && before < 0.9f);
	// A new trigger starts the attack from the level at that moment: no click.
	v.trigger(0.6f);
	Run r = run(v, shape, 0.05f, 0.5f, 1);
	CHECK(std::fabs(v.level - before) < 0.01f);
	r = run(v, shape, 0.05f, 0.5f, 40000);
	CHECK(r.maxStep < 0.002f);
	CHECK(r.eocEdges == 1);
	CHECK(v.level == 0.f);

	// A lower velocity than the level at the trigger: the level goes down to the new peak, with no click.
	Voice w;
	w.trigger(1.f);
	run(w, shape, 0.05f, 0.5f, 3000);
	float high = w.level;
	w.trigger(0.1f);
	r = run(w, shape, 0.05f, 0.5f, 40000);
	CHECK(high > 0.5f);
	CHECK(r.maxStep < 0.002f);
	CHECK(r.maxLevel <= high);
}

static void testLoop() {
	Shape shape(0.5f);
	Voice v;
	// With the loop on, the cycle starts without a trigger.
	Run r = run(v, shape, 0.01f, 0.03f, 48000, true);
	float period = 0.01f * shape.attackEnd + 0.03f * shape.decayEnd;
	int expected = (int) (1.f / period);
	CHECK(std::abs(r.eocEdges - expected) <= 1);
	CHECK(closeTo(r.maxLevel, 1.f, 1e-6f));
	// With the loop off, the cycle in progress is the last one.
	r = run(v, shape, 0.01f, 0.03f, 48000, false);
	CHECK(r.eocEdges == 1);
	CHECK(v.stage == IDLE && v.level == 0.f);

	// The velocity at the start of each cycle sets its peak.
	Voice w;
	r = run(w, shape, 0.01f, 0.03f, 48000, true, 0.3f);
	CHECK(closeTo(r.maxLevel, 0.3f, 1e-6f));
}

// The NYSTHI Poly AD in loop mode: the attack and the decay were 76.3 and 175.3 picture elements
// wide with SHAPE at 0 and at 0.5, and the cycle was 252 wide. With SHAPE at 1 the cycle was 103 wide.
static void testLoopPeriodAgreesWithReference() {
	const float attack = 0.0763f;
	const float decay = 0.1753f;
	const float shapes[3] = {0.f, 0.5f, 1.f};
	const float expected[3] = {0.2516f, 0.2516f, 0.1035f};
	for (int i = 0; i < 3; ++i) {
		Shape shape(shapes[i]);
		Voice v;
		Run r = run(v, shape, attack, decay, 48000 * 4, true);
		CHECK(r.eocEdges >= 10);
		float period = (r.lastEoc - r.firstEoc) / RATE / (r.eocEdges - 1);
		CHECK(closeTo(period, expected[i], 0.003f));
	}
}

static void testTriggerInput() {
	Trigger t;
	// A voltage that is high at the start is not a trigger.
	CHECK(!t.process(10.f));
	CHECK(!t.process(10.f));
	CHECK(!t.process(0.f));
	CHECK(t.process(10.f));
	CHECK(!t.process(10.f));
	// The voltage must go below 0.1 V before the next trigger.
	CHECK(!t.process(0.5f));
	CHECK(!t.process(10.f));
	CHECK(!t.process(0.05f));
	CHECK(!t.process(0.9f));
	CHECK(t.process(1.f));
}

static void testReset() {
	Shape shape(0.5f);
	Voice v;
	v.trigger(1.f);
	run(v, shape, 0.01f, 0.5f, 2000);
	CHECK(v.level > 0.f);
	v.reset();
	CHECK(v.level == 0.f && v.stage == IDLE && !v.eoc);
}

int main() {
	testTimeKnob();
	testCurvature();
	testCurves();
	testCycle();
	testSampleRates();
	testVelocity();
	testRetrigger();
	testLoop();
	testLoopPeriodAgreesWithReference();
	testTriggerInput();
	testReset();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Impulse engine tests passed\n");
	return 0;
}
