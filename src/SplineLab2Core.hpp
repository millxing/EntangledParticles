#pragma once
#include "SplineCore.hpp"
#include <array>

namespace spline2 {
using namespace splinelab;
struct Route {
	float x = 0.f; // fraction of available travel toward the neighbor
	float y = 0.f; // volts
};
using Routes = std::array<Route, 4>;
using Amounts = std::array<float, 4>;

static const char* const names[] = {"Bend", "Pinch", "Hollow", "Teeth", "Fold", "Vowel"};
enum { PRESETS = sizeof(names) / sizeof(*names) };

struct Drawing {
	Curve base;
	Routes routes[MAX_NODES]{};

	void inserted(int i) {
		if (i < 0) return;
		for (int j = base.count - 1; j > i; --j) routes[j] = routes[j - 1];
		routes[i] = {};
	}
	void remove(int i) {
		if (!base.remove(i)) return;
		for (; i < base.count; ++i) routes[i] = routes[i + 1];
		routes[i] = {};
	}
	float gap(int i) const {
		return (i + 1 == base.count ? base.nodes[0].x + 1.f : base.nodes[i + 1].x) - base.nodes[i].x;
	}
	float travel(int i, float sign) const {
		float width = gap(sign < 0 ? (i ? i - 1 : base.count - 1) : i);
		return std::max(0.f, std::min(width * .9f, width - MIN_GAP));
	}

	// Resolve each gap independently. Only two nodes moving into the same
	// gap can compete. Share the remaining space in proportion to demand.
	// Keep the first node as phase origin so the seam can move freely.
	float morph(Curve& out, const Amounts& amount) const {
		out.count = base.count;
		float dx[MAX_NODES];
		for (int i = 0; i < base.count; ++i) {
			float x = 0, y = base.nodes[i].y;
			for (int k = 0; k < 4; ++k) {
				x += routes[i][k].x * amount[k];
				y += routes[i][k].y * amount[k];
			}
			dx[i] = clampValue(x, -1.f, 1.f) * travel(i, x);
			out.nodes[i].y = clampValue(y, -5.f, 5.f);
		}
		for (int i = 0; i < base.count; ++i) {
			int j = (i + 1) % base.count;
			float demand = dx[i] - dx[j];
			float space = std::max(0.f, gap(i) - MIN_GAP);
			if (dx[i] > 0 && dx[j] < 0 && demand > space) {
				float scale = space / demand;
				dx[i] *= scale;
				dx[j] *= scale;
			}
		}
		float origin = base.nodes[0].x + dx[0];
		out.nodes[0].x = 0.f;
		for (int i = 1; i < base.count; ++i)
			out.nodes[i].x = base.nodes[i].x + dx[i] - origin;
		return origin;
	}

	void preset(int p) {
		static const float levels[PRESETS][8] = {
			{0,5,0,-5}, {0,2.5,5,2.5,0,-2.5,-5,-2.5},
			{0,5,5,5,0,-5,-5,-5}, {0,5,-2,4,-3,3,-5,2},
			{0,3.5,5,3.5,0,-3.5,-5,-3.5}, {0,5,-3,2,-1,1,-4,-2}
		};
		base.count = p == 0 ? 4 : 8;
		for (int i = 0; i < base.count; ++i) {
			base.set(i, float(i) / base.count, levels[p][i], GATE_OFF);
			routes[i] = {};
			bool first = i < base.count / 2;
			routes[i][0].x = (i % 2) ? (first ? 1 : -1) : 0;
			routes[i][1].y = levels[p][i] < 0 ? 3 - levels[p][i] : 0;
			routes[i][2].x = (i % 2) ? 0 : (first ? -1 : 1);
			routes[i][3].y = (i % 2) ? 0 : (first ? 5 : -5);
			if (p == 1) routes[i][0].x = i == 0 || i == 4 ? 0 : (first ? 1 : -1);
			if (p == 2) routes[i][0].x = i == 1 || i == 5 ? 1 : i == 3 || i == 7 ? -1 : 0;
			if (p == 3) routes[i][0].y = (i % 2 ? -3 : 3) - levels[p][i];
			if (p == 4) routes[i][0].y = i == 2 ? -10 : i == 6 ? 10 : 0;
			if (p == 5) routes[i][0].x = i % 2 ? -1 : .65f;
		}
	}
};

// Limit the tangents of a smooth segment to avoid large overshoots
// when a pair of nodes pinches together.
inline float sample(const Curve& wave, float phase, int type, float tension) {
	if (type != CURVE_SPLINE) return wave.eval(phase, type, 0, 0, 0);
	int i = wave.segment(phase), j = (i + 1) % wave.count;
	float width = wave.nodes[j].x + (j == 0 ? 1.f : 0.f) - wave.nodes[i].x;
	float u = (phase - wave.nodes[i].x) / width;
	float a = wave.nodes[i].y, b = wave.nodes[j].y;
	float slope = (b - a) / width;
	auto tangent = [=](float other) {
		if (slope * other <= 0) return 0.f;
		return (1.f - tension) * width * 2.f * slope * other / (slope + other);
	};
	float left = tangent(wave.slope(i == 0 ? wave.count - 1 : i - 1));
	float right = tangent(wave.slope(j));
	return a + u * u * (3 - 2 * u) * (b - a) + u * (1 - u) * ((1 - u) * left - u * right);
}
}
