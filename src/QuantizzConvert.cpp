#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzShared.hpp"

#include <atomic>

// Quantizz Convert: expander for Quantizz. Put it directly to the right of Quantizz.
// While it is there, Quantizz converts: the knobs on Quantizz give the original scale, and the
// ROOT and SCALE knobs here give the target scale. Quantizz reads this module and does the
// conversion, so process() here only reads the original scale for the displays and the knob limits.
// Bypass this module to make Quantizz quantize again.
// The target scale must have the same number of notes as the original scale. The SCALE knob
// goes only to scales with that number of notes. A click on a key of the display can give a
// different number of notes. Then the display shows a warning, and Quantizz uses the original scale.

// SCALE knob of the expander. Defined after the module.
struct QuantizzTargetScaleQuantity : QuantizzScaleQuantity {
	void setValue(float value) override;
};

struct QuantizzConvert : QuantizzScaleModule {
	enum ParamId {
		ROOT_PARAM = QUANTIZZ_ROOT_PARAM,
		SCALE_PARAM = QUANTIZZ_SCALE_PARAM,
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

	// The audio thread writes these values. The displays and the knobs read them.
	std::atomic<bool> linked{false};  // a Quantizz is connected
	std::atomic<int> originalRoot{0};
	std::atomic<int> originalMask{quantizz::allNotes};  // notes of the original scale, as bits above its root

	QuantizzConvert() {
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<QuantizzRootQuantity>(ROOT_PARAM, 0.f, 11.f, 0.f, "Target root")->snapEnabled = true;
		ParamQuantity* scale = configParam<QuantizzTargetScaleQuantity>(SCALE_PARAM, 0.f, quantizz::customIndex, 0.f, "Target scale");
		scale->snapEnabled = true;
		scale->description = "Only scales with the same number of notes as the original scale are available. Click a key on the display to add or remove a note.";
	}

	// Number of notes that the target scale must have. 0 = no limit (no Quantizz is connected).
	int requiredCount() {
		return linked ? quantizz::maskCount(originalMask) : 0;
	}
	// True if Quantizz can use the target scale of this module.
	bool agrees() {
		int required = requiredCount();
		return !required || required == quantizz::maskCount(mask());
	}
	quantizz::Scale originalScale() {
		return quantizz::scaleFromMask(originalMask);
	}
	// The target scale that Quantizz uses. If the scale of this module does not agree, this is the original scale.
	quantizz::Scale scaleInUse() {
		return agrees() ? scale() : originalScale();
	}

	void process(const ProcessArgs&) override {
		QuantizzScaleModule* host = quantizzFindHost(this);
		if (host) {
			originalRoot = host->root();
			originalMask = host->mask();
		}
		linked = host != NULL;
	}

	// While this module is bypassed, Quantizz does not use it.
	void processBypass(const ProcessArgs&) override {
		linked = false;
	}
};

void QuantizzTargetScaleQuantity::setValue(float value) {
	if (!std::isfinite(value))
		return;
	QuantizzConvert* m = dynamic_cast<QuantizzConvert*>(module);
	int required = m ? m->requiredCount() : 0;
	if (required) {
		// Go to the next scale that agrees with the original scale, in the direction of the knob movement.
		int requested = (int) std::round(std::max(0.f, std::min((float) quantizz::customIndex, value)));
		value = (float) quantizz::selectableTarget(requested, m->scaleKnob(), required, quantizz::maskCount(m->customMask));
	}
	QuantizzScaleQuantity::setValue(value);
}

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

// Example for the module browser, where there is no module: C minor to F major.
static const int QUANTIZZ_EXAMPLE_ORIGINAL_SCALE = 1;
static const int QUANTIZZ_EXAMPLE_TARGET_ROOT = 5;
static const int QUANTIZZ_EXAMPLE_TARGET_SCALE = 0;

struct QuantizzConvertLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "convert", nullptr);  // low: space below the screws
		nvgFontSize(vg, 10);
		quantizzGroupName(vg, box.size.x, QUANTIZZ_GROUP_Y, "TARGET");
		nvgText(vg, QUANTIZZ_COLUMN_X[0], QUANTIZZ_LABEL_Y, "ROOT", nullptr);
		nvgText(vg, QUANTIZZ_COLUMN_X[1], QUANTIZZ_LABEL_Y, "SCALE", nullptr);
	}
};

// LCD: the root and the scale of the target.
struct QuantizzConvertDisplay : QuantizzScaleDisplay {
	const char* title() override {
		return "TARGET";
	}
	int requiredCount() override {
		QuantizzConvert* m = dynamic_cast<QuantizzConvert*>(module);
		return m ? m->requiredCount() : exampleRequired;
	}
};

// LCD: one line for each degree of the scale. A line shows the degree, the note of the original scale,
// the note of the target scale, and the change in semitones.
struct QuantizzMapDisplay : TransparentWidget {
	QuantizzConvert* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawContents(NVGcontext* vg) {
		const auto& ink = epDisplayInk(module);
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);
		if (module && !module->linked) {
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, box.size.x / 2.f, box.size.y / 2.f, "NO QUANTIZZ", nullptr);
			return;
		}
		int originalRoot = module ? module->originalRoot.load() : 0;
		int targetRoot = module ? module->root() : QUANTIZZ_EXAMPLE_TARGET_ROOT;
		const quantizz::Scale original = module ? module->originalScale() : quantizz::scales[QUANTIZZ_EXAMPLE_ORIGINAL_SCALE];
		// The scale in use: this display shows what Quantizz does.
		const quantizz::Scale target = module ? module->scaleInUse() : quantizz::scales[QUANTIZZ_EXAMPLE_TARGET_SCALE];

		const float left = QUANTIZZ_LCD_PAD_X;
		const float right = box.size.x - QUANTIZZ_LCD_PAD_X;
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, left, 10.f, "MAP", nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgText(vg, right, 10.f, "SEMI", nullptr);
		nvgBeginPath(vg);
		nvgMoveTo(vg, 5.f, 17.5f);
		nvgLineTo(vg, box.size.x - 5.f, 17.5f);
		nvgStrokeColor(vg, nvgRGB(58, 64, 60));
		nvgStrokeWidth(vg, 0.6f);
		nvgStroke(vg);

		int count = std::min(original.count, target.count);
		// There is space for 10 lines of the usual size. A custom scale can have 11 or 12 notes.
		const float firstRowY = 27.f;
		const float rowHeight = count > 10 ? 11.3f : 13.f;
		nvgFontSize(vg, count > 10 ? 9 : 10);
		for (int d = 0; d < count; ++d) {
			float y = firstRowY + d * rowHeight;
			// The same calculation as quantizz::convert.
			int from = originalRoot + original.notes[d];
			int interval = targetRoot - originalRoot + target.notes[d] - original.notes[d];
			int to = from + interval;

			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, left + 11.f, y, string::f("%d", d + 1).c_str(), nullptr);
			nvgText(vg, right, y, string::f("%+d", interval).c_str(), nullptr);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.shade(0.62f));
			nvgText(vg, left + 20.f, y, quantizz::roots[from % 12], nullptr);
			nvgFillColor(vg, ink.bright);
			nvgText(vg, left + 48.f, y, quantizz::roots[((to % 12) + 12) % 12], nullptr);
			// Arrow from the original note to the target note.
			nvgBeginPath(vg);
			nvgMoveTo(vg, left + 37.f, y - 2.5f);
			nvgLineTo(vg, left + 41.5f, y);
			nvgLineTo(vg, left + 37.f, y + 2.5f);
			nvgClosePath(vg);
			nvgFillColor(vg, ink.dim);
			nvgFill(vg);
		}
	}
};

struct QuantizzConvertWidget : EpModuleWidget {
	QuantizzConvertWidget(QuantizzConvert* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/QuantizzConvert.svg")));

		QuantizzConvertLabels* labels = new QuantizzConvertLabels;
		labels->box.size = box.size;
		addChild(labels);

		QuantizzConvertDisplay* display = new QuantizzConvertDisplay;
		display->module = module;
		display->exampleRoot = QUANTIZZ_EXAMPLE_TARGET_ROOT;
		display->exampleScale = QUANTIZZ_EXAMPLE_TARGET_SCALE;
#ifdef QUANTIZZ_PREVIEW_CUSTOM
		// Build with -DQUANTIZZ_PREVIEW_CUSTOM to see a custom scale and the warning in a Rack screenshot (no module).
		display->exampleCustomMask = 1 << 0 | 1 << 2 | 1 << 7 | 1 << 9;
		display->exampleRequired = 5;
#endif
		display->box.pos = Vec(8, 40);
		display->box.size = Vec(104, 80);
		addChild(display);

		QuantizzMapDisplay* map = new QuantizzMapDisplay;
		map->module = module;
		map->box.pos = Vec(8, 204);
		map->box.size = Vec(104, 158);
		addChild(map);

		addParam(createParamCentered<QuantizzKnob>(Vec(QUANTIZZ_COLUMN_X[0], QUANTIZZ_KNOB_Y), module, QuantizzConvert::ROOT_PARAM));
		addParam(createParamCentered<QuantizzKnob>(Vec(QUANTIZZ_COLUMN_X[1], QUANTIZZ_KNOB_Y), module, QuantizzConvert::SCALE_PARAM));
		epAddScrews(this);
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
			int required = m->requiredCount();
			int customCount = quantizz::maskCount(m->customMask);
			for (int i = 0; i <= quantizz::customIndex; ++i) {
				// A scale with a different number of notes than the original scale is not available.
				int count = quantizz::noteCount(i, customCount);
				bool disabled = required && count != required;
				std::string name = i == quantizz::customIndex ? "Custom" : quantizz::scales[i].name;
				child->addChild(createCheckMenuItem(name + " (" + std::to_string(count) + ")", "",
					[=]() { return m->scaleKnob() == i; },
					[=]() { m->getParamQuantity(QuantizzConvert::SCALE_PARAM)->setValue((float) i); },
					disabled));
			}
		}));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelQuantizzConvert = createModel<QuantizzConvert, QuantizzConvertWidget>("QuantizzConvert");
