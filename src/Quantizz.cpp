#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzShared.hpp"

#include <atomic>

// Quantizz: 1 V/oct quantizer with 35 scales, a custom scale, and transposition in scale degrees.
// Alone, it moves each input voltage to the nearest note of the scale (ROOT and SCALE knobs).
// With a Quantizz Convert expander directly to its right, it does not quantize. It converts:
// ROOT and SCALE then give the original scale of the input, and the knobs on the expander
// give the target scale. Each degree of the original scale becomes the same degree of the target scale.
// Click a key on the display to add or remove a note. A set of notes that is not in the list is the custom scale.
// The engine is in QuantizzCore.hpp. The knobs and the custom scale are in QuantizzShared.hpp.

// The tooltip of ROOT and SCALE shows "Original" while the module converts.
struct QuantizzHostRootQuantity : QuantizzRootQuantity {
	std::string getLabel() override;
};
struct QuantizzHostScaleQuantity : QuantizzScaleQuantity {
	std::string getLabel() override;
};

struct Quantizz : QuantizzScaleModule {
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
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		ParamQuantity* root = configParam<QuantizzHostRootQuantity>(ROOT_PARAM, 0.f, 11.f, 0.f, "Root");
		root->snapEnabled = true;
		root->description = "With a Quantizz Convert to the right, this is the root of the original scale.";
		ParamQuantity* scale = configParam<QuantizzHostScaleQuantity>(SCALE_PARAM, 0.f, quantizz::customIndex, 0.f, "Scale");
		scale->snapEnabled = true;
		scale->description = "With a Quantizz Convert to the right, this is the original scale. Click a key on the display to add or remove a note.";
		ParamQuantity* transpose = configParam(TRANSPOSE_PARAM, -7.f, 7.f, 0.f, "Transpose", " degrees");
		transpose->snapEnabled = true;
		transpose->description = "Degrees of the scale at the output. The CV adds to the knob, and the sum stays in -7 to +7.";

		configInput(PITCH_INPUT, "Pitch (1 V/oct)");
		configInput(TRANSPOSE_INPUT, "Transpose CV (1 V = 1 degree; polyphonic, or one channel for all voices)");
		configOutput(PITCH_OUTPUT, "Pitch (1 V/oct)");
		configBypass(PITCH_INPUT, PITCH_OUTPUT);
	}

	void process(const ProcessArgs&) override {
		int ownRoot = root();
		const quantizz::Scale ownScale = scale();
		// The scale of the output. With an expander, this is the target scale.
		int outRoot = ownRoot;
		quantizz::Scale outScale = ownScale;
		QuantizzScaleModule* convert = quantizzFindConvert(this);
		if (convert) {
			outRoot = convert->root();
			// The target scale must have the same number of notes as the original scale. If not, the original scale is used.
			const quantizz::Scale target = convert->scale();
			if (target.count == ownScale.count)
				outScale = target;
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

struct QuantizzLabels : EpPanelArtwork {
	Quantizz* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const float* x = QUANTIZZ_COLUMN_X;

		// Plate behind the output.
		epDrawOutputPlate(vg, colors.outputPlate, x[1], x[1], QUANTIZZ_JACK_LABEL_Y);

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "quantizz", nullptr);  // low: space below the screws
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
	const char* title() override {
		return quantizzShowsConvert(dynamic_cast<Quantizz*>(module)) ? "ORIGINAL" : "QUANTIZE";
	}
	void corner(std::string& label, std::string& value) override {
		int steps = module ? quantizz::transposeSteps(module->params[Quantizz::TRANSPOSE_PARAM].getValue(), 0.f) : 0;
		label = "TR";
		value = string::f("%+d", steps);
	}
};

struct QuantizzWidget : EpModuleWidget {
	QuantizzWidget(Quantizz* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Quantizz.svg")));

		QuantizzLabels* labels = new QuantizzLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		QuantizzDisplay* display = new QuantizzDisplay;
		display->module = module;
#ifdef QUANTIZZ_PREVIEW_CONVERT
		display->exampleScale = 1;
#endif
#ifdef QUANTIZZ_PREVIEW_CUSTOM
		// Build with -DQUANTIZZ_PREVIEW_CUSTOM to see a custom scale in a Rack screenshot (no module).
		display->exampleCustomMask = 1 << 2 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 11;
#endif
		display->box.pos = Vec(8, 40);
		display->box.size = Vec(104, 80);
		addChild(display);

		const float* x = QUANTIZZ_COLUMN_X;
		addParam(createParamCentered<QuantizzKnob>(Vec(x[0], QUANTIZZ_KNOB_Y), module, Quantizz::ROOT_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(x[1], QUANTIZZ_KNOB_Y), module, Quantizz::SCALE_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(x[0], QUANTIZZ_ROW2_Y), module, Quantizz::TRANSPOSE_PARAM));
		addInput(createInputCentered<EpInputJack>(Vec(x[1], QUANTIZZ_ROW2_Y), module, Quantizz::TRANSPOSE_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[0], QUANTIZZ_JACK_Y), module, Quantizz::PITCH_INPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(x[1], QUANTIZZ_JACK_Y), module, Quantizz::PITCH_OUTPUT));
		epAddScrews(this);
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
		names.push_back("Custom (" + std::to_string(quantizz::maskCount(m->customMask)) + ")");
		menu->addChild(createIndexSubmenuItem(converting ? "Original scale" : "Scale", names,
			[=]() { return m->scaleKnob(); },
			[=](int i) { m->getParamQuantity(Quantizz::SCALE_PARAM)->setValue((float) i); }));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelQuantizz = createModel<Quantizz, QuantizzWidget>("Quantizz");
