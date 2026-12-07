// Tests of the SplineLab engine. No Rack code is necessary.
// Run with: make test

#include "SplineCore.hpp"

#include <cstdio>

using namespace splinelab;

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

static void testDefaultCurve() {
	Curve c;
	CHECK(c.count == 4);
	// All curve types go through the nodes.
	for (int type = 0; type < CURVE_TYPES; ++type) {
		CHECK(closeTo(c.eval(0.00f, type, 0, 0, 0), 0.f));
		CHECK(closeTo(c.eval(0.25f, type, 0, 0, 0), 5.f));
		CHECK(closeTo(c.eval(0.50f, type, 0, 0, 0), 0.f));
		CHECK(closeTo(c.eval(0.75f, type, 0, 0, 0), -5.f));
	}
	// Linear: half way between two nodes.
	CHECK(closeTo(c.eval(0.125f, CURVE_LINEAR, 0, 0, 0), 2.5f));
	CHECK(closeTo(c.eval(0.875f, CURVE_LINEAR, 0, 0, 0), -2.5f));
	// Step: holds the node before.
	CHECK(closeTo(c.eval(0.2f, CURVE_STEP, 0, 0, 0), 0.f));
	CHECK(closeTo(c.eval(0.3f, CURVE_STEP, 0, 0, 0), 5.f));
	CHECK(closeTo(c.eval(0.99f, CURVE_STEP, 0, 0, 0), -5.f));
	// Spline: above the straight line on the way up, and near a sine wave.
	float spline = c.eval(0.125f, CURVE_SPLINE, 0, 0, 0);
	CHECK(spline > 2.5f && spline < 4.5f);
	CHECK(closeTo(spline, -c.eval(0.625f, CURVE_SPLINE, 0, 0, 0), 1e-3f));
}

static void testSplineIsSmoothAndClosed() {
	Curve c;
	// No jump at any point, also where the cycle starts again.
	float last = c.eval(0.99999f, CURVE_SPLINE, 0, 0, 0);
	CHECK(closeTo(last, c.eval(0.f, CURVE_SPLINE, 0, 0, 0), 0.01f));
	for (int i = 0; i < 2000; ++i) {
		float now = c.eval(i / 2000.f, CURVE_SPLINE, 0, 0, 0);
		CHECK(std::fabs(now - last) < 0.05f);
		last = now;
	}
	// The slope is the same on each side of a node (continuity 0).
	float before = c.eval(0.25f, CURVE_SPLINE, 0, 0, 0) - c.eval(0.2499f, CURVE_SPLINE, 0, 0, 0);
	float after = c.eval(0.2501f, CURVE_SPLINE, 0, 0, 0) - c.eval(0.25f, CURVE_SPLINE, 0, 0, 0);
	CHECK(std::fabs(before - after) < 2e-3f);
}

static void testTensionContinuityBias() {
	Curve c;
	// Tension +1 makes the curve flat at the nodes: it stays near the node for longer.
	float normal = c.eval(0.03f, CURVE_SPLINE, 0, 0, 0);
	float tight = c.eval(0.03f, CURVE_SPLINE, 1, 0, 0);
	float loose = c.eval(0.03f, CURVE_SPLINE, -1, 0, 0);
	CHECK(std::fabs(tight) < std::fabs(normal));
	CHECK(std::fabs(loose) > std::fabs(normal));
	// Continuity -1 gives straight lines between the nodes.
	CHECK(closeTo(c.eval(0.125f, CURVE_SPLINE, 0, -1, 0), 2.5f, 1e-3f));
	// Bias changes the shape, and the curve still goes through the nodes.
	CHECK(!closeTo(c.eval(0.125f, CURVE_SPLINE, 0, 0, 1), c.eval(0.125f, CURVE_SPLINE, 0, 0, -1), 0.1f));
	CHECK(closeTo(c.eval(0.25f, CURVE_SPLINE, 0.5f, -0.5f, 1), 5.f));
	// Extreme values stay finite.
	for (int i = 0; i < 500; ++i) {
		float v = c.eval(i / 500.f, CURVE_SPLINE, -2, 2, -2);
		CHECK(std::isfinite(v));
	}
}

static void testEditing() {
	Curve c;
	// A node cannot go past the nodes beside it.
	c.move(1, 0.9f, 3.f);
	CHECK(closeTo(c.nodes[1].x, 0.5f - MIN_GAP));
	CHECK(closeTo(c.nodes[1].y, 3.f));
	c.move(1, -1.f, 99.f);
	CHECK(closeTo(c.nodes[1].x, MIN_GAP));
	CHECK(closeTo(c.nodes[1].y, 5.f));
	c.move(3, 5.f, -99.f);
	CHECK(closeTo(c.nodes[3].x, 1.f - MIN_GAP));
	CHECK(closeTo(c.nodes[3].y, -5.f));

	// Add keeps the order.
	c = Curve();
	int index = c.add(0.6f, 1.f, GATE_HOLD);
	CHECK(index == 3);
	CHECK(c.count == 5);
	CHECK(closeTo(c.nodes[3].x, 0.6f) && c.nodes[3].gate == GATE_HOLD);
	CHECK(closeTo(c.nodes[4].x, 0.75f));
	// Add on top of a node goes to a legal position beside it.
	index = c.add(0.25f, 0.f, GATE_OFF);
	CHECK(index == 2);
	CHECK(c.nodes[2].x >= c.nodes[1].x + MIN_GAP - 1e-6f);
	for (int i = 1; i < c.count; ++i)
		CHECK(c.nodes[i].x > c.nodes[i - 1].x);

	// 16 nodes is the limit.
	c = Curve();
	while (c.count < MAX_NODES)
		CHECK(c.add(0.8f + 0.01f * c.count, 0.f, GATE_OFF) >= 0);
	CHECK(c.add(0.1f, 0.f, GATE_OFF) == -1);
	CHECK(c.count == MAX_NODES);

	// 2 nodes is the minimum.
	c = Curve();
	CHECK(c.remove(1));
	CHECK(c.count == 3);
	CHECK(closeTo(c.nodes[1].x, 0.5f));
	CHECK(c.remove(0));
	CHECK(!c.remove(0));
	CHECK(c.count == MIN_NODES);
}

static void testNodeCount() {
	// More nodes: each new node is in the middle of the widest space, on the curve.
	Curve c;
	int index = c.addInWidestGap(CURVE_SPLINE, 0, 0, 0);
	CHECK(index == 1);
	CHECK(c.count == 5);
	CHECK(closeTo(c.nodes[1].x, 0.125f));
	CHECK(closeTo(c.nodes[1].y, Curve().eval(0.125f, CURVE_SPLINE, 0, 0, 0)));
	CHECK(c.nodes[1].gate == GATE_TRIGGER);
	// Fewer nodes: the node with the least space goes first, so this is an undo.
	CHECK(c.removeFromNarrowestGap());
	CHECK(c.count == 4);
	for (int i = 0; i < 4; ++i)
		CHECK(closeTo(c.nodes[i].x, Curve().nodes[i].x) && closeTo(c.nodes[i].y, Curve().nodes[i].y));

	// 4 nodes to 8 nodes: equal distances, and the shape is almost the same.
	c.setCount(8, CURVE_SPLINE, 0, 0, 0);
	CHECK(c.count == 8);
	for (int i = 0; i < 8; ++i)
		CHECK(closeTo(c.nodes[i].x, i / 8.f));
	for (int i = 0; i < 100; ++i) {
		float phase = i / 100.f;
		CHECK(closeTo(c.eval(phase, CURVE_SPLINE, 0, 0, 0), Curve().eval(phase, CURVE_SPLINE, 0, 0, 0), 0.6f));
	}
	// With equal space around all nodes, the last node goes first. Node 1 stays at time 0.
	CHECK(c.removeFromNarrowestGap());
	CHECK(c.count == 7);
	CHECK(closeTo(c.nodes[0].x, 0.f) && closeTo(c.nodes[6].x, 0.75f));

	// The limits.
	c.setCount(99, CURVE_LINEAR, 0, 0, 0);
	CHECK(c.count == MAX_NODES);
	CHECK(c.addInWidestGap(CURVE_LINEAR, 0, 0, 0) == -1);
	for (int i = 1; i < c.count; ++i)
		CHECK(c.nodes[i].x >= c.nodes[i - 1].x + MIN_GAP - 1e-6f);
	c.setCount(-5, CURVE_LINEAR, 0, 0, 0);
	CHECK(c.count == MIN_NODES);
	CHECK(!c.removeFromNarrowestGap());

	// The widest space can be across the end of the cycle.
	c = Curve();
	c.setCount(2, CURVE_LINEAR, 0, 0, 0);
	c.nodes[0].x = 0.4f;
	c.nodes[1].x = 0.6f;
	index = c.addInWidestGap(CURVE_LINEAR, 0, 0, 0);
	CHECK(index == 0);
	CHECK(closeTo(c.nodes[0].x, 0.f) && closeTo(c.nodes[1].x, 0.4f) && closeTo(c.nodes[2].x, 0.6f));
	// In STEP, the new node has the voltage of the node before it.
	c = Curve();
	index = c.addInWidestGap(CURVE_STEP, 0, 0, 0);
	CHECK(closeTo(c.nodes[index].y, c.nodes[index - 1].y));

	// Equal distances: the voltages and the gates stay.
	c = Curve();
	c.setShape(SHAPE_ENVELOPE);
	Curve before = c;
	c.spaceEvenly();
	CHECK(c.count == before.count);
	for (int i = 0; i < c.count; ++i) {
		CHECK(closeTo(c.nodes[i].x, (float) i / c.count));
		CHECK(c.nodes[i].y == before.nodes[i].y && c.nodes[i].gate == before.nodes[i].gate);
	}
	c.setCount(MAX_NODES, CURVE_SPLINE, 0, 0, 0);
	c.spaceEvenly();
	for (int i = 0; i < c.count; ++i)
		CHECK(closeTo(c.nodes[i].x, i / 16.f));
}

static void testSanitize() {
	Curve c;
	c.count = 40;
	for (int i = 0; i < MAX_NODES; ++i)
		c.set(i, 0.5f, NAN, 7);
	c.sanitize();
	CHECK(c.count == MAX_NODES);
	for (int i = 0; i < c.count; ++i) {
		CHECK(std::isfinite(c.nodes[i].y));
		CHECK(c.nodes[i].gate == GATE_HOLD);
		CHECK(c.nodes[i].x >= 0.f && c.nodes[i].x <= 1.f - MIN_GAP + 1e-6f);
		if (i > 0)
			CHECK(c.nodes[i].x >= c.nodes[i - 1].x + MIN_GAP * 0.99f);
	}
	for (int type = 0; type < CURVE_TYPES; ++type) {
		for (int i = 0; i < 300; ++i)
			CHECK(std::isfinite(c.eval(i / 300.f, type, 0, 0, 0)));
	}
	c.count = -3;
	c.sanitize();
	CHECK(c.count == MIN_NODES);

	// Nodes out of order.
	Curve d;
	d.count = 3;
	d.set(0, 0.8f, 1.f, GATE_OFF);
	d.set(1, 0.2f, 2.f, GATE_OFF);
	d.set(2, 0.5f, 3.f, GATE_OFF);
	d.sanitize();
	CHECK(closeTo(d.nodes[0].y, 2.f) && closeTo(d.nodes[1].y, 3.f) && closeTo(d.nodes[2].y, 1.f));
}

static void testShapes() {
	for (int shape = 0; shape < SHAPE_COUNT; ++shape) {
		Curve c;
		c.setShape(shape);
		CHECK(c.count >= MIN_NODES && c.count <= MAX_NODES);
		for (int i = 0; i < 400; ++i) {
			float v = c.eval(i / 400.f, shapeCurveType(shape), 0, 0, 0);
			CHECK(std::isfinite(v) && v >= -5.001f && v <= 5.001f);
		}
	}
	Curve sine;
	sine.setShape(SHAPE_SINE);
	// Eight nodes: the spline is near a true sine wave.
	for (int i = 0; i < 100; ++i) {
		float p = i / 100.f;
		CHECK(closeTo(sine.eval(p, CURVE_SPLINE, 0, 0, 0), 5.f * (float) std::sin(2.0 * 3.14159265358979 * p), 0.2f));
	}
	Curve saw;
	saw.setShape(SHAPE_SAW);
	CHECK(closeTo(saw.eval(0.f, CURVE_LINEAR, 0, 0, 0), -5.f));
	CHECK(closeTo(saw.eval(0.5f, CURVE_LINEAR, 0, 0, 0), 0.f, 0.02f));
	Curve square;
	square.setShape(SHAPE_SQUARE);
	CHECK(closeTo(square.eval(0.25f, CURVE_STEP, 0, 0, 0), 5.f));
	CHECK(closeTo(square.eval(0.75f, CURVE_STEP, 0, 0, 0), -5.f));

	unsigned int state = 12345u;
	for (int n = 0; n < 50; ++n) {
		Curve r;
		r.randomize(state);
		CHECK(r.count >= 4 && r.count <= 10);
		for (int i = 1; i < r.count; ++i)
			CHECK(r.nodes[i].x > r.nodes[i - 1].x);
	}
}

static void testClip() {
	CHECK(closeTo(clip(3.f, CLIP_HARD), 3.f));
	CHECK(closeTo(clip(7.f, CLIP_HARD), 5.f));
	CHECK(closeTo(clip(-7.f, CLIP_HARD), -5.f));
	CHECK(clip(7.f, CLIP_SOFT) < 5.f && clip(7.f, CLIP_SOFT) > 4.f);
	CHECK(closeTo(clip(0.1f, CLIP_SOFT), 0.1f, 1e-3f));
	CHECK(closeTo(clip(7.f, CLIP_FOLD), 3.f));
	CHECK(closeTo(clip(-7.f, CLIP_FOLD), -3.f));
	CHECK(closeTo(clip(12.f, CLIP_FOLD), -2.f));
	CHECK(closeTo(clip(3.f, CLIP_FOLD), 3.f));
	CHECK(closeTo(clip(7.f, CLIP_WRAP), -3.f));
	CHECK(closeTo(clip(-7.f, CLIP_WRAP), 3.f));
	CHECK(closeTo(clip(5.f, CLIP_WRAP), 5.f));
	for (int mode = 0; mode < CLIP_MODES; ++mode) {
		for (float v = -40.f; v <= 40.f; v += 0.37f) {
			float out = clip(v, mode);
			CHECK(out >= -5.0001f && out <= 5.0001f);
		}
		CHECK(std::isfinite(clip(NAN, mode)));
		CHECK(std::isfinite(clip(INFINITY, mode)));
	}
}

static void testQuantizer() {
	CHECK(closeTo(quantize(0.37f, 0, 0), 0.37f));              // off
	CHECK(closeTo(quantize(0.37f, 1, 0), 4.f / 12.f));         // chromatic: E
	CHECK(closeTo(quantize(1.f / 12.f, 2, 0), 0.f) || closeTo(quantize(1.f / 12.f, 2, 0), 2.f / 12.f));  // C# is not in C major
	CHECK(closeTo(quantize(3.2f / 12.f, 2, 0), 4.f / 12.f));   // C major: D# goes to E
	CHECK(closeTo(quantize(3.2f / 12.f, 3, 0), 3.f / 12.f));   // C minor: D# is in the scale
	CHECK(closeTo(quantize(-1.f + 0.01f, 2, 0), -1.f));        // negative voltages
	CHECK(closeTo(quantize(1.f / 12.f, 2, 1), 1.f / 12.f));    // C# major: C# is the root
	for (int scale = 1; scale < SCALE_COUNT; ++scale) {
		for (float v = -5.f; v <= 5.f; v += 0.013f) {
			float q = quantize(v, scale, 3);
			CHECK(std::fabs(q - v) <= 3.f / 12.f + 1e-4f);
			CHECK(closeTo(q * 12.f, std::floor(q * 12.f + 0.5f), 1e-3f));
		}
	}
	CHECK(voltsToNote(0.f) == "C4");
	CHECK(voltsToNote(1.f / 12.f) == "C#4");
	CHECK(voltsToNote(-1.f / 12.f) == "B3");
	CHECK(voltsToNote(1.f) == "C5");
}

// Plays `samples` samples and counts the gate and end-of-cycle rising edges.
struct Run {
	int gateEdges = 0;
	int eocEdges = 0;
	int gateHighSamples = 0;
};

static Run play(Player& player, const Curve& curve, double delta, bool loop, int samples, float sampleTime = 1.f / 48000.f) {
	Run run;
	bool lastGate = player.gate, lastEoc = player.eoc;
	for (int i = 0; i < samples; ++i) {
		player.process(curve, delta, loop, sampleTime);
		if (player.gate && !lastGate)
			run.gateEdges++;
		if (player.eoc && !lastEoc)
			run.eocEdges++;
		if (player.gate)
			run.gateHighSamples++;
		lastGate = player.gate;
		lastEoc = player.eoc;
	}
	return run;
}

static void testPlayerLoop() {
	Curve c;  // four trigger nodes
	Player player;
	// 1 Hz at 48 kHz: one cycle is 48000 samples. Stop a small time before the end of the cycle.
	Run run = play(player, c, 1.0 / 48000.0, true, 47990);
	CHECK(run.gateEdges == 4);
	CHECK(run.gateHighSamples >= 4 * 47 && run.gateHighSamples <= 4 * 49);  // 1 ms each
	CHECK(run.eocEdges == 0);
	run = play(player, c, 1.0 / 48000.0, true, 48000 * 3);
	CHECK(run.gateEdges == 12);
	CHECK(run.eocEdges == 3);
	CHECK(player.running);
}

static void testPlayerGateModes() {
	Curve c;
	c.nodes[0].gate = GATE_HOLD;     // high for the first quarter
	c.nodes[1].gate = GATE_OFF;
	c.nodes[2].gate = GATE_TRIGGER;
	c.nodes[3].gate = GATE_OFF;
	Player player;
	Run run = play(player, c, 1.0 / 48000.0, true, 47990);
	CHECK(run.gateEdges == 2);
	CHECK(run.gateHighSamples > 12000 && run.gateHighSamples < 12000 + 60);

	// Step voltage follows the last node.
	Player p2;
	play(p2, c, 1.0 / 48000.0, true, 100);
	CHECK(closeTo(p2.stepY, 0.f));
	play(p2, c, 1.0 / 48000.0, true, 13000);
	CHECK(closeTo(p2.stepY, 5.f));
	play(p2, c, 1.0 / 48000.0, true, 24000);
	CHECK(closeTo(p2.stepY, -5.f));

	// Two gates that touch: the output goes low for a short time between them.
	Curve d;
	for (int i = 0; i < d.count; ++i)
		d.nodes[i].gate = GATE_HOLD;
	Player p3;
	run = play(p3, d, 1.0 / 48000.0, true, 47990);
	CHECK(run.gateEdges == 4);
	CHECK(run.gateHighSamples > 48000 - 4 * 60 && run.gateHighSamples < 48000);
}

static void testPlayerOneShot() {
	Curve c;
	Player player;
	// Loop off: nothing plays until a restart.
	Run run = play(player, c, 1.0 / 4800.0, false, 10000);
	CHECK(run.gateEdges == 0 && run.eocEdges == 0);
	CHECK(!player.running);
	CHECK(closeTo(wrapPhase(player.phase), 0.f));

	player.restart();
	run = play(player, c, 1.0 / 4800.0, false, 4000);
	CHECK(player.running);
	CHECK(run.gateEdges == 4);
	run = play(player, c, 1.0 / 4800.0, false, 2000);
	CHECK(!player.running);
	CHECK(run.eocEdges == 1);
	CHECK(run.gateEdges == 0);   // the first node gives no gate at the end
	CHECK(player.phase == 1.0);
	CHECK(!player.gate);

	// A restart in the middle of a cycle starts again from the beginning.
	player.restart();
	play(player, c, 1.0 / 4800.0, false, 1000);
	player.restart();
	CHECK(player.phase == 0.0);
	run = play(player, c, 1.0 / 4800.0, false, 6000);
	CHECK(run.gateEdges == 4 && run.eocEdges == 1);

	// Loop on from the stopped state starts at the beginning.
	run = play(player, c, 1.0 / 4800.0, true, 10);
	CHECK(player.running && player.phase < 0.01);
	CHECK(run.gateEdges == 1);
}

static void testEndOfCycleRounding() {
	// A position immediately before the end of the cycle is not the start of the next cycle.
	CHECK(wrapPhase(0.99999999999) < 1.f);
	CHECK(wrapPhase(0.99999999999) > 0.9f);
	CHECK(wrapPhase(1.0) == 0.f);
	CHECK(wrapPhase(-0.25) == 0.75f);
	// One-shot at many speeds: each cycle gives each node one gate, and no more.
	Curve c;
	for (int n = 3; n < 400; n += 7) {
		Player player;
		player.restart();
		// The sample time is long, so each trigger pulse is one sample.
		Run run = play(player, c, 1.0 / (n * 16.0), false, n * 16 + 200, 2e-3f);
		CHECK(run.gateEdges == 4);
		CHECK(run.eocEdges == 1);
	}
}

static void testPlayerStartBeforeFirstNode() {
	Curve c;
	c.count = 2;
	c.set(0, 0.25f, 1.f, GATE_TRIGGER);
	c.set(1, 0.75f, 2.f, GATE_TRIGGER);
	c.sanitize();
	Player player;
	player.restart();
	// The first 20 % of the cycle is before the first node: no gate.
	Run run = play(player, c, 1.0 / 1000.0, false, 200, 1.f / 1000.f);
	CHECK(run.gateEdges == 0);
	CHECK(closeTo(player.stepY, 2.f));
	run = play(player, c, 1.0 / 1000.0, false, 900, 1.f / 1000.f);
	CHECK(run.gateEdges == 2);
}

static void testClockFollower() {
	ClockFollower clock;
	const double dt = 1.0 / 48000.0;
	CHECK(clock.frequency(ratio(RATIO_UNITY)) == 0.0);
	// Pulses each 0.5 s (120 BPM).
	for (int pulse = 0; pulse < 4; ++pulse) {
		clock.pulse();
		for (int i = 0; i < 24000; ++i)
			clock.tick(dt);
	}
	CHECK(std::fabs(clock.period - 0.5) < 1e-6);
	CHECK(std::fabs(clock.frequency(ratio(RATIO_UNITY)) - 2.0) < 1e-5);
	CHECK(std::fabs(clock.frequency(ratio(RATIO_UNITY + 1)) - 4.0) < 1e-5);   // x2
	CHECK(std::fabs(clock.frequency(ratio(RATIO_UNITY - 3)) - 0.5) < 1e-5);   // /4
	CHECK(std::string(ratio(RATIO_UNITY - 3).label) == "/4");
	CHECK(clock.pulses == 3);
	// With /4, pulse 3 is three quarters of the way through the cycle.
	CHECK(std::fabs(clock.expectedPhase(ratio(RATIO_UNITY - 3)) - 0.75) < 1e-9);
	CHECK(clock.expectedPhase(ratio(RATIO_UNITY + 2)) == 0.0);
	// The clock stops: the frequency goes to 0.
	for (int i = 0; i < 48000; ++i)
		clock.tick(dt);
	CHECK(clock.frequency(ratio(RATIO_UNITY)) == 0.0);
	// A restart, then a pulse, is pulse 0.
	clock.restart();
	clock.pulse();
	CHECK(clock.pulses == 0);
	// A pulse immediately before a restart is also pulse 0.
	clock.pulse();
	clock.tick(dt);
	clock.restart();
	CHECK(clock.pulses == 0);
}

static void testDecimator() {
	Decimator4 decimator;
	float in[4] = {1.f, 1.f, 1.f, 1.f};
	float out = 0.f;
	for (int i = 0; i < 20; ++i)
		out = decimator.process(in);
	CHECK(closeTo(out, 1.f, 1e-5f));  // a constant voltage stays the same
	// A signal at the limit of the oversampled rate does not come through.
	float alt[4] = {1.f, -1.f, 1.f, -1.f};
	for (int i = 0; i < 20; ++i)
		out = decimator.process(alt);
	CHECK(std::fabs(out) < 1e-3f);
}

int main() {
	testDefaultCurve();
	testSplineIsSmoothAndClosed();
	testTensionContinuityBias();
	testEditing();
	testNodeCount();
	testSanitize();
	testShapes();
	testClip();
	testQuantizer();
	testPlayerLoop();
	testPlayerGateModes();
	testPlayerOneShot();
	testEndOfCycleRounding();
	testPlayerStartBeforeFirstNode();
	testClockFollower();
	testDecimator();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("SplineLab engine tests passed\n");
	return 0;
}
