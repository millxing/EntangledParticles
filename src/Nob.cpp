#include "plugin.hpp"
#include "EpUi.hpp"

#include <atomic>

// Nob: one large knob that gives a constant voltage.
// A text switch selects the range: 0-5 V, 0-10 V, +/-5 V, +/-10 V.
// The knob stores a position from 0 to 1. NobKnobQuantity shows the position as volts of the range in use.
// The default is always 0 V: fully left for a unipolar range, the centre for a bipolar range.
// When the range changes, the knob goes back to 0 V.
// Right-click menu: the number of channels at OUT (mono to 16). Each channel gives the same voltage.

static const int NOB_RANGES = 4;
static const int NOB_MAX_CHANNELS = 16;
static const char* const NOB_RANGE_LABELS[NOB_RANGES] = {"0-5V", "0-10V", "±5V", "±10V"};
static const char* const NOB_RANGE_NAMES[NOB_RANGES] = {"0 V to 5 V", "0 V to 10 V", "-5 V to +5 V", "-10 V to +10 V"};
static const float NOB_LOW[NOB_RANGES] = {0.f, 0.f, -5.f, -10.f};
static const float NOB_HIGH[NOB_RANGES] = {5.f, 10.f, 5.f, 10.f};

static inline int nobClampRange(float value) {
	return math::clamp((int) std::round(value), 0, NOB_RANGES - 1);
}

// Knob position (0 to 1) to volts, and back.
static inline float nobVolts(int range, float position) {
	return NOB_LOW[range] + (NOB_HIGH[range] - NOB_LOW[range]) * math::clamp(position, 0.f, 1.f);
}
static inline float nobPosition(int range, float volts) {
	return math::clamp((volts - NOB_LOW[range]) / (NOB_HIGH[range] - NOB_LOW[range]), 0.f, 1.f);
}
// Knob position of 0 V.
static inline float nobZero(int range) {
	return nobPosition(range, 0.f);
}

struct Nob : EpDisplayModule {
	enum ParamId {
		// RANGE first: Initialize resets the params in this order, so the default of the knob uses the new range.
		RANGE_PARAM,
		KNOB_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		INPUTS_LEN
	};
	enum OutputId {
		OUT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// The range that the knob position belongs to. -1: not known yet (the next process() takes the range in use
	// and does not move the knob).
	int knobRange = -1;
	// Channels at OUT (1 = mono). Saved with the patch.
	std::atomic<int> channels{1};
	// For the display: the output voltage.
	std::atomic<float> shownVolts;

	// Shows the knob in volts of the range in use. Reads module->params directly (no engine in the tests).
	struct NobKnobQuantity : ParamQuantity {
		int range() {
			return module ? nobClampRange(module->params[RANGE_PARAM].getValue()) : 0;
		}
		float position() {
			return module ? module->params[paramId].getValue() : 0.f;
		}
		float getDefaultValue() override {
			return nobZero(range());
		}
		float getDisplayValue() override {
			return nobVolts(range(), position());
		}
		void setDisplayValue(float displayValue) override {
			setValue(nobPosition(range(), displayValue));
		}
	};

	Nob() {
		menuNumber("Polyphony channels", channels, 1, NOB_MAX_CHANNELS);
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names(NOB_RANGE_NAMES, NOB_RANGE_NAMES + NOB_RANGES);
		configSwitch(RANGE_PARAM, 0.f, NOB_RANGES - 1, 0.f, "Range", names);
		getParamQuantity(RANGE_PARAM)->description = "When the range changes, the knob goes back to 0 V.";
		// Randomize must not change the range (that would set the knob back to 0 V).
		getParamQuantity(RANGE_PARAM)->randomizeEnabled = false;
		configParam<NobKnobQuantity>(KNOB_PARAM, 0.f, 1.f, 0.f, "Voltage", " V");
		configOutput(OUT_OUTPUT, "Voltage");
		shownVolts = 0.f;
	}

	void onReset() override {
		EpDisplayModule::onReset();
		channels = 1;
	}

	int range() {
		return nobClampRange(params[RANGE_PARAM].getValue());
	}

	void process(const ProcessArgs& args) override {
		int r = range();
		if (r != knobRange) {
			// A new range (from the switch, the menu, or undo): the knob goes to 0 V.
			if (knobRange >= 0)
				params[KNOB_PARAM].setValue(nobZero(r));
			knobRange = r;
		}
		float volts = nobVolts(r, params[KNOB_PARAM].getValue());
		shownVolts = volts;
		int n = math::clamp(channels.load(), 1, NOB_MAX_CHANNELS);
		for (int c = 0; c < n; ++c)
			outputs[OUT_OUTPUT].setVoltage(volts, c);
		outputs[OUT_OUTPUT].setChannels(n);
	}

	// Patch load and preset load set the two params together. The knob position then belongs to the loaded
	// range, so it must not go to 0 V. Rack calls dataFromJson after it sets the params.
	// The data always has an object, so Rack always calls dataFromJson.
	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "channels", json_integer(channels.load()));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		knobRange = range();
		json_t* channelsJ = json_object_get(rootJ, "channels");
		if (json_is_integer(channelsJ))
			channels = math::clamp((int) json_integer_value(channelsJ), 1, NOB_MAX_CHANNELS);
	}
};

// ---------------------------------------------------------------------------
// Panel (6 HP)
// ---------------------------------------------------------------------------

static const float NOB_CENTER_X = 45.f;
static const float NOB_KNOB_Y = 150.f;
static const float NOB_RANGE_LABEL_Y = 236.f;
static const float NOB_RANGE_Y = 257.f;
static const float NOB_OUT_LABEL_Y = 316.f;
static const float NOB_OUT_Y = 337.f;

// Range of the module, or the default range in the module browser.
static inline int nobShownRange(Nob* m) {
	return m ? m->range() : 0;
}

static inline std::string nobVoltText(float volts) {
	// No "-0.00" for a value that rounds to zero.
	if (std::fabs(volts) < 0.005f)
		volts = 0.f;
	return string::f("%+.2f V", volts);
}

struct NobLabels : EpPanelArtwork {
	Nob* module = nullptr;
	float knobRadius = 28.f;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		NVGcontext* vg = args.vg;
		epDrawOutputPlate(vg, colors.outputPlate, NOB_CENTER_X, NOB_CENTER_X, NOB_OUT_LABEL_Y);

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "nob", nullptr);  // low: space below the screws
		nvgFontSize(vg, 10);
		nvgText(vg, NOB_CENTER_X, NOB_RANGE_LABEL_Y, "RANGE", nullptr);
		nvgText(vg, NOB_CENTER_X, NOB_OUT_LABEL_Y, "OUT", nullptr);

		// Scale of the range in use: the two ends of the knob travel, and 0 at the top for a bipolar range.
		// Rack knobs turn from -150 to +150 degrees (0 = up).
		int r = nobShownRange(module);
		float distance = knobRadius + 9.f;
		float end = 150.f * (float) M_PI / 180.f;
		auto label = [&](float angle, float volts) {
			std::string text = string::f("%g", volts);
			if (volts > 0.f && NOB_LOW[r] < 0.f)
				text = "+" + text;
			nvgText(vg, NOB_CENTER_X + distance * std::sin(angle), NOB_KNOB_Y - distance * std::cos(angle), text.c_str(), nullptr);
		};
		label(-end, NOB_LOW[r]);
		label(end, NOB_HIGH[r]);
		if (NOB_LOW[r] < 0.f)
			label(0.f, 0.f);
	}
};

// LCD: the output voltage.
struct NobDisplay : TransparentWidget {
	Nob* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			std::shared_ptr<window::Font> font = epFont();
			if (font) {
				std::string text = nobVoltText(module ? module->shownVolts.load() : 0.f);
				NVGcontext* vg = args.vg;
				nvgFontFaceId(vg, font->handle);
				nvgFontSize(vg, 13);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, epDisplayInk(module).bright);
				nvgText(vg, box.size.x / 2.f, box.size.y / 2.f + 0.5f, text.c_str(), nullptr);
			}
		}
		Widget::drawLayer(args, layer);
	}
};

struct NobRangeSwitch : EpTextSwitch {
	NobRangeSwitch() {
		labels = NOB_RANGE_LABELS;
		labelCount = NOB_RANGES;
	}
};

struct NobWidget : EpModuleWidget {
	NobWidget(Nob* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Nob.svg")));

		RoundHugeBlackKnob* knob = createParamCentered<RoundHugeBlackKnob>(Vec(NOB_CENTER_X, NOB_KNOB_Y), module, Nob::KNOB_PARAM);

		// The labels and the plate first: else the plate covers the jack.
		NobLabels* labels = new NobLabels;
		labels->module = module;
		labels->box.size = box.size;
		labels->knobRadius = knob->box.size.x / 2.f;
		addChild(labels);

		NobDisplay* display = new NobDisplay;
		display->module = module;
		display->box.pos = Vec(10.f, 44.f);
		display->box.size = Vec(box.size.x - 20.f, 24.f);
		addChild(display);

		addParam(knob);
		addParam(createParamCentered<NobRangeSwitch>(Vec(NOB_CENTER_X, NOB_RANGE_Y), module, Nob::RANGE_PARAM));
		addOutput(createOutputCentered<EpOutputJack>(Vec(NOB_CENTER_X, NOB_OUT_Y), module, Nob::OUT_OUTPUT));
		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		Nob* m = dynamic_cast<Nob*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Polyphony channels", "", [=](Menu* sub) {
			for (int n = 1; n <= NOB_MAX_CHANNELS; ++n) {
				sub->addChild(createCheckMenuItem(n == 1 ? "Mono" : string::f("%d", n), "",
					[=]() { return m->channels.load() == n; },
					[=]() { m->channels = n; }));
			}
		}, false));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelNob = createModel<Nob, NobWidget>("Nob");
