// Tests of the Nob Rack module without the Rack window: ranges, default 0 V, reset on a range change, save and load.
// Run with: make test-rack

#include "../src/Nob.cpp"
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

static bool closeTo(float a, float b, float epsilon = 1e-4f) {
	return std::fabs(a - b) <= epsilon;
}

struct Harness {
	Nob m;
	Module::ProcessArgs args{};
	Harness() {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		m.outputs[Nob::OUT_OUTPUT].channels = 1;
	}
	float out() {
		m.process(args);
		return m.outputs[Nob::OUT_OUTPUT].getVoltage();
	}
	Nob::NobKnobQuantity* knob() {
		return static_cast<Nob::NobKnobQuantity*>(m.paramQuantities[Nob::KNOB_PARAM]);
	}
};

int main() {
	// New module: range 0-5 V, 0 V out.
	{
		Harness h;
		CHECK(h.m.range() == 0);
		CHECK(closeTo(h.out(), 0.f));
		CHECK(closeTo(h.m.shownVolts.load(), 0.f));
	}
	// Each range: the two ends of the knob, the 0 V position, and the default of the knob.
	{
		for (int r = 0; r < NOB_RANGES; ++r) {
			Harness h;
			h.m.params[Nob::RANGE_PARAM].setValue((float) r);
			h.out();
			h.m.params[Nob::KNOB_PARAM].setValue(0.f);
			CHECK(closeTo(h.out(), NOB_LOW[r]));
			h.m.params[Nob::KNOB_PARAM].setValue(1.f);
			CHECK(closeTo(h.out(), NOB_HIGH[r]));
			h.m.params[Nob::KNOB_PARAM].setValue(h.knob()->getDefaultValue());
			CHECK(closeTo(h.out(), 0.f));
			CHECK(closeTo(h.knob()->getDefaultValue(), r < 2 ? 0.f : 0.5f));
		}
	}
	// Tooltip value in volts, and a typed value in volts.
	{
		Harness h;
		h.m.params[Nob::RANGE_PARAM].setValue(3.f);  // +/-10 V
		h.out();
		h.m.params[Nob::KNOB_PARAM].setValue(0.75f);
		CHECK(closeTo(h.knob()->getDisplayValue(), 5.f));
		CHECK(closeTo(nobPosition(3, -2.5f), 0.375f));
		CHECK(closeTo(nobPosition(0, 7.f), 1.f));   // above the range: the end of the knob
		CHECK(closeTo(nobPosition(0, -1.f), 0.f));
	}
	// A range change sets the knob back to 0 V.
	{
		Harness h;
		h.out();
		h.m.params[Nob::KNOB_PARAM].setValue(0.6f);
		CHECK(closeTo(h.out(), 3.f));
		h.m.params[Nob::RANGE_PARAM].setValue(2.f);  // +/-5 V
		CHECK(closeTo(h.out(), 0.f));
		CHECK(closeTo(h.m.params[Nob::KNOB_PARAM].getValue(), 0.5f));
		h.m.params[Nob::KNOB_PARAM].setValue(1.f);
		CHECK(closeTo(h.out(), 5.f));
		h.m.params[Nob::RANGE_PARAM].setValue(1.f);  // 0-10 V
		CHECK(closeTo(h.out(), 0.f));
		CHECK(closeTo(h.m.params[Nob::KNOB_PARAM].getValue(), 0.f));
		// No range change: the knob stays.
		h.m.params[Nob::KNOB_PARAM].setValue(0.25f);
		CHECK(closeTo(h.out(), 2.5f));
		CHECK(closeTo(h.out(), 2.5f));
	}
	// Save and load: the knob keeps its value, also when the loaded range is not the range in use.
	{
		Harness a;
		a.m.params[Nob::RANGE_PARAM].setValue(3.f);
		a.out();
		a.m.params[Nob::KNOB_PARAM].setValue(0.9f);
		CHECK(closeTo(a.out(), 8.f));
		json_t* data = a.m.dataToJson();
		CHECK(data != nullptr);

		// A new module (as at patch load): the first process() takes the loaded range.
		Harness b;
		b.m.params[Nob::RANGE_PARAM].setValue(3.f);
		b.m.params[Nob::KNOB_PARAM].setValue(0.9f);
		b.m.dataFromJson(data);
		CHECK(closeTo(b.out(), 8.f));

		// A module that runs (as at preset load): dataFromJson stops the reset.
		Harness c;
		c.out();
		c.m.params[Nob::RANGE_PARAM].setValue(3.f);
		c.m.params[Nob::KNOB_PARAM].setValue(0.9f);
		c.m.dataFromJson(data);
		CHECK(closeTo(c.out(), 8.f));
		json_decref(data);
	}
	// Polyphony: mono by default; every channel gives the knob voltage; saved and loaded; Initialize sets mono.
	{
		Harness h;
		h.out();
		CHECK(h.m.outputs[Nob::OUT_OUTPUT].getChannels() == 1);
		h.m.params[Nob::KNOB_PARAM].setValue(0.5f);
		h.m.channels = 16;
		CHECK(closeTo(h.out(), 2.5f));
		CHECK(h.m.outputs[Nob::OUT_OUTPUT].getChannels() == 16);
		for (int c = 0; c < 16; ++c)
			CHECK(closeTo(h.m.outputs[Nob::OUT_OUTPUT].getVoltage(c), 2.5f));
		h.m.channels = 4;
		h.out();
		CHECK(h.m.outputs[Nob::OUT_OUTPUT].getChannels() == 4);
		json_t* data = h.m.dataToJson();
		Harness b;
		b.m.dataFromJson(data);
		CHECK(b.m.channels.load() == 4);
		json_decref(data);
		// Bad values in a patch.
		json_t* bad = json_pack("{s:i}", "channels", 99);
		b.m.dataFromJson(bad);
		CHECK(b.m.channels.load() == 16);
		json_decref(bad);
		json_t* old = json_object();  // a patch from the first version: no "channels"
		Harness c;
		c.m.dataFromJson(old);
		CHECK(c.m.channels.load() == 1);
		json_decref(old);
		b.m.onReset();
		CHECK(b.m.channels.load() == 1);
	}
	// Labels of the display.
	CHECK(nobVoltText(0.f) == "+0.00 V");
	CHECK(nobVoltText(-0.001f) == "+0.00 V");
	CHECK(nobVoltText(-7.5f) == "-7.50 V");

	if (failures == 0)
		std::printf("Nob rack: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
