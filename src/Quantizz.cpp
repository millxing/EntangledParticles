#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzShared.hpp"

#include <atomic>

// Quantizz: 1 V/oct quantizer with 35 scales and transposition in scale degrees.
// Alone, it moves each input voltage to the nearest note of the scale (ROOT and SCALE knobs).
// With a Quantizz Convert expander directly to its right, it does not quantize. It converts:
// ROOT and SCALE then give the original scale of the input, and the knobs on the expander
// give the target scale. Each degree of the original scale becomes the same degree of the target scale.
// The engine is in QuantizzCore.hpp.

// The tooltip of ROOT and SCALE shows "Original" while the module converts.
struct QuantizzHostRootQuantity : QuantizzRootQuantity {
	std::string getLabel() override;
};
struct QuantizzHostScaleQuantity : QuantizzScaleQuantity {
	std::string getLabel() override;
};

struct Quantizz : Module {
	enum ParamId {
		ROOT_PARAM = QUANTIZZ_ROOT_PARAM,
		SCALE_PARAM = QUANTIZZ_SCALE_PARAM,
		TRANSPOSE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		PITCH_INPUT,
		TRANSPOSE_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		PITCH_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// True while a Quantizz Convert is connected. For the panel.
	std::atomic<bool> converting{false};

	Quantizz() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		ParamQuantity* root = configParam<QuantizzHostRootQuantity>(ROOT_PARAM, 0.f, 11.f, 0.f, "Root");
		root->snapEnabled = true;
		root->description = "With a Quantizz Convert to the right, this is the root of the original scale.";
		ParamQuantity* scale = configParam<QuantizzHostScaleQuantity>(SCALE_PARAM, 0.f, quantizz::scaleCount - 1, 0.f, "Scale");
		scale->snapEnabled = true;
		scale->description = "With a Quantizz Convert to the right, this is the original scale.";
		ParamQuantity* transpose = configParam(TRANSPOSE_PARAM, -7.f, 7.f, 0.f, "Transpose", " degrees");
		transpose->snapEnabled = true;
		transpose->description = "Degrees of the scale at the output. The CV adds to the knob, and the sum stays in -7 to +7.";

		configInput(PITCH_INPUT, "Pitch (1 V/oct)");
		configInput(TRANSPOSE_INPUT, "Transpose CV (1 V = 1 degree; polyphonic, or one channel for all voices)");
		configOutput(PITCH_OUTPUT, "Pitch (1 V/oct)");
		configBypass(PITCH_INPUT, PITCH_OUTPUT);
	}

	int root() {
		return quantizzRootKnob(this, ROOT_PARAM);
	}
	int scale() {
		return quantizzScaleKnob(this, SCALE_PARAM);
	}

	void process(const ProcessArgs&) override {
		int ownRoot = root();
		int ownScale = scale();
		// The scale of the output. With an expander, this is the target scale.
		int outRoot = ownRoot;
		int outScale = ownScale;
		Module* convert = quantizzFindConvert(this);
		if (convert) {
			outRoot = quantizzRootKnob(convert, QUANTIZZ_CONVERT_ROOT_PARAM);
			// The target scale must have the same number of notes as the original scale. If not, the original scale is used.
			outScale = quantizz::effectiveTarget(quantizzScaleKnob(convert, QUANTIZZ_CONVERT_SCALE_PARAM), ownScale, true);
		}
		converting = convert != NULL;

		int channels = std::max(1, inputs[PITCH_INPUT].getChannels());
		float transposeKnob = params[TRANSPOSE_PARAM].getValue();
		for (int c = 0; c < channels; ++c) {
			float volts = inputs[PITCH_INPUT].getVoltage(c);
			int steps = quantizz::transposeSteps(transposeKnob, inputs[TRANSPOSE_INPUT].getNormalPolyVoltage(0.f, c));
			float pitch;
			if (convert) {
				pitch = quantizz::convert(volts, ownRoot, ownScale, outRoot, outScale);
				// A note that is not in the original scale goes through with no change. This is also
				// correct when that note is in the target scale: it gets no transposition.
				if (quantizz::degreeIndex(volts, ownRoot, ownScale) >= 0)
					pitch = quantizz::transpose(pitch, outRoot, outScale, steps);
			}
			else {
				pitch = quantizz::transpose(quantizz::quantize(volts, ownRoot, ownScale), ownRoot, ownScale, steps);
			}
			outputs[PITCH_OUTPUT].setVoltage(pitch, c);
		}
		outputs[PITCH_OUTPUT].setChannels(channels);
	}

	void processBypass(const ProcessArgs& args) override {
		converting = quantizzFindConvert(this) != NULL;
		Module::processBypass(args);
	}
};

std::string QuantizzHostRootQuantity::getLabel() {
	Quantizz* m = dynamic_cast<Quantizz*>(module);
	return m && m->converting ? "Original root" : "Root";
}
std::string QuantizzHostScaleQuantity::getLabel() {
	Quantizz* m = dynamic_cast<Quantizz*>(module);
	return m && m->converting ? "Original scale" : "Scale";
}

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

// TRANS and CV are in the middle between the knobs above and the jacks below.
static const float QUANTIZZ_ROW2_LABEL_Y = 237.f;
static const float QUANTIZZ_ROW2_Y = 259.f;
static const float QUANTIZZ_JACK_LABEL_Y = 325.f;
static const float QUANTIZZ_JACK_Y = 346.f;

// True if the panel shows the convert state. In the module browser there is no module.
static bool quantizzShowsConvert(Quantizz* m) {
#ifdef QUANTIZZ_PREVIEW_CONVERT
	// Build with -DQUANTIZZ_PREVIEW_CONVERT to see the convert state in a Rack screenshot (no module).
	if (!m)
		return true;
#endif
	return m && m->converting;
}

struct QuantizzLabels : TransparentWidget {
	Quantizz* module = nullptr;

	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const float* x = QUANTIZZ_COLUMN_X;

		// Plate behind the output.
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x[1] - 26.f, QUANTIZZ_JACK_LABEL_Y - 9.f, 52.f, 47.f, 4.f);
		nvgFillColor(vg, nvgRGB(196, 196, 196));
		nvgFill(vg);

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, nvgRGB(25, 25, 25));
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 20, "quantizz", nullptr);
		nvgFontSize(vg, 10);
		// With an expander, ROOT and SCALE are the root and the scale of the original.
		quantizzGroupName(vg, box.size.x, QUANTIZZ_GROUP_Y, quantizzShowsConvert(module) ? "ORIGINAL" : "QUANTIZE");
		nvgText(vg, x[0], QUANTIZZ_LABEL_Y, "ROOT", nullptr);
		nvgText(vg, x[1], QUANTIZZ_LABEL_Y, "SCALE", nullptr);
		nvgText(vg, x[0], QUANTIZZ_ROW2_LABEL_Y, "TRANS", nullptr);
		nvgText(vg, x[1], QUANTIZZ_ROW2_LABEL_Y, "CV", nullptr);
		nvgText(vg, x[0], QUANTIZZ_JACK_LABEL_Y, "IN", nullptr);
		nvgText(vg, x[1], QUANTIZZ_JACK_LABEL_Y, "OUT", nullptr);
	}
};

// LCD: the root and the scale of the knobs, and the setting of the TRANS knob.
struct QuantizzDisplay : QuantizzScaleDisplay {
	Quantizz* module = nullptr;

	const char* title() override {
		return quantizzShowsConvert(module) ? "ORIGINAL" : "QUANTIZE";
	}
	int root() override {
		return module ? module->root() : 0;
	}
	int scale() override {
#ifdef QUANTIZZ_PREVIEW_CONVERT
		if (!module)
			return 1;
#endif
		return module ? module->scale() : 0;
	}
	void corner(std::string& label, std::string& value) override {
		int steps = module ? quantizz::transposeSteps(module->params[Quantizz::TRANSPOSE_PARAM].getValue(), 0.f) : 0;
		label = "TR";
		value = string::f("%+d", steps);
	}
};

struct QuantizzWidget : ModuleWidget {
	QuantizzWidget(Quantizz* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Quantizz.svg")));

		QuantizzLabels* labels = new QuantizzLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		QuantizzDisplay* display = new QuantizzDisplay;
		display->module = module;
		display->box.pos = Vec(8, 34);
		display->box.size = Vec(104, 86);
		addChild(display);

		const float* x = QUANTIZZ_COLUMN_X;
		addParam(createParamCentered<QuantizzKnob>(Vec(x[0], QUANTIZZ_KNOB_Y), module, Quantizz::ROOT_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(x[1], QUANTIZZ_KNOB_Y), module, Quantizz::SCALE_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(x[0], QUANTIZZ_ROW2_Y), module, Quantizz::TRANSPOSE_PARAM));
		addInput(createInputCentered<EpInputJack>(Vec(x[1], QUANTIZZ_ROW2_Y), module, Quantizz::TRANSPOSE_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[0], QUANTIZZ_JACK_Y), module, Quantizz::PITCH_INPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(x[1], QUANTIZZ_JACK_Y), module, Quantizz::PITCH_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Quantizz* m = dynamic_cast<Quantizz*>(module);
		if (!m)
			return;
		bool converting = m->converting;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem(converting ? "Original root" : "Root",
			std::vector<std::string>(quantizz::roots, quantizz::roots + 12),
			[=]() { return m->root(); },
			[=](int i) { m->getParamQuantity(Quantizz::ROOT_PARAM)->setValue((float) i); }));
		std::vector<std::string> names;
		for (int i = 0; i < quantizz::scaleCount; ++i)
			names.push_back(std::string(quantizz::scales[i].name) + " (" + std::to_string(quantizz::scales[i].count) + ")");
		menu->addChild(createIndexSubmenuItem(converting ? "Original scale" : "Scale", names,
			[=]() { return m->scale(); },
			[=](int i) { m->getParamQuantity(Quantizz::SCALE_PARAM)->setValue((float) i); }));
	}
};

Model* modelQuantizz = createModel<Quantizz, QuantizzWidget>("Quantizz");
