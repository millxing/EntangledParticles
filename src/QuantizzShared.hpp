#pragma once
#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzCore.hpp"

#include <atomic>

// Items that Quantizz and its expander (Quantizz Convert) share.

// Ids of the root and scale knobs. They are the same on the two modules.
static const int QUANTIZZ_ROOT_PARAM = 0;
static const int QUANTIZZ_SCALE_PARAM = 1;

// Setting of a knob as an integer from 0 to `limit`.
static inline int quantizzKnob(Module* m, int id, int limit) {
	float v = m->params[id].getValue();
	if (!std::isfinite(v))
		return 0;
	return (int) std::round(std::max(0.f, std::min((float) limit, v)));
}

// A module with a ROOT knob, a SCALE knob, and a custom scale. Quantizz and Quantizz Convert are
// both of this type, so each module can read the scale of the other module.
struct QuantizzScaleModule : EpDisplayModule {
	// Notes of the custom scale. Bit i is the note i semitones above the ROOT knob, so ROOT moves a custom
	// scale the same as it moves a scale of the list. The custom scale is in use while the SCALE knob is
	// at its last position. The UI thread writes this value. The audio thread reads it.
	std::atomic<int> customMask{quantizz::allNotes};

	int root() {
		return quantizzKnob(this, QUANTIZZ_ROOT_PARAM, 11);
	}
	// Position of the SCALE knob: a scale of the list, or quantizz::customIndex.
	int scaleKnob() {
		return quantizzKnob(this, QUANTIZZ_SCALE_PARAM, quantizz::customIndex);
	}
	bool isCustom() {
		return scaleKnob() == quantizz::customIndex;
	}
	// The notes of the scale of this module, as bits.
	int mask() {
		int knob = scaleKnob();
		return knob == quantizz::customIndex ? customMask.load() : quantizz::maskOf(quantizz::scales[knob]);
	}
	quantizz::Scale scale() {
		int knob = scaleKnob();
		return knob == quantizz::customIndex ? quantizz::scaleFromMask(customMask) : quantizz::scales[knob];
	}

	// Add or remove one note (0 = C to 11 = B). Call this from the UI thread.
	// If the new set of notes is a scale of the list, the SCALE knob goes to that scale. If not, it goes to the custom scale.
	// Returns false if there is no change: a scale has a minimum of one note.
	bool toggleNote(int pitchClass) {
		int bit = 1 << (((pitchClass - root()) % 12 + 12) % 12);
		int next = mask() ^ bit;
		if (!next)
			return false;
		customMask = next;
		int listed = quantizz::matchScale(next);
		APP->engine->setParamValue(this, QUANTIZZ_SCALE_PARAM, (float) (listed >= 0 ? listed : quantizz::customIndex));
		return true;
	}

	using EpDisplayModule::onReset;
	void onReset(const ResetEvent& e) override {
		EpDisplayModule::onReset(e);
		customMask = quantizz::allNotes;
	}

	// The custom scale is always in the patch, also while a scale of the list is in use.
	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "customMask", json_integer(customMask));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		json_t* maskJ = json_object_get(rootJ, "customMask");
		if (!maskJ)
			return;
		int mask = (int) json_integer_value(maskJ) & quantizz::allNotes;
		customMask = mask ? mask : quantizz::allNotes;
	}
};

// The Quantizz Convert directly to the right of Quantizz. NULL if there is none, or if it is bypassed.
static inline QuantizzScaleModule* quantizzFindConvert(Module* self) {
	Module* m = self->rightExpander.module;
	return m && m->model == modelQuantizzConvert && !m->isBypassed() ? static_cast<QuantizzScaleModule*>(m) : NULL;
}

// The Quantizz directly to the left of Quantizz Convert. NULL if there is none.
static inline QuantizzScaleModule* quantizzFindHost(Module* self) {
	Module* m = self->leftExpander.module;
	return m && m->model == modelQuantizz ? static_cast<QuantizzScaleModule*>(m) : NULL;
}

// Root knob: the tooltip shows the note name.
struct QuantizzRootQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		return quantizz::roots[quantizz::rootIndex((int) std::round(getValue()))];
	}
	void setDisplayValueString(std::string text) override {
		for (int i = 0; i < 12; ++i) {
			if (text == quantizz::roots[i]) {
				setValue((float) i);
				return;
			}
		}
		ParamQuantity::setDisplayValueString(text);
	}
};

// Scale knob: the tooltip shows the scale name and its number of notes.
struct QuantizzScaleQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		int knob = (int) std::round(std::max(0.f, std::min((float) quantizz::customIndex, getValue())));
		if (knob == quantizz::customIndex) {
			QuantizzScaleModule* m = dynamic_cast<QuantizzScaleModule*>(module);
			int count = quantizz::maskCount(m ? m->customMask.load() : quantizz::allNotes);
			return "Custom (" + std::to_string(count) + (count == 1 ? " note)" : " notes)");
		}
		const quantizz::Scale& s = quantizz::scales[knob];
		return std::string(s.name) + " (" + std::to_string(s.count) + " notes)";
	}
	void setDisplayValue(float value) override {
		setValue(value);
	}
	void setDisplayValueString(std::string text) override {
		if (text == "Custom") {
			setValue((float) quantizz::customIndex);
			return;
		}
		for (int i = 0; i < quantizz::scaleCount; ++i) {
			if (text == quantizz::scales[i].name) {
				setValue((float) i);
				return;
			}
		}
		// A number also goes through setValue, so the limits of the target scale apply.
		try {
			setValue(std::stof(text));
		}
		catch (...) {
		}
	}
};

// Root or scale knob. It moves in steps.
struct QuantizzKnob : EpColorKnob {
	QuantizzKnob() {
		snap = true;
	}
};

// Positions on the panel. Quantizz and Quantizz Convert use the same positions, so the two panels agree.
static const float QUANTIZZ_COLUMN_X[2] = {34.f, 86.f};
static const float QUANTIZZ_GROUP_Y = 134.f;  // name of the group of the root and scale knobs
static const float QUANTIZZ_LABEL_Y = 150.f;
static const float QUANTIZZ_KNOB_Y = 172.f;

// Space between the left or right edge of an LCD and its contents.
static const float QUANTIZZ_LCD_PAD_X = 7.f;

// Name of a group of knobs on the panel: text in the centre, with a thin line at each side.
static inline void quantizzGroupName(NVGcontext* vg, float panelWidth, float y, const char* text) {
	float bounds[4];
	nvgTextBounds(vg, panelWidth / 2.f, y, text, nullptr, bounds);
	nvgBeginPath(vg);
	nvgMoveTo(vg, 8.f, y);
	nvgLineTo(vg, bounds[0] - 5.f, y);
	nvgMoveTo(vg, bounds[2] + 5.f, y);
	nvgLineTo(vg, panelWidth - 8.f, y);
	nvgStrokeColor(vg, nvgRGB(140, 140, 140));
	nvgStrokeWidth(vg, 0.8f);
	nvgStroke(vg);
	nvgText(vg, panelWidth / 2.f, y, text, nullptr);
}

// Keyboard of an LCD: a row of five keys (C# to A#) above a row of seven keys (C to B).
static const float QUANTIZZ_BLACK_TOP = 48.f;
static const float QUANTIZZ_BLACK_WIDTH = 10.f;
static const float QUANTIZZ_BLACK_HEIGHT = 11.f;
static const float QUANTIZZ_WHITE_TOP = 61.f;
static const float QUANTIZZ_WHITE_HEIGHT = 13.f;

// LCD that shows the root and the scale of one module: the root, the scale name, the number of notes,
// and a small keyboard of one octave. On the keyboard, the notes of the scale are green and degree 1 is white.
// Click a key to add or remove that note. Quantizz and Quantizz Convert each make a subclass.
struct QuantizzScaleDisplay : Widget {
	QuantizzScaleModule* module = nullptr;
	// Example for the module browser, where there is no module.
	int exampleRoot = 0;
	int exampleScale = 0;
	int exampleCustomMask = 0;  // notes of a custom scale. 0 = the example is `exampleScale`
	int exampleRequired = 0;    // see requiredCount()

	// Text at the top left.
	virtual const char* title() = 0;
	// Text at the top right. `label` is dim and `value` is bright.
	virtual void corner(std::string& label, std::string& value) {
		(void) label;
		(void) value;
	}
	// Number of notes that the scale must have. 0 = no limit.
	virtual int requiredCount() {
		return module ? 0 : exampleRequired;
	}

	float keyWidth() {
		return (box.size.x - 2.f * QUANTIZZ_LCD_PAD_X) / 7.f;
	}
	// Centre of key `i` of the top row.
	float blackCentre(int i) {
		static const int afterWhite[5] = {0, 1, 3, 4, 5};
		return QUANTIZZ_LCD_PAD_X + (afterWhite[i] + 1) * keyWidth() - 0.75f;
	}
	// The note (0 = C to 11 = B) of the key at a position. -1 if there is no key.
	// The area of a key for the mouse is larger than the key, because the keys are small.
	int keyAt(Vec pos) {
		static const int whiteClass[7] = {0, 2, 4, 5, 7, 9, 11};
		static const int blackClass[5] = {1, 3, 6, 8, 10};
		float border = QUANTIZZ_WHITE_TOP - 1.f;
		if (pos.y >= border && pos.y <= QUANTIZZ_WHITE_TOP + QUANTIZZ_WHITE_HEIGHT + 3.f) {
			int i = (int) std::floor((pos.x - QUANTIZZ_LCD_PAD_X) / keyWidth());
			if (i >= 0 && i < 7)
				return whiteClass[i];
		}
		else if (pos.y >= QUANTIZZ_BLACK_TOP - 3.f && pos.y < border) {
			for (int i = 0; i < 5; ++i)
				if (std::fabs(pos.x - blackCentre(i)) <= keyWidth() / 2.f)
					return blackClass[i];
		}
		return -1;
	}

	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && (e.mods & RACK_MOD_MASK) == 0) {
			int pitchClass = keyAt(e.pos);
			if (pitchClass >= 0) {
				toggle(pitchClass);
				e.consume(this);
				return;
			}
		}
		Widget::onButton(e);
	}

	// Add or remove a note, with an entry in the undo history of Rack.
	void toggle(int pitchClass) {
		app::ModuleWidget* widget = getAncestorOfType<app::ModuleWidget>();
		json_t* before = widget ? widget->toJson() : NULL;
		if (module->toggleNote(pitchClass) && widget) {
			history::ModuleChange* h = new history::ModuleChange;
			h->name = "change notes of scale";
			h->moduleId = module->id;
			h->oldModuleJ = before;
			h->newModuleJ = widget->toJson();
			APP->history->push(h);
		}
		else if (before) {
			json_decref(before);
		}
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawKey(const EpDisplayInk& ink, NVGcontext* vg, float x, float y, float w, float h, int pitchClass, bool inScale[12], int firstClass) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x, y, w, h, 1.f);
		if (pitchClass == firstClass)
			nvgFillColor(vg, nvgRGB(240, 240, 240));
		else if (inScale[pitchClass])
			nvgFillColor(vg, ink.bright);
		else
			nvgFillColor(vg, nvgRGB(50, 62, 56));
		nvgFill(vg);
		// A dark centre mark identifies the first note even with white keys.
		if (pitchClass == firstClass) {
			nvgBeginPath(vg);
			nvgCircle(vg, x + w / 2.f, y + h - 3.f, 1.4f);
			nvgFillColor(vg, EP_LCD_BACK);
			nvgFill(vg);
		}
	}

	void drawContents(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		const auto& ink = epDisplayInk(module);
		int rootClass = module ? module->root() : exampleRoot;
		bool custom = module ? module->isCustom() : exampleCustomMask != 0;
		const quantizz::Scale s = module ? module->scale()
			: custom ? quantizz::scaleFromMask(exampleCustomMask) : quantizz::scales[quantizz::scaleIndex(exampleScale)];
		float right = box.size.x - QUANTIZZ_LCD_PAD_X;
		float width = right - QUANTIZZ_LCD_PAD_X;

		nvgFontFaceId(vg, font->handle);

		// Top line.
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, QUANTIZZ_LCD_PAD_X, 10.f, title(), nullptr);
		std::string cornerLabel, cornerValue;
		corner(cornerLabel, cornerValue);
		if (!cornerValue.empty()) {
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.bright);
			nvgText(vg, right, 10.f, cornerValue.c_str(), nullptr);
			float bounds[4];
			nvgTextBounds(vg, right, 10.f, cornerValue.c_str(), nullptr, bounds);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, bounds[0] - 4.f, 10.f, cornerLabel.c_str(), nullptr);
		}

		// Root, and the number of notes. A custom scale shows CUSTOM, not the root.
		nvgFontSize(vg, 16);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.bright);
		nvgText(vg, QUANTIZZ_LCD_PAD_X, 25.f, custom ? "CUSTOM" : quantizz::roots[rootClass], nullptr);
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, right, 26.f, string::f(s.count == 1 ? "%d NOTE" : "%d NOTES", s.count).c_str(), nullptr);

		int required = requiredCount();
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		if (required && required != s.count) {
			// The scale does not have the necessary number of notes, so it is not in use.
			nvgFontSize(vg, 10);
			nvgFillColor(vg, nvgRGB(255, 176, 64));
			nvgText(vg, QUANTIZZ_LCD_PAD_X, 40.f, string::f(required == 1 ? "NEED %d NOTE" : "NEED %d NOTES", required).c_str(), nullptr);
		}
		else if (!custom) {
			// Scale name. A long name gets a smaller size, so that it stays in the display.
			float size = 10.f;
			nvgFontSize(vg, size);
			float nameWidth = nvgTextBounds(vg, 0, 0, s.name, nullptr, nullptr);
			if (nameWidth > width)
				nvgFontSize(vg, size * width / nameWidth);
			nvgFillColor(vg, ink.bright);
			nvgText(vg, QUANTIZZ_LCD_PAD_X, 40.f, s.name, nullptr);
		}

		// Keyboard: C to B.
		bool inScale[12] = {};
		for (int d = 0; d < s.count; ++d)
			inScale[(rootClass + s.notes[d]) % 12] = true;
		int firstClass = s.count ? (rootClass + s.notes[0]) % 12 : -1;
		static const int whiteClass[7] = {0, 2, 4, 5, 7, 9, 11};
		static const int blackClass[5] = {1, 3, 6, 8, 10};
		for (int i = 0; i < 7; ++i)
			drawKey(ink, vg, QUANTIZZ_LCD_PAD_X + i * keyWidth(), QUANTIZZ_WHITE_TOP, keyWidth() - 1.5f, QUANTIZZ_WHITE_HEIGHT, whiteClass[i], inScale, firstClass);
		for (int i = 0; i < 5; ++i)
			drawKey(ink, vg, blackCentre(i) - QUANTIZZ_BLACK_WIDTH / 2.f, QUANTIZZ_BLACK_TOP, QUANTIZZ_BLACK_WIDTH, QUANTIZZ_BLACK_HEIGHT, blackClass[i], inScale, firstClass);
	}
};
