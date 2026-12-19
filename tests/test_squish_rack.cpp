// Tests of the Squish Rack module without the Rack window: params, polyphony, sidechain, bypass, JSON.
// Run with: make test-rack

#include "../src/Squish.cpp"
#include <tag.hpp>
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

static bool closeTo(float a, float b, float eps = 1e-3f) {
	return std::fabs(a - b) <= eps;
}

struct Harness {
	Squish m;
	Module::ProcessArgs args{};

	Harness(float rate = 48000.f) {
		Module::SampleRateChangeEvent e;
		e.sampleRate = rate;
		e.sampleTime = 1.f / rate;
		m.onSampleRateChange(e);
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		m.outputs[Squish::OUT_OUTPUT].channels = 1;
	}

	void tick(int inChannels, const float* inVolts, int scChannels = 0, const float* scVolts = nullptr) {
		m.inputs[Squish::IN_INPUT].channels = inChannels;
		for (int c = 0; c < inChannels; ++c)
			m.inputs[Squish::IN_INPUT].setVoltage(inVolts[c], c);
		m.inputs[Squish::SC_INPUT].channels = scChannels;
		for (int c = 0; c < scChannels; ++c)
			m.inputs[Squish::SC_INPUT].setVoltage(scVolts[c], c);
		m.process(args);
		++args.frame;
	}
};

int main() {
	// 1. Defaults & unpatched state.
	{
		Harness h;
		CHECK(closeTo(h.m.params[Squish::THRESH_PARAM].getValue(), squish::THRESH_DEFAULT_DB));
		CHECK(closeTo(h.m.params[Squish::MAKEUP_PARAM].getValue(), 0.f));
		CHECK(closeTo(h.m.params[Squish::MIX_PARAM].getValue(), 1.f));
		CHECK(closeTo(h.m.params[Squish::SC_PARAM].getValue(), 0.f));
		CHECK(closeTo(h.m.params[Squish::BYPASS_PARAM].getValue(), 0.f));
		CHECK(h.m.ratioId.load() == squish::RATIO_4);
		CHECK(h.m.kneeId.load() == squish::KNEE_SOFT);
		CHECK(h.m.attackId.load() == squish::ATTACK_QUICK);
		CHECK(h.m.releaseId.load() == squish::RELEASE_QUICK);
		CHECK(h.m.linkId.load() == squish::LINK_AUTO);
		CHECK(!h.m.scHpf.load());
		CHECK(h.m.outputLimitId.load() == squish::OUTPUT_LIMIT_SOFT);

		h.tick(0, nullptr);
		CHECK(h.m.detectedChannels.load() == 0);
		CHECK(h.m.outputs[Squish::OUT_OUTPUT].getChannels() == 1);
		CHECK(closeTo(h.m.outputs[Squish::OUT_OUTPUT].getVoltage(0), 0.f));
	}

	// 2. Automatic polyphony detection (1..16 channels).
	{
		Harness h;
		float v[6] = {4.f, 1.f, 0.5f, 3.f, 2.f, 5.f};
		for (int i = 0; i < 4000; ++i)
			h.tick(6, v);
		CHECK(h.m.detectedChannels.load() == 6);
		CHECK(h.m.outputs[Squish::OUT_OUTPUT].getChannels() == 6);
		// Auto link on 6ch is independent: ch 0 (4 V) compresses, ch 2 (0.5 V) does not.
		CHECK(h.m.meterGrDb[0].load() < -2.f);
		CHECK(closeTo(h.m.meterGrDb[2].load(), 0.f, 0.05f));
	}

	// 3. Mono sidechain ducking a 4-channel polyphonic input + unpatched SC fallback.
	{
		Harness h;
		h.m.params[Squish::THRESH_PARAM].setValue(-18.f);
		h.m.params[Squish::SC_PARAM].setValue(1.f);
		h.m.kneeId = squish::KNEE_HARD;

		float in[4] = {0.5f, 0.5f, 0.5f, 0.5f};
		float sc[1] = {5.f};  // loud mono kick on SC
		for (int i = 0; i < 4800; ++i)
			h.tick(4, in, 1, sc);
		CHECK(h.m.scConnected.load());
		// All 4 channels must be ducked equally by the mono sidechain.
		for (int c = 0; c < 4; ++c) {
			CHECK(h.m.meterGrDb[c].load() < -8.f);
			CHECK(h.m.outputs[Squish::OUT_OUTPUT].getVoltage(c) < 0.25f);
		}

		// Disconnect SC while SC switch stays ON -> falls back to internal IN (loud signal compresses).
		float loudIn[4] = {5.f, 5.f, 5.f, 5.f};
		for (int i = 0; i < 4800; ++i)
			h.tick(4, loudIn, 0, nullptr);
		CHECK(!h.m.scConnected.load());
		CHECK(h.m.meterGrDb[0].load() < -8.f);
	}

	// 4. Bypass switch fades smoothly to clean dry passthrough.
	{
		Harness h;
		h.m.params[Squish::THRESH_PARAM].setValue(-18.f);
		h.m.params[Squish::MAKEUP_PARAM].setValue(12.f);
		h.m.params[Squish::BYPASS_PARAM].setValue(1.f);
		float in[2] = {3.5f, -2.5f};
		for (int i = 0; i < 1200; ++i)
			h.tick(2, in);
		CHECK(closeTo(h.m.outputs[Squish::OUT_OUTPUT].getVoltage(0), 3.5f, 1e-3f));
		CHECK(closeTo(h.m.outputs[Squish::OUT_OUTPUT].getVoltage(1), -2.5f, 1e-3f));
	}

	// 5. Patch JSON save/load & onReset().
	{
		Harness h;
		h.m.ratioId = squish::RATIO_20;
		h.m.kneeId = squish::KNEE_HARD;
		h.m.attackId = squish::ATTACK_SLOW;
		h.m.releaseId = squish::RELEASE_SLOW;
		h.m.linkId = squish::LINK_STEREO_PAIRS;
		h.m.scHpf = true;
		h.m.outputLimitId = squish::OUTPUT_LIMIT_OFF;

		json_t* saved = h.m.dataToJson();
		CHECK(saved != nullptr);

		Harness h2;
		h2.m.dataFromJson(saved);
		json_decref(saved);
		CHECK(h2.m.ratioId.load() == squish::RATIO_20);
		CHECK(h2.m.kneeId.load() == squish::KNEE_HARD);
		CHECK(h2.m.attackId.load() == squish::ATTACK_SLOW);
		CHECK(h2.m.releaseId.load() == squish::RELEASE_SLOW);
		CHECK(h2.m.linkId.load() == squish::LINK_STEREO_PAIRS);
		CHECK(h2.m.scHpf.load());
		CHECK(h2.m.outputLimitId.load() == squish::OUTPUT_LIMIT_OFF);

		h2.m.onReset();
		CHECK(h2.m.ratioId.load() == squish::RATIO_4);
		CHECK(h2.m.kneeId.load() == squish::KNEE_SOFT);
		CHECK(h2.m.attackId.load() == squish::ATTACK_QUICK);
		CHECK(h2.m.releaseId.load() == squish::RELEASE_QUICK);
		CHECK(h2.m.linkId.load() == squish::LINK_AUTO);
		CHECK(!h2.m.scHpf.load());
		CHECK(h2.m.outputLimitId.load() == squish::OUTPUT_LIMIT_SOFT);

		// A patch without the key loads the default (Soft).
		Harness h3;
		h3.m.outputLimitId = squish::OUTPUT_LIMIT_OFF;
		json_t* old = h3.m.dataToJson();
		json_object_del(old, "outputLimit");
		h3.m.dataFromJson(old);
		json_decref(old);
		CHECK(h3.m.outputLimitId.load() == squish::OUTPUT_LIMIT_SOFT);

		// The hidden menu parameter is the last one and follows the field.
		int last = int(h3.m.paramQuantities.size()) - 1;
		CHECK(h3.m.paramQuantities[last]->name == "Menu: Output limit");
		CHECK(h3.m.paramQuantities[last - 1]->name == "Menu: Display color");
		CHECK(h3.m.paramQuantities[last]->getMaxValue() == 1.f);
		CHECK(h3.m.params[last].getValue() == 0.f);
		h3.m.params[last].setValue(1.f);
		h3.m.syncMenuSettings();
		CHECK(h3.m.outputLimitId.load() == squish::OUTPUT_LIMIT_OFF);
	}

	// 5b. Output limit: +24 dB makeup and a hot input; Soft stays within 10 V, Off does not; bypass is exact.
	{
		for (int mode = 0; mode < 3; ++mode) {
			Harness h;
			h.m.params[Squish::THRESH_PARAM].setValue(0.f);
			h.m.params[Squish::MAKEUP_PARAM].setValue(24.f);
			h.m.outputLimitId = mode == 1 ? squish::OUTPUT_LIMIT_OFF : squish::OUTPUT_LIMIT_SOFT;
			h.m.params[Squish::BYPASS_PARAM].setValue(mode == 2 ? 1.f : 0.f);
			float peak = 0.f;
			float peak1 = 0.f;
			bool exact = true;
			for (int i = 0; i < 9600; ++i) {
				float in[2] = {9.f * std::sin(6.2831853f * 100.f * i / 48000.f), 10.f};
				h.tick(2, in);
				float o0 = h.m.outputs[Squish::OUT_OUTPUT].getVoltage(0);
				float o1 = h.m.outputs[Squish::OUT_OUTPUT].getVoltage(1);
				peak = std::max(peak, std::fabs(o0));
				peak1 = std::max(peak1, std::fabs(o1));
				if (i > 2400 && (o0 != in[0] || o1 != in[1]))
					exact = false;
			}
			if (mode == 0)
				CHECK(peak <= 10.f && peak1 <= 10.f && peak > 8.f);
			if (mode == 1)
				CHECK(peak > 10.f && peak1 > 10.f);
			if (mode == 2)
				CHECK(exact);
		}
	}

	// 6. Verify Rack tags used in plugin.json exist in Rack SDK.
	{
		CHECK(tag::findId("Compressor") >= 0);
		CHECK(tag::findId("Dynamics") >= 0);
		CHECK(tag::findId("Polyphonic") >= 0);
	}

	if (failures == 0)
		std::printf("Squish Rack: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
