#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzShared.hpp"

#include <atomic>

// Quantizz Convert: expander for Quantizz. Put it directly to the right of Quantizz.
// While it is there, Quantizz converts: the knobs on Quantizz give the original scale, and the
// ROOT and SCALE knobs here give the target scale. Quantizz reads these knobs and does the
// conversion, so process() here only reads the original scale for the display and the knob limits.
// Bypass this module to make Quantizz quantize again.
// The target scale must have the same number of notes as the original scale. The SCALE knob
// goes only to scales with that number of notes.

// SCALE knob of the expander. Defined after the module.
struct QuantizzTargetScaleQuantity : QuantizzScaleQuantity {
	float getValue() override;
	void setValue(float value) override;
};

struct QuantizzConvert : Module {
	enum ParamId {
		ROOT_PARAM = QUANTIZZ_CONVERT_ROOT_PARAM,
		SCALE_PARAM = QUANTIZZ_CONVERT_SCALE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		INPUTS_LEN
	};
	enum OutputId {
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// The audio thread writes these values. The display and the knobs read them.
	std::atomic<bool> linked{false};  // a Quantizz is connected
	std::atomic<int> originalRoot{0};
	std::atomic<int> originalScale{0};

	QuantizzConvert() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<QuantizzRootQuantity>(ROOT_PARAM, 0.f, 11.f, 0.f, "Target root")->snapEnabled = true;
		ParamQuantity* scale = configParam<QuantizzTargetScaleQuantity>(SCALE_PARAM, 0.f, quantizz::scaleCount - 1, 0.f, "Target scale");
		scale->snapEnabled = true;
		scale->description = "Only scales with the same number of notes as the original scale are available.";
	}

	int root() {
		return quantizzRootKnob(this, ROOT_PARAM);
	}
	// The scale of the knob. It can have a different number of notes than the original scale.
	int storedScale() {
		return quantizzScaleKnob(this, SCALE_PARAM);
	}
	// The scale in use. If the scale of the knob does not agree with the original scale, this is the original scale.
	int scale() {
		return quantizz::effectiveTarget(storedScale(), originalScale, linked);
	}

	void process(const ProcessArgs&) override {
		Module* host = quantizzFindHost(this);
		if (host) {
			originalRoot = quantizzRootKnob(host, QUANTIZZ_ROOT_PARAM);
			originalScale = quantizzScaleKnob(host, QUANTIZZ_SCALE_PARAM);
		}
		linked = host != NULL;
	}

	// While this module is bypassed, Quantizz does not use it.
	void processBypass(const ProcessArgs&) override {
		linked = false;
	}
};

float QuantizzTargetScaleQuantity::getValue() {
	QuantizzConvert* m = dynamic_cast<QuantizzConvert*>(module);
	return m ? (float) m->scale() : QuantizzScaleQuantity::getValue();
}

void QuantizzTargetScaleQuantity::setValue(float value) {
	if (!std::isfinite(value))
		return;
	QuantizzConvert* m = dynamic_cast<QuantizzConvert*>(module);
	if (m) {
		// Go to the next scale that agrees with the original scale, in the direction of the knob movement.
		int requested = (int) std::round(std::max(0.f, std::min((float) (quantizz::scaleCount - 1), value)));
		value = (float) quantizz::selectableTarget(requested, m->scale(), m->originalScale, m->linked);
	}
	QuantizzScaleQuantity::setValue(value);
}

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

// The values that the displays show. In the module browser there is no module.
struct QuantizzConvertView {
	bool linked;
	int originalRoot, originalScale, targetRoot, targetScale;

	explicit QuantizzConvertView(QuantizzConvert* m) {
		if (m) {
			linked = m->linked;
			originalRoot = m->originalRoot;
			originalScale = m->originalScale;
			targetRoot = m->root();
			targetScale = m->scale();
		}
		else {
			// Example for the module browser: C minor to F major.
			linked = true;
			originalRoot = 0;
			originalScale = 1;
			targetRoot = 5;
			targetScale = 0;
		}
	}
};

struct QuantizzConvertLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, nvgRGB(25, 25, 25));
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 20, "convert", nullptr);
		nvgFontSize(vg, 10);
		quantizzGroupName(vg, box.size.x, QUANTIZZ_GROUP_Y, "TARGET");
		nvgText(vg, QUANTIZZ_COLUMN_X[0], QUANTIZZ_LABEL_Y, "ROOT", nullptr);
		nvgText(vg, QUANTIZZ_COLUMN_X[1], QUANTIZZ_LABEL_Y, "SCALE", nullptr);
	}
};

// LCD: the root and the scale of the target.
struct QuantizzConvertDisplay : QuantizzScaleDisplay {
	QuantizzConvert* module = nullptr;

	const char* title() override {
		return "TARGET";
	}
	int root() override {
		return QuantizzConvertView(module).targetRoot;
	}
	int scale() override {
		return QuantizzConvertView(module).targetScale;
	}
};

// LCD: one line for each degree of the scale. A line shows the degree, the note of the original scale,
// the note of the target scale, and the change in semitones.
struct QuantizzMapDisplay : TransparentWidget {
	QuantizzConvert* module = nullptr;

	static constexpr float FIRST_ROW_Y = 27.f;
	static constexpr float ROW_HEIGHT = 13.f;

	void draw(const DrawArgs& args) override {
		quantizzLcdBack(args.vg, box.size);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawContents(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		QuantizzConvertView view(module);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);
		if (!view.linked) {
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, EP_LCD_DIM);
			nvgText(vg, box.size.x / 2.f, box.size.y / 2.f, "NO QUANTIZZ", nullptr);
			return;
		}

		const float left = QUANTIZZ_LCD_PAD_X;
		const float right = box.size.x - QUANTIZZ_LCD_PAD_X;
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, EP_LCD_DIM);
		nvgText(vg, left, 10.f, "MAP", nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgText(vg, right, 10.f, "SEMI", nullptr);
		nvgBeginPath(vg);
		nvgMoveTo(vg, 5.f, 17.5f);
		nvgLineTo(vg, box.size.x - 5.f, 17.5f);
		nvgStrokeColor(vg, nvgRGB(58, 64, 60));
		nvgStrokeWidth(vg, 0.6f);
		nvgStroke(vg);

		const quantizz::Scale& original = quantizz::scales[quantizz::scaleIndex(view.originalScale)];
		const quantizz::Scale& target = quantizz::scales[quantizz::scaleIndex(view.targetScale)];
		int count = std::min(original.count, target.count);
		nvgFontSize(vg, 10);
		for (int d = 0; d < count; ++d) {
			float y = FIRST_ROW_Y + d * ROW_HEIGHT;
			// The same calculation as quantizz::convert.
			int from = view.originalRoot + original.notes[d];
			int interval = view.targetRoot - view.originalRoot + target.notes[d] - original.notes[d];
			int to = from + interval;

			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, EP_LCD_DIM);
			nvgText(vg, left + 11.f, y, string::f("%d", d + 1).c_str(), nullptr);
			nvgText(vg, right, y, string::f("%+d", interval).c_str(), nullptr);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgRGB(79, 138, 92));
			nvgText(vg, left + 20.f, y, quantizz::roots[from % 12], nullptr);
			nvgFillColor(vg, EP_LCD_GREEN);
			nvgText(vg, left + 48.f, y, quantizz::roots[((to % 12) + 12) % 12], nullptr);
			// Arrow from the original note to the target note.
			nvgBeginPath(vg);
			nvgMoveTo(vg, left + 37.f, y - 2.5f);
			nvgLineTo(vg, left + 41.5f, y);
			nvgLineTo(vg, left + 37.f, y + 2.5f);
			nvgClosePath(vg);
			nvgFillColor(vg, EP_LCD_DIM);
			nvgFill(vg);
		}
	}
};

constexpr float QuantizzMapDisplay::FIRST_ROW_Y;
constexpr float QuantizzMapDisplay::ROW_HEIGHT;

struct QuantizzConvertWidget : ModuleWidget {
	QuantizzConvertWidget(QuantizzConvert* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/QuantizzConvert.svg")));

		QuantizzConvertLabels* labels = new QuantizzConvertLabels;
		labels->box.size = box.size;
		addChild(labels);

		QuantizzConvertDisplay* display = new QuantizzConvertDisplay;
		display->module = module;
		display->box.pos = Vec(8, 34);
		display->box.size = Vec(104, 86);
		addChild(display);

		// Space for 10 lines: the largest scale has 10 notes.
		QuantizzMapDisplay* map = new QuantizzMapDisplay;
		map->module = module;
		map->box.pos = Vec(8, 204);
		map->box.size = Vec(104, 158);
		addChild(map);

		addParam(createParamCentered<QuantizzKnob>(Vec(QUANTIZZ_COLUMN_X[0], QUANTIZZ_KNOB_Y), module, QuantizzConvert::ROOT_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(QUANTIZZ_COLUMN_X[1], QUANTIZZ_KNOB_Y), module, QuantizzConvert::SCALE_PARAM));
	}

	void appendContextMenu(Menu* menu) override {
		QuantizzConvert* m = dynamic_cast<QuantizzConvert*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Target root",
			std::vector<std::string>(quantizz::roots, quantizz::roots + 12),
			[=]() { return m->root(); },
			[=](int i) { m->getParamQuantity(QuantizzConvert::ROOT_PARAM)->setValue((float) i); }));
		menu->addChild(createSubmenuItem("Target scale", "", [=](Menu* child) {
			for (int i = 0; i < quantizz::scaleCount; ++i) {
				// A scale with a different number of notes than the original scale is not available.
				bool disabled = m->linked && !quantizz::compatible(i, m->originalScale);
				const quantizz::Scale& s = quantizz::scales[i];
				child->addChild(createCheckMenuItem(std::string(s.name) + " (" + std::to_string(s.count) + ")", "",
					[=]() { return m->scale() == i; },
					[=]() { m->getParamQuantity(QuantizzConvert::SCALE_PARAM)->setValue((float) i); },
					disabled));
			}
		}));
	}
};

Model* modelQuantizzConvert = createModel<QuantizzConvert, QuantizzConvertWidget>("QuantizzConvert");
