// Tests of the Haas engine (HaasCore.hpp). Run with: make test

#include "HaasCore.hpp"
#include <cstdio>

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

// Sends an impulse at sample 0 through a delay of `samples` (no smoothing) and gives the output.
static std::vector<float> impulse(float samples, int length) {
	haas::DelayLine line;
	line.resize(haas::MAX_MS * 0.001f * RATE);
	std::vector<float> out;
	for (int i = 0; i < length; ++i)
		out.push_back(line.process(i == 0 ? 1.f : 0.f, samples, 0.f));
	return out;
}

int main() {
	// Delay time: knob + CV x depth, 10 V = 50 ms, limits 0 and 50 ms.
	CHECK(closeTo(haas::delayMs(20.f, 0.f, 1.f), 20.f));
	CHECK(closeTo(haas::delayMs(20.f, 5.f, 1.f), 45.f));
	CHECK(closeTo(haas::delayMs(20.f, -5.f, 1.f), 0.f));
	CHECK(closeTo(haas::delayMs(20.f, 5.f, 0.f), 20.f));
	CHECK(closeTo(haas::delayMs(20.f, 1.f, 0.5f), 22.5f));
	CHECK(closeTo(haas::delayMs(40.f, 10.f, 1.f), 50.f));
	CHECK(closeTo(haas::delayMs(20.f, NAN, 1.f), 20.f));

	// Zero delay: the output is the input.
	{
		std::vector<float> out = impulse(0.f, 10);
		CHECK(closeTo(out[0], 1.f));
		for (int i = 1; i < 10; ++i)
			CHECK(closeTo(out[i], 0.f));
	}
	// Whole-sample delay: the impulse comes out at that sample only.
	{
		std::vector<float> out = impulse(960.f, 2000);
		for (int i = 0; i < 2000; ++i)
			CHECK(closeTo(out[i], i == 960 ? 1.f : 0.f));
	}
	// Maximum delay (50 ms at 48 kHz = 2400 samples), and the limit at the buffer size.
	{
		std::vector<float> out = impulse(2400.f, 2600);
		CHECK(closeTo(out[2400], 1.f));
		haas::DelayLine line;
		line.resize(2400.f);
		CHECK(line.capacity() >= 2400.f);
		float far = 0.f;
		for (int i = 0; i < 20000; ++i)
			far += std::fabs(line.process(i == 0 ? 1.f : 0.f, 1e9f, 0.f));
		CHECK(std::isfinite(far));
	}
	// Half-sample delay: the energy is in samples 0 and 1 (Catmull-Rom splits it), and a DC level passes unchanged.
	{
		std::vector<float> out = impulse(10.5f, 20);
		CHECK(closeTo(out[10], 0.5625f));
		CHECK(closeTo(out[11], 0.5625f));
		haas::DelayLine line;
		line.resize(4800.f);
		float last = 0.f;
		for (int i = 0; i < 100; ++i)
			last = line.process(3.f, 7.3f, 0.f);
		CHECK(closeTo(last, 3.f));
	}
	// A delay under one sample stays between the input and the sample before it.
	{
		haas::DelayLine line;
		line.resize(4800.f);
		line.process(0.f, 0.25f, 0.f);
		float y = line.process(4.f, 0.25f, 0.f);
		CHECK(y > 2.5f && y < 4.01f);
	}
	// Smoothing: the first sample jumps to the target, a later change glides.
	{
		haas::DelayLine line;
		line.resize(4800.f);
		float k = haas::smoothingFor(RATE);
		CHECK(k > 0.99f && k < 1.f);
		line.process(0.f, 960.f, k);
		CHECK(closeTo(line.delay, 960.f));
		line.process(0.f, 0.f, k);
		CHECK(line.delay > 900.f);
		for (int i = 0; i < (int) (0.1f * RATE); ++i)
			line.process(0.f, 0.f, k);
		CHECK(line.delay < 1.f);
	}
	// reset() clears the buffer.
	{
		haas::DelayLine line;
		line.resize(4800.f);
		for (int i = 0; i < 100; ++i)
			line.process(1.f, 50.f, 0.f);
		line.reset();
		CHECK(closeTo(line.process(0.f, 50.f, 0.f), 0.f));
	}

	if (failures == 0)
		std::printf("Haas core: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
