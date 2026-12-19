// Tests of the Haas Rack module without the Rack window: knob, CV, attenuverter, outputs, polyphony, sample rate.
// Run with: make test-rack

#include "../src/Haas.cpp"
#include <cstdio>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-3f) {
	return std::fabs(a - b) <= epsilon;
}

struct Harness {
	Haas m;
	Module::ProcessArgs args{};
	float level = 1.f;  // expected level of L: 1, or 1/N for N copies of a mono input

	Harness(float rate = 48000.f) {
		Module::SampleRateChangeEvent e;
		e.sampleRate = rate;
		e.sampleTime = 1.f / rate;
		m.onSampleRateChange(e);
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		m.outputs[Haas::LEFT_OUTPUT].channels = 1;
		m.outputs[Haas::RIGHT_OUTPUT].channels = 1;
		m.inputs[Haas::IN_INPUT].channels = 1;
	}
	void tick(float in, int channels = 1) {
		m.inputs[Haas::IN_INPUT].channels = channels;
		for (int c = 0; c < channels; ++c)
			m.inputs[Haas::IN_INPUT].setVoltage(in, c);
		m.process(args);
		++args.frame;
	}
	void settle(float seconds, int channels = 1) {
		for (int i = 0; i < (int) (seconds * args.sampleRate); ++i)
			tick(0.f, channels);
	}
	// Sends an impulse and gives the sample number of the largest output at R (voice `c`).
	int rightPeak(int c = 0, int channels = 1) {
		int best = -1;
		float bestValue = 0.f;
		for (int i = 0; i < (int) (0.11f * args.sampleRate); ++i) {
			tick(i == 0 ? 5.f : 0.f, channels);
			float r = m.outputs[Haas::RIGHT_OUTPUT].getVoltage(c);
			CHECK(std::isfinite(r));
			if (std::fabs(r) > bestValue) {
				bestValue = std::fabs(r);
				best = i;
			}
			// L is the input with no delay.
			CHECK(closeTo(m.outputs[Haas::LEFT_OUTPUT].getVoltage(c), i == 0 ? 5.f * level : 0.f));
		}
		return best;
	}
};

int main() {
	// Default: 20 ms = 960 samples at 48 kHz.
	{
		Harness h;
		CHECK(closeTo(h.m.params[Haas::DELAY_PARAM].getValue(), 20.f));
		CHECK(closeTo(h.m.params[Haas::DEPTH_PARAM].getValue(), 0.f));
		h.settle(0.05f);
		CHECK(h.rightPeak() == 960);
		CHECK(closeTo(h.m.usedMs.load(), 20.f));
		CHECK(!h.m.modulated);
	}
	// Knob at 0 ms: R is the same as L.
	{
		Harness h;
		h.m.params[Haas::DELAY_PARAM].setValue(0.f);
		h.settle(0.1f);
		CHECK(h.rightPeak() == 0);
	}
	// CV x depth adds to the knob. Default depth 0 %: no effect.
	{
		Harness h;
		h.m.inputs[Haas::CV_INPUT].channels = 1;
		h.m.inputs[Haas::CV_INPUT].setVoltage(5.f);
		h.settle(0.2f);
		CHECK(h.m.modulated);
		CHECK(closeTo(h.m.usedMs.load(), 20.f));
		CHECK(h.rightPeak() == 960);
		// 100 %: 20 ms + 5 V x 5 ms = 45 ms.
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.settle(0.2f);
		CHECK(closeTo(h.m.usedMs.load(), 45.f));
		CHECK(h.rightPeak() == 2160);
		// A negative voltage makes the delay shorter, down to 0 ms.
		h.m.inputs[Haas::CV_INPUT].setVoltage(-5.f);
		h.settle(0.2f);
		CHECK(closeTo(h.m.usedMs.load(), 0.f));
		CHECK(h.rightPeak() == 0);
		// 50 %: 20 + 2.5 x 5 = 32.5 ms. Large CV stops at 50 ms.
		h.m.inputs[Haas::CV_INPUT].setVoltage(5.f);
		h.m.params[Haas::DEPTH_PARAM].setValue(0.5f);
		h.settle(0.2f);
		CHECK(h.rightPeak() == 1560);
		h.m.inputs[Haas::CV_INPUT].setVoltage(10.f);
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.settle(0.2f);
		CHECK(closeTo(h.m.usedMs.load(), 50.f));
		CHECK(h.rightPeak() == 2400);
	}
	// Polyphony: two voices, each with its own CV.
	{
		Harness h;
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.m.inputs[Haas::CV_INPUT].channels = 2;
		h.m.inputs[Haas::CV_INPUT].setVoltage(0.f, 0);
		h.m.inputs[Haas::CV_INPUT].setVoltage(1.f, 1);
		h.settle(0.2f, 2);
		CHECK(h.m.outputs[Haas::LEFT_OUTPUT].getChannels() == 2);
		CHECK(h.m.outputs[Haas::RIGHT_OUTPUT].getChannels() == 2);
		CHECK(h.rightPeak(1, 2) == 1200);  // 25 ms
	}
	// Mono IN, polyphonic CV, depth 0 %: the CV has no effect, also not on the number of channels.
	{
		Harness h;
		h.m.inputs[Haas::CV_INPUT].channels = 3;
		h.m.inputs[Haas::CV_INPUT].setVoltage(2.f, 2);
		h.settle(0.2f, 1);
		CHECK(h.m.outputs[Haas::LEFT_OUTPUT].getChannels() == 1);
		CHECK(h.m.outputs[Haas::RIGHT_OUTPUT].getChannels() == 1);
		CHECK(h.rightPeak(0, 1) == 960);
	}
	// Mono IN, polyphonic CV, depth above 0 %: one copy of IN for each CV channel, each with its own delay.
	{
		Harness h;
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.m.inputs[Haas::CV_INPUT].channels = 3;
		h.m.inputs[Haas::CV_INPUT].setVoltage(-4.f, 0);  // 0 ms
		h.m.inputs[Haas::CV_INPUT].setVoltage(0.f, 1);   // 20 ms
		h.m.inputs[Haas::CV_INPUT].setVoltage(2.f, 2);   // 30 ms
		h.settle(0.2f, 1);
		h.level = 1.f / 3.f;
		CHECK(h.m.outputs[Haas::LEFT_OUTPUT].getChannels() == 3);
		CHECK(h.m.outputs[Haas::RIGHT_OUTPUT].getChannels() == 3);
		// Channels 1 and 3 (c = 0, 2): R is delayed, L is dry. Channel 2 (c = 1): L is delayed, R is dry.
		// An impulse at sample 0; for each channel, the sample of the peak at L and at R.
		int peakL[3] = {-1, -1, -1}, peakR[3] = {-1, -1, -1};
		float bestL[3] = {0, 0, 0}, bestR[3] = {0, 0, 0};
		for (int i = 0; i < 2400; ++i) {
			h.tick(i == 0 ? 3.f : 0.f, 1);
			for (int c = 0; c < 3; ++c) {
				float l = std::fabs(h.m.outputs[Haas::LEFT_OUTPUT].getVoltage(c));
				float r = std::fabs(h.m.outputs[Haas::RIGHT_OUTPUT].getVoltage(c));
				if (l > bestL[c]) { bestL[c] = l; peakL[c] = i; }
				if (r > bestR[c]) { bestR[c] = r; peakR[c] = i; }
			}
		}
		CHECK(peakL[0] == 0 && peakR[0] == 0);       // 0 ms
		CHECK(peakL[1] == 960 && peakR[1] == 0);     // 20 ms, on L
		CHECK(peakL[2] == 0 && peakR[2] == 1440);    // 30 ms, on R
		// The dry parts (all at sample 0) have the same level: 1/3 of the input (the level match starts at 1).
		CHECK(closeTo(bestL[0], 1.f) && closeTo(bestR[1], 1.f) && closeTo(bestL[2], 1.f));
		// With a constant input the copies do not cancel, so the level match goes back to 1, and the sum of the
		// channels of each side is the input level.
		float sumL = 0.f, sumR = 0.f;
		for (int i = 0; i < 3 * 48000; ++i) {
			h.tick(3.f, 1);
			if (i == 3 * 48000 - 1)
				for (int c = 0; c < 3; ++c) {
					sumL += h.m.outputs[Haas::LEFT_OUTPUT].getVoltage(c);
					sumR += h.m.outputs[Haas::RIGHT_OUTPUT].getVoltage(c);
				}
		}
		// The level match follows a little late, so it can be 0.1 % high.
		CHECK(closeTo(sumL, 3.f, 0.01f));
		CHECK(closeTo(sumR, 3.f, 0.01f));
	}
	// Level match: 8 copies with delays of 0 to 50 ms partly cancel. The sum of each side must still have the level
	// of the input (within 1 dB), for a sine and for a saw. With a very small depth the copies are almost the same,
	// so no correction is necessary.
	{
		for (int wave = 0; wave < 2; ++wave) {
			for (float depth : {0.002f, 0.3f, 1.f}) {
				Harness h;
				h.m.params[Haas::DELAY_PARAM].setValue(0.f);
				h.m.params[Haas::DEPTH_PARAM].setValue(depth);
				h.m.inputs[Haas::CV_INPUT].channels = 8;
				for (int c = 0; c < 8; ++c)
					h.m.inputs[Haas::CV_INPUT].setVoltage(10.f * c / 7.f, c);
				double inPower = 0., lPower = 0., rPower = 0.;
				for (int i = 0; i < 4 * 48000; ++i) {
					float phase = std::fmod(220.f * i / 48000.f, 1.f);
					float x = wave == 0 ? 5.f * std::sin(2.f * (float) M_PI * phase) : 5.f * (2.f * phase - 1.f);
					h.tick(x, 1);
					if (i < 3 * 48000)
						continue;
					float l = 0.f, r = 0.f;
					for (int c = 0; c < 8; ++c) {
						l += h.m.outputs[Haas::LEFT_OUTPUT].getVoltage(c);
						r += h.m.outputs[Haas::RIGHT_OUTPUT].getVoltage(c);
					}
					inPower += x * x;
					lPower += l * l;
					rPower += r * r;
				}
				float lDb = 10.f * std::log10(lPower / inPower);
				float rDb = 10.f * std::log10(rPower / inPower);
				std::printf("  level match: %s depth %.3f: L %+.2f dB, R %+.2f dB\n", wave ? "saw" : "sine", depth, lDb, rDb);
				CHECK(std::fabs(lDb) < 1.f && std::fabs(rDb) < 1.f);
			}
		}
	}
	// Level match with moving CVs (8 triangles, 0 to 10 V) and a step of the depth from 0 % to 6.7 %, as in a real patch
	// (C4 saw, DELAY 0 ms). The sum of L must stay near the input level: each 0.1 s window after the first 0.1 s within
	// 2.5 dB, and the mean deviation below 1 dB.
	{
		Harness h;
		h.m.params[Haas::DELAY_PARAM].setValue(0.f);
		h.m.inputs[Haas::CV_INPUT].channels = 8;
		double inPower = 0., lPower = 0., deviation = 0.;
		float worst = 0.f;
		int windows = 0;
		for (int i = 0; i < 4 * 48000; ++i) {
			float t = i / 48000.f;
			if (i == 48000)
				h.m.params[Haas::DEPTH_PARAM].setValue(0.0667f);
			for (int c = 0; c < 8; ++c) {
				float ph = std::fmod(t / (0.4f + 0.2f * c) + 0.13f * c, 1.f);
				h.m.inputs[Haas::CV_INPUT].setVoltage(10.f * (ph < 0.5f ? 2.f * ph : 2.f - 2.f * ph), c);
			}
			float x = 5.f * (2.f * std::fmod(261.63f * t, 1.f) - 1.f);
			h.tick(x, 1);
			float l = 0.f;
			for (int c = 0; c < h.m.outputs[Haas::LEFT_OUTPUT].getChannels(); ++c)
				l += h.m.outputs[Haas::LEFT_OUTPUT].getVoltage(c);
			inPower += x * x;
			lPower += l * l;
			if ((i + 1) % 4800 == 0) {
				if (i >= 48000 + 4800) {
					float db = 10.f * std::log10(lPower / inPower);
					worst = std::max(worst, std::fabs(db));
					deviation += std::fabs(db);
					++windows;
				}
				inPower = lPower = 0.;
			}
		}
		std::printf("  moving CV: mean deviation %.2f dB, worst 0.1 s window %.2f dB\n", deviation / windows, worst);
		CHECK(worst < 2.5f);
		CHECK(deviation / windows < 1.f);
	}
	// Mono IN with a mono CV: the plain Haas effect (no copies), R delayed.
	{
		Harness h;
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.m.inputs[Haas::CV_INPUT].channels = 1;
		h.m.inputs[Haas::CV_INPUT].setVoltage(2.f);
		h.settle(0.2f, 1);
		CHECK(h.m.outputs[Haas::RIGHT_OUTPUT].getChannels() == 1);
		CHECK(h.rightPeak(0, 1) == 1440);
	}
	// Polyphonic IN with a CV of fewer channels: the outputs have the channels of IN. Missing CV channels are 0 V.
	{
		Harness h;
		h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
		h.m.inputs[Haas::CV_INPUT].channels = 2;
		h.m.inputs[Haas::CV_INPUT].setVoltage(2.f, 0);
		h.m.inputs[Haas::CV_INPUT].setVoltage(2.f, 1);
		h.settle(0.2f, 4);
		CHECK(h.m.outputs[Haas::RIGHT_OUTPUT].getChannels() == 4);
		CHECK(h.rightPeak(1, 4) == 1440);
		CHECK(h.rightPeak(3, 4) == 960);
	}
	// 96 kHz: the buffer holds 50 ms, and 20 ms = 1920 samples.
	{
		Harness h(96000.f);
		h.settle(0.05f);
		CHECK(h.rightPeak() == 1920);
		h.m.params[Haas::DELAY_PARAM].setValue(50.f);
		h.settle(0.2f);
		CHECK(h.rightPeak() == 4800);
	}
	// A CV step does not make a click: the output changes in small steps while the delay glides.
	{
		Harness h;
		float last = 0.f;
		float biggestStep = 0.f;
		for (int i = 0; i < 48000; ++i) {
			if (i == 24000) {
				h.m.params[Haas::DEPTH_PARAM].setValue(1.f);
				h.m.inputs[Haas::CV_INPUT].channels = 1;
				h.m.inputs[Haas::CV_INPUT].setVoltage(3.f);
			}
			h.tick(5.f * std::sin(2.f * (float) M_PI * 220.f * i / 48000.f));
			float r = h.m.outputs[Haas::RIGHT_OUTPUT].getVoltage();
			if (i > 2000)
				biggestStep = std::max(biggestStep, std::fabs(r - last));
			last = r;
		}
		// A 5 V sine at 220 Hz moves at most 0.144 V per sample. A 15 ms step glides in about 10 ms, so for a
		// moment the read point moves up to 1.5 samples per sample (a short tape-like glide). A click would be a jump of volts.
		CHECK(biggestStep < 0.6f);
	}

	if (failures == 0)
		std::printf("Haas rack: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
