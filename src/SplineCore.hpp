#pragma once

// SplineLab engine: a curve of 2 to 16 nodes that plays as a loop.
// This file uses no Rack code, so the tests can run without Rack (make test).
//
// X is time, as a part of one cycle (0 to 1). Y is voltage (-5 V to +5 V).
// The curve is a closed loop: after the last node it goes back to the first node.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace splinelab {

static const int MAX_NODES = 16;
static const int MIN_NODES = 2;
// Smallest distance in time between two nodes, as a part of the cycle.
static const float MIN_GAP = 0.002f;
static const float Y_LIMIT = 5.f;
// Length of a trigger pulse, and of the low time between two gates that touch.
static const float PULSE_SECONDS = 1e-3f;

template <typename T>
inline T clampValue(T value, T low, T high) {
	return value < low ? low : (value > high ? high : value);
}

inline float finiteOr(float value, float fallback) {
	return std::isfinite(value) ? value : fallback;
}

// Part of the cycle, 0 (included) to 1 (not included).
inline float wrapPhase(double phase) {
	if (!std::isfinite(phase))
		return 0.f;
	float wrapped = (float) (phase - std::floor(phase));
	// A position immediately before the end can round up to 1. It is still before the end.
	return wrapped >= 1.f ? 0.99999994f : wrapped;
}

// ---------------------------------------------------------------------------
// Nodes and curve
// ---------------------------------------------------------------------------

enum GateMode {
	GATE_OFF,      // the node gives no gate
	GATE_TRIGGER,  // a short pulse when the playhead gets to the node
	GATE_HOLD,     // high from this node until the playhead gets to the next node
	GATE_MODES
};

inline const char* gateModeName(int mode) {
	static const char* const names[GATE_MODES] = {"Off", "Trigger", "Gate"};
	return names[clampValue(mode, 0, GATE_MODES - 1)];
}

enum CurveType {
	CURVE_SPLINE,  // smooth curve; tension, continuity, and bias set the shape
	CURVE_LINEAR,  // straight lines between the nodes
	CURVE_STEP,    // each node holds its voltage until the next node
	CURVE_TYPES
};

struct Node {
	float x;
	float y;
	int gate;
};

enum Shape {
	SHAPE_SINE,
	SHAPE_TRIANGLE,
	SHAPE_SAW,
	SHAPE_SQUARE,
	SHAPE_ENVELOPE,
	SHAPE_SEQUENCE,
	SHAPE_COUNT
};

inline const char* shapeName(int shape) {
	static const char* const names[SHAPE_COUNT] = {"Sine", "Triangle", "Saw", "Square", "Envelope", "8-step sequence"};
	return names[clampValue(shape, 0, SHAPE_COUNT - 1)];
}

// The curve type that shows each shape correctly.
inline int shapeCurveType(int shape) {
	static const int types[SHAPE_COUNT] = {CURVE_SPLINE, CURVE_LINEAR, CURVE_LINEAR, CURVE_STEP, CURVE_LINEAR, CURVE_STEP};
	return types[clampValue(shape, 0, SHAPE_COUNT - 1)];
}

struct Curve {
	Node nodes[MAX_NODES];
	int count;

	Curve() {
		setDefault();
	}

	void set(int index, float x, float y, int gate) {
		nodes[index].x = x;
		nodes[index].y = y;
		nodes[index].gate = gate;
	}

	// Four nodes that make a shape almost the same as a sine wave.
	void setDefault() {
		count = 4;
		set(0, 0.00f, 0.f, GATE_TRIGGER);
		set(1, 0.25f, 5.f, GATE_TRIGGER);
		set(2, 0.50f, 0.f, GATE_TRIGGER);
		set(3, 0.75f, -5.f, GATE_TRIGGER);
		for (int i = count; i < MAX_NODES; ++i)
			set(i, 0.f, 0.f, GATE_OFF);
	}

	void setShape(int shape) {
		switch (shape) {
			case SHAPE_SINE: {
				count = 8;
				for (int i = 0; i < count; ++i)
					set(i, i / 8.f, 5.f * (float) std::sin(2.0 * 3.14159265358979323846 * i / 8.0), i == 0 ? GATE_TRIGGER : GATE_OFF);
			} break;
			case SHAPE_TRIANGLE: {
				count = 4;
				set(0, 0.00f, 0.f, GATE_TRIGGER);
				set(1, 0.25f, 5.f, GATE_OFF);
				set(2, 0.50f, 0.f, GATE_OFF);
				set(3, 0.75f, -5.f, GATE_OFF);
			} break;
			case SHAPE_SAW: {
				count = 2;
				set(0, 0.f, -5.f, GATE_TRIGGER);
				set(1, 1.f - MIN_GAP, 5.f, GATE_OFF);
			} break;
			case SHAPE_SQUARE: {
				count = 2;
				set(0, 0.0f, 5.f, GATE_HOLD);
				set(1, 0.5f, -5.f, GATE_OFF);
			} break;
			case SHAPE_ENVELOPE: {
				count = 5;
				set(0, 0.00f, 0.f, GATE_HOLD);
				set(1, 0.08f, 5.f, GATE_HOLD);
				set(2, 0.30f, 2.5f, GATE_HOLD);
				set(3, 0.65f, 2.f, GATE_OFF);
				set(4, 0.95f, 0.f, GATE_OFF);
			} break;
			case SHAPE_SEQUENCE:
			default: {
				// One octave of a major scale, when the STEP range is 1 V.
				static const float notes[8] = {0.f, 2.f, 4.f, 7.f, 9.f, 7.f, 4.f, 2.f};
				count = 8;
				for (int i = 0; i < count; ++i)
					set(i, i / 8.f, notes[i] * 5.f / 12.f, GATE_HOLD);
			} break;
		}
		sanitize();
	}

	// Random nodes. `state` is the state of a small random number generator.
	void randomize(unsigned int& state) {
		count = 4 + (int) (nextRandom(state) * 7.f);
		count = clampValue(count, MIN_NODES, MAX_NODES);
		for (int i = 0; i < count; ++i) {
			float x = (i + 0.15f + 0.7f * nextRandom(state)) / count;
			float y = (nextRandom(state) * 2.f - 1.f) * Y_LIMIT;
			set(i, i == 0 ? 0.f : x, y, GATE_TRIGGER);
		}
		sanitize();
	}

	static float nextRandom(unsigned int& state) {
		state = state * 1664525u + 1013904223u;
		return ((state >> 8) & 0xffffffu) / 16777216.f;
	}

	// Makes all values legal: the count, the ranges, the order, and the distance between nodes.
	void sanitize() {
		count = clampValue(count, MIN_NODES, MAX_NODES);
		for (int i = 0; i < count; ++i) {
			nodes[i].x = clampValue(finiteOr(nodes[i].x, 0.f), 0.f, 1.f - MIN_GAP);
			nodes[i].y = clampValue(finiteOr(nodes[i].y, 0.f), -Y_LIMIT, Y_LIMIT);
			nodes[i].gate = clampValue(nodes[i].gate, 0, GATE_MODES - 1);
		}
		std::stable_sort(nodes, nodes + count, compareX);
		for (int i = 1; i < count; ++i)
			nodes[i].x = std::max(nodes[i].x, nodes[i - 1].x + MIN_GAP);
		nodes[count - 1].x = std::min(nodes[count - 1].x, 1.f - MIN_GAP);
		for (int i = count - 2; i >= 0; --i)
			nodes[i].x = std::min(nodes[i].x, nodes[i + 1].x - MIN_GAP);
		for (int i = count; i < MAX_NODES; ++i)
			set(i, 0.f, 0.f, GATE_OFF);
	}

	static bool compareX(const Node& a, const Node& b) {
		return a.x < b.x;
	}

	// Limits of X for a node: a node cannot go past the nodes beside it.
	float minX(int index) const {
		return index > 0 ? nodes[index - 1].x + MIN_GAP : 0.f;
	}
	float maxX(int index) const {
		return index < count - 1 ? nodes[index + 1].x - MIN_GAP : 1.f - MIN_GAP;
	}

	void move(int index, float x, float y) {
		if (index < 0 || index >= count)
			return;
		nodes[index].x = clampValue(finiteOr(x, nodes[index].x), minX(index), maxX(index));
		nodes[index].y = clampValue(finiteOr(y, nodes[index].y), -Y_LIMIT, Y_LIMIT);
	}

	// Adds a node. Gives the index of the new node, or -1 if there is no space.
	int add(float x, float y, int gate) {
		if (count >= MAX_NODES)
			return -1;
		x = clampValue(finiteOr(x, 0.f), 0.f, 1.f - MIN_GAP);
		int index = 0;
		while (index < count && nodes[index].x <= x)
			++index;
		float low = index > 0 ? nodes[index - 1].x + MIN_GAP : 0.f;
		float high = index < count ? nodes[index].x - MIN_GAP : 1.f - MIN_GAP;
		if (low > high)
			return -1;
		for (int i = count; i > index; --i)
			nodes[i] = nodes[i - 1];
		++count;
		set(index, clampValue(x, low, high), clampValue(finiteOr(y, 0.f), -Y_LIMIT, Y_LIMIT), clampValue(gate, 0, GATE_MODES - 1));
		return index;
	}

	bool remove(int index) {
		if (count <= MIN_NODES || index < 0 || index >= count)
			return false;
		for (int i = index; i < count - 1; ++i)
			nodes[i] = nodes[i + 1];
		--count;
		set(count, 0.f, 0.f, GATE_OFF);
		return true;
	}

	// The node that the playhead passed last. Before the first node, that is the last node
	// of the cycle before.
	int segment(float phase) const {
		int found = count - 1;
		for (int i = 0; i < count; ++i) {
			if (nodes[i].x <= phase)
				found = i;
			else
				break;
		}
		return found;
	}

	// Rise per cycle of the straight line from node `from` to the node after it.
	float slope(int from) const {
		int to = (from + 1) % count;
		float width = nodes[to].x - nodes[from].x;
		if (to <= from)
			width += 1.f;
		return (nodes[to].y - nodes[from].y) / std::max(width, MIN_GAP);
	}

	// Voltage of the curve at `phase` (0 to 1). The spline is a Kochanek-Bartels spline:
	//   tension     0 = normal, +1 = tight (flat at the nodes), -1 = loose (large bends)
	//   continuity  0 = smooth, -1 = a sharp corner at each node (straight lines),
	//               +1 = a corner in the opposite direction
	//   bias        0 = even, other values lean the bend to before or after each node
	// The result can be more than 5 V or less than -5 V. The caller applies the clip mode.
	float eval(float phase, int type, float tension, float continuity, float bias) const {
		int i = segment(phase);
		int j = (i + 1) % count;
		float x0 = nodes[i].x;
		float x1 = nodes[j].x;
		if (j <= i)
			x1 += 1.f;
		if (phase < x0)
			phase += 1.f;
		float y0 = nodes[i].y;
		float y1 = nodes[j].y;
		if (type == CURVE_STEP)
			return y0;
		float width = std::max(x1 - x0, MIN_GAP);
		float u = clampValue((phase - x0) / width, 0.f, 1.f);
		if (type == CURVE_LINEAR)
			return y0 + (y1 - y0) * u;

		float before = slope((i + count - 1) % count);
		float here = slope(i);
		float after = slope(j);
		float t = 1.f - tension;
		// Slope when the curve goes out of node i, and when it comes in to node j.
		float out = t * 0.5f * ((1.f + bias) * (1.f + continuity) * before + (1.f - bias) * (1.f - continuity) * here);
		float in = t * 0.5f * ((1.f + bias) * (1.f - continuity) * here + (1.f - bias) * (1.f + continuity) * after);
		float u2 = u * u;
		float u3 = u2 * u;
		return (2.f * u3 - 3.f * u2 + 1.f) * y0
			+ (u3 - 2.f * u2 + u) * width * out
			+ (-2.f * u3 + 3.f * u2) * y1
			+ (u3 - u2) * width * in;
	}

	// Adds a node in the middle of the widest space between two nodes. The new node is on
	// the curve, so the shape stays almost the same. Gives the index of the new node, or -1.
	int addInWidestGap(int type, float tension, float continuity, float bias) {
		if (count >= MAX_NODES)
			return -1;
		int best = 0;
		float bestWidth = -1.f;
		for (int i = 0; i < count; ++i) {
			float width = (i + 1 < count ? nodes[i + 1].x : nodes[0].x + 1.f) - nodes[i].x;
			if (width > bestWidth + 1e-6f) {
				bestWidth = width;
				best = i;
			}
		}
		float x = nodes[best].x + bestWidth / 2.f;
		if (x > 1.f - MIN_GAP)
			x = std::max(x - 1.f, 0.f);
		float y = clampValue(eval(x, type, tension, continuity, bias), -Y_LIMIT, Y_LIMIT);
		return add(x, y, nodes[best].gate);
	}

	// Removes the node that has the least space around it. If all nodes have the same
	// space, this is the last node.
	bool removeFromNarrowestGap() {
		if (count <= MIN_NODES)
			return false;
		int best = count - 1;
		float bestSpan = 1e9f;
		for (int i = 0; i < count; ++i) {
			float before = i > 0 ? nodes[i - 1].x : nodes[count - 1].x - 1.f;
			float after = i + 1 < count ? nodes[i + 1].x : nodes[0].x + 1.f;
			if (after - before < bestSpan + 1e-6f) {
				bestSpan = after - before;
				best = i;
			}
		}
		return remove(best);
	}

	// Adds or removes nodes until there are `target` nodes.
	void setCount(int target, int type, float tension, float continuity, float bias) {
		target = clampValue(target, MIN_NODES, MAX_NODES);
		while (count < target && addInWidestGap(type, tension, continuity, bias) >= 0) {}
		while (count > target && removeFromNarrowestGap()) {}
	}

	// Puts the nodes at equal distances in time. The voltages and the gates do not change.
	void spaceEvenly() {
		for (int i = 0; i < count; ++i)
			nodes[i].x = (float) i / count;
		sanitize();
	}
};

// ---------------------------------------------------------------------------
// Clip modes: what happens to a voltage that is outside -5 V to +5 V
// ---------------------------------------------------------------------------

enum ClipMode {
	CLIP_HARD,  // flat at the limit
	CLIP_SOFT,  // round at the limit
	CLIP_FOLD,  // goes back in the opposite direction
	CLIP_WRAP,  // comes in again at the opposite limit
	CLIP_MODES
};

inline const char* clipModeName(int mode) {
	static const char* const names[CLIP_MODES] = {"Hard", "Soft", "Fold", "Wrap"};
	return names[clampValue(mode, 0, CLIP_MODES - 1)];
}

inline float clip(float volts, int mode) {
	volts = clampValue(finiteOr(volts, 0.f), -1000.f, 1000.f);
	switch (mode) {
		case CLIP_SOFT:
			return Y_LIMIT * std::tanh(volts / Y_LIMIT);
		case CLIP_FOLD: {
			float v = std::fmod(volts + Y_LIMIT, 4.f * Y_LIMIT);
			if (v < 0.f)
				v += 4.f * Y_LIMIT;
			if (v > 2.f * Y_LIMIT)
				v = 4.f * Y_LIMIT - v;
			return v - Y_LIMIT;
		}
		case CLIP_WRAP: {
			if (volts >= -Y_LIMIT && volts <= Y_LIMIT)
				return volts;
			float v = std::fmod(volts + Y_LIMIT, 2.f * Y_LIMIT);
			if (v < 0.f)
				v += 2.f * Y_LIMIT;
			return v - Y_LIMIT;
		}
		case CLIP_HARD:
		default:
			return clampValue(volts, -Y_LIMIT, Y_LIMIT);
	}
}

// ---------------------------------------------------------------------------
// Quantizer for the STEP output
// ---------------------------------------------------------------------------

struct ScaleDefinition {
	const char* name;
	// Bit n is set if the note n semitones above the root is in the scale.
	int mask;
};

static const int SCALE_COUNT = 10;

inline const ScaleDefinition& scaleDefinition(int index) {
	static const ScaleDefinition scales[SCALE_COUNT] = {
		{"Off", 0},
		{"Chromatic", 0xfff},
		{"Major", 0xab5},             // 0 2 4 5 7 9 11
		{"Minor", 0x5ad},             // 0 2 3 5 7 8 10
		{"Dorian", 0x6ad},            // 0 2 3 5 7 9 10
		{"Mixolydian", 0x6b5},        // 0 2 4 5 7 9 10
		{"Major pentatonic", 0x295},  // 0 2 4 7 9
		{"Minor pentatonic", 0x4a9},  // 0 3 5 7 10
		{"Blues", 0x4e9},             // 0 3 5 6 7 10
		{"Whole tone", 0x555}         // 0 2 4 6 8 10
	};
	return scales[clampValue(index, 0, SCALE_COUNT - 1)];
}

inline const char* noteName(int semitone) {
	static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return names[((semitone % 12) + 12) % 12];
}

// Nearest note of the scale, in volts (1 V per octave, 0 V = C).
inline float quantize(float volts, int scale, int root) {
	volts = finiteOr(volts, 0.f);
	int mask = scaleDefinition(scale).mask;
	if (mask == 0)
		return volts;
	float semitones = volts * 12.f;
	int center = (int) std::floor(semitones + 0.5f);
	int best = center;
	float bestDistance = 1e9f;
	for (int n = center - 6; n <= center + 6; ++n) {
		int degree = (((n - root) % 12) + 12) % 12;
		if (!(mask & (1 << degree)))
			continue;
		float distance = std::fabs(semitones - n);
		if (distance < bestDistance) {
			bestDistance = distance;
			best = n;
		}
	}
	return best / 12.f;
}

// Name of a note voltage, for example "C#4". 0 V is C4.
inline std::string voltsToNote(float volts) {
	int semitones = (int) std::floor(finiteOr(volts, 0.f) * 12.f + 0.5f);
	int octave = 4 + (int) std::floor(semitones / 12.f);
	return std::string(noteName(semitones)) + std::to_string(octave);
}

// Range of the STEP output: a node at +5 V gives this voltage.
static const int STEP_RANGE_COUNT = 3;
inline float stepRangeVolts(int index) {
	static const float volts[STEP_RANGE_COUNT] = {1.f, 2.f, 5.f};
	return volts[clampValue(index, 0, STEP_RANGE_COUNT - 1)];
}

// ---------------------------------------------------------------------------
// Clock ratios: speed of the cycle in relation to the clock
// ---------------------------------------------------------------------------

static const int RATIO_COUNT = 13;
static const int RATIO_UNITY = 6;
// Number of clock pulses after which all divided ratios are at the start of a cycle again.
static const int RATIO_COUNT_WRAP = 96;

struct Ratio {
	const char* label;
	int multiply;
	int divide;
};

inline const Ratio& ratio(int index) {
	static const Ratio ratios[RATIO_COUNT] = {
		{"/32", 1, 32}, {"/16", 1, 16}, {"/8", 1, 8}, {"/4", 1, 4}, {"/3", 1, 3}, {"/2", 1, 2},
		{"x1", 1, 1},
		{"x2", 2, 1}, {"x3", 3, 1}, {"x4", 4, 1}, {"x8", 8, 1}, {"x16", 16, 1}, {"x32", 32, 1}
	};
	return ratios[clampValue(index, 0, RATIO_COUNT - 1)];
}

// Measures the clock and tells where in the cycle the playhead must be on each pulse.
struct ClockFollower {
	double period = 0.0;        // seconds between the last two pulses; 0 = not known
	double sincePulse = 1e9;    // seconds since the last pulse
	int pulses = -1;            // pulses since the last restart; -1 = none

	// A restart (SYNC). A pulse that came less than 1 ms before is pulse 0 of the new cycle.
	void restart() {
		pulses = sincePulse < PULSE_SECONDS ? 0 : -1;
	}

	void tick(double sampleTime) {
		if (sincePulse < 1e8)
			sincePulse += sampleTime;
	}

	void pulse() {
		if (sincePulse < 60.0 && sincePulse > 0.0)
			period = sincePulse;
		sincePulse = 0.0;
		pulses = (pulses + 1) % RATIO_COUNT_WRAP;
	}

	// Cycles per second. 0 while the period is not known or the clock is stopped.
	double frequency(const Ratio& r) const {
		if (period <= 0.0 || sincePulse > 2.0 * period + 0.01)
			return 0.0;
		return (double) r.multiply / (r.divide * period);
	}

	// Part of the cycle where the playhead must be at the last pulse.
	double expectedPhase(const Ratio& r) const {
		if (pulses < 0)
			return 0.0;
		return (double) (pulses % r.divide) / r.divide;
	}
};

// ---------------------------------------------------------------------------
// Player: moves the playhead and makes the gate, step, and end-of-cycle signals
// ---------------------------------------------------------------------------

struct Player {
	double phase = 1.0;       // 0 to 1; 1 = at the end, stopped
	bool running = false;
	int node = -1;            // the node that the playhead passed last; -1 = none
	float stepY = 0.f;        // voltage of that node
	float triggerTime = 0.f;  // remaining time of the trigger pulse
	float gapTime = 0.f;      // remaining low time before a gate that touches the gate before
	float eocTime = 0.f;      // remaining time of the end-of-cycle pulse
	bool gate = false;
	bool eoc = false;
	double start = 1.0;       // phase before the movement of the last sample
	double moved = 0.0;       // phase movement of the last sample

	// Starts a cycle from the beginning.
	void restart() {
		phase = 0.0;
		running = true;
		node = -1;
		triggerTime = 0.f;
		gapTime = 0.f;
	}

	// Moves the playhead to a position. If this goes past a node, the next sample gives the
	// gate of that node.
	void jump(double position) {
		phase = clampValue(position, 0.0, 1.0);
	}

	// One sample. `delta` is the movement in cycles (frequency x sample time).
	void process(const Curve& curve, double delta, bool loop, float sampleTime) {
		if (loop && !running) {
			running = true;
			if (phase >= 1.0) {
				phase = 0.0;
				node = -1;
			}
		}
		moved = 0.0;
		start = phase;
		bool ended = false;
		if (running) {
			delta = clampValue(std::isfinite(delta) ? delta : 0.0, 0.0, 0.5);
			moved = delta;
			phase += delta;
			if (phase >= 1.0) {
				ended = true;
				if (loop) {
					phase -= std::floor(phase);
				}
				else {
					moved -= phase - 1.0;
					phase = 1.0;
					running = false;
				}
			}
		}
		if (ended)
			eocTime = PULSE_SECONDS;

		if (running) {
			int now = curve.segment(wrapPhase(phase));
			if (node < 0 && phase < curve.nodes[0].x) {
				// The cycle starts before the first node: no node gives a gate yet.
				node = now;
				stepY = curve.nodes[now].y;
			}
			else if (now != node) {
				bool wasHeld = node >= 0 && node < curve.count && curve.nodes[node].gate == GATE_HOLD;
				node = now;
				stepY = curve.nodes[now].y;
				if (curve.nodes[now].gate == GATE_TRIGGER)
					triggerTime = PULSE_SECONDS;
				// Two gates that touch get a short low time between them, so the second note starts.
				gapTime = (curve.nodes[now].gate == GATE_HOLD && wasHeld) ? PULSE_SECONDS : 0.f;
			}
			else if (node >= 0 && node < curve.count) {
				stepY = curve.nodes[node].y;
			}
		}
		else {
			node = -1;
			triggerTime = 0.f;
			gapTime = 0.f;
		}

		gate = false;
		if (triggerTime > 0.f) {
			gate = true;
			triggerTime -= sampleTime;
		}
		if (running && node >= 0 && node < curve.count && curve.nodes[node].gate == GATE_HOLD) {
			if (gapTime > 0.f)
				gapTime -= sampleTime;
			else
				gate = true;
		}
		eoc = eocTime > 0.f;
		if (eoc)
			eocTime -= sampleTime;
	}
};

// ---------------------------------------------------------------------------
// Decimator: makes one output sample from four samples at four times the sample rate.
// It removes most of the aliasing when the curve plays at audio rate.
// ---------------------------------------------------------------------------

struct Decimator4 {
	enum { OVERSAMPLE = 4, TAPS = 32 };
	float kernel[TAPS];
	float buffer[TAPS];
	int index;

	Decimator4() {
		const double pi = 3.14159265358979323846;
		const double cutoff = 0.9 * 0.5 / OVERSAMPLE;
		double sum = 0.0;
		for (int i = 0; i < TAPS; ++i) {
			double t = i - (TAPS - 1) / 2.0;
			double sinc = std::sin(2.0 * pi * cutoff * t) / (2.0 * pi * cutoff * t);
			double p = (double) i / (TAPS - 1);
			double window = 0.35875 - 0.48829 * std::cos(2.0 * pi * p) + 0.14128 * std::cos(4.0 * pi * p) - 0.01168 * std::cos(6.0 * pi * p);
			kernel[i] = (float) (sinc * window);
			sum += kernel[i];
		}
		for (int i = 0; i < TAPS; ++i)
			kernel[i] = (float) (kernel[i] / sum);
		reset();
	}

	void reset() {
		index = 0;
		for (int i = 0; i < TAPS; ++i)
			buffer[i] = 0.f;
	}

	// `in` has OVERSAMPLE samples, oldest first.
	float process(const float* in) {
		for (int i = 0; i < OVERSAMPLE; ++i) {
			buffer[index] = in[i];
			index = (index + 1) % TAPS;
		}
		float out = 0.f;
		for (int i = 0; i < TAPS; ++i)
			out += kernel[i] * buffer[(index + TAPS - 1 - i) % TAPS];
		return out;
	}
};

} // namespace splinelab
