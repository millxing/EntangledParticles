#pragma once
#include "plugin.hpp"
#include "EpUi.hpp"
#include "QuantizzCore.hpp"

// Items that Quantizz and its expander (Quantizz Convert) share.

// Ids of the root and scale knobs. Each module reads the knobs of the other module directly, so the ids are here.
static const int QUANTIZZ_ROOT_PARAM = 0;
static const int QUANTIZZ_SCALE_PARAM = 1;
static const int QUANTIZZ_CONVERT_ROOT_PARAM = 0;
static const int QUANTIZZ_CONVERT_SCALE_PARAM = 1;

// Setting of a knob as an integer from 0 to `limit`.
static inline int quantizzKnob(Module* m, int id, int limit) {
	float v = m->params[id].getValue();
	if (!std::isfinite(v))
		return 0;
	return (int) std::round(std::max(0.f, std::min((float) limit, v)));
}
static inline int quantizzRootKnob(Module* m, int id) {
	return quantizzKnob(m, id, 11);
}
static inline int quantizzScaleKnob(Module* m, int id) {
	return quantizzKnob(m, id, quantizz::scaleCount - 1);
}

// The Quantizz Convert directly to the right of Quantizz. NULL if there is none, or if it is bypassed.
static inline Module* quantizzFindConvert(Module* self) {
	Module* m = self->rightExpander.module;
	return m && m->model == modelQuantizzConvert && !m->isBypassed() ? m : NULL;
}

// The Quantizz directly to the left of Quantizz Convert. NULL if there is none.
static inline Module* quantizzFindHost(Module* self) {
	Module* m = self->leftExpander.module;
	return m && m->model == modelQuantizz ? m : NULL;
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
		const quantizz::Scale& s = quantizz::scales[quantizz::scaleIndex((int) std::round(getValue()))];
		return std::string(s.name) + " (" + std::to_string(s.count) + " notes)";
	}
	void setDisplayValue(float value) override {
		setValue(value);
	}
	void setDisplayValueString(std::string text) override {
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

// Dark background of an LCD.
static inline void quantizzLcdBack(NVGcontext* vg, Vec size) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, 0, 0, size.x, size.y, 3);
	nvgFillColor(vg, EP_LCD_BACK);
	nvgFill(vg);
	nvgStrokeColor(vg, nvgRGB(136, 136, 136));
	nvgStrokeWidth(vg, 0.8f);
	nvgStroke(vg);
}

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

// LCD that shows one root and one scale: the root, the scale name, the number of notes,
// and a small keyboard of one octave. On the keyboard, the notes of the scale are green and the root is white.
// Quantizz and Quantizz Convert each make a subclass that gives the values.
struct QuantizzScaleDisplay : TransparentWidget {
	// Text at the top left.
	virtual const char* title() = 0;
	virtual int root() = 0;
	virtual int scale() = 0;
	// Text at the top right. `label` is dim and `value` is bright.
	virtual void corner(std::string& label, std::string& value) {
		(void) label;
		(void) value;
	}

	void draw(const DrawArgs& args) override {
		quantizzLcdBack(args.vg, box.size);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawKey(NVGcontext* vg, float x, float y, float w, float h, int pitchClass, bool inScale[12], int rootClass) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x, y, w, h, 1.f);
		if (pitchClass == rootClass)
			nvgFillColor(vg, nvgRGB(240, 240, 240));
		else if (inScale[pitchClass])
			nvgFillColor(vg, EP_LCD_GREEN);
		else
			nvgFillColor(vg, nvgRGB(40, 50, 45));
		nvgFill(vg);
	}

	void drawContents(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		int rootClass = quantizz::rootIndex(root());
		const quantizz::Scale& s = quantizz::scales[quantizz::scaleIndex(scale())];
		float right = box.size.x - QUANTIZZ_LCD_PAD_X;
		float width = right - QUANTIZZ_LCD_PAD_X;

		nvgFontFaceId(vg, font->handle);

		// Top line.
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, EP_LCD_DIM);
		nvgText(vg, QUANTIZZ_LCD_PAD_X, 10.f, title(), nullptr);
		std::string cornerLabel, cornerValue;
		corner(cornerLabel, cornerValue);
		if (!cornerValue.empty()) {
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, EP_LCD_GREEN);
			nvgText(vg, right, 10.f, cornerValue.c_str(), nullptr);
			float bounds[4];
			nvgTextBounds(vg, right, 10.f, cornerValue.c_str(), nullptr, bounds);
			nvgFillColor(vg, EP_LCD_DIM);
			nvgText(vg, bounds[0] - 4.f, 10.f, cornerLabel.c_str(), nullptr);
		}

		// Root, and the number of notes.
		nvgFontSize(vg, 16);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, EP_LCD_GREEN);
		nvgText(vg, QUANTIZZ_LCD_PAD_X, 27.f, quantizz::roots[rootClass], nullptr);
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, EP_LCD_DIM);
		nvgText(vg, right, 28.f, string::f("%d NOTES", s.count).c_str(), nullptr);

		// Scale name. A long name gets a smaller size, so that it stays in the display.
		float size = 10.f;
		nvgFontSize(vg, size);
		float nameWidth = nvgTextBounds(vg, 0, 0, s.name, nullptr, nullptr);
		if (nameWidth > width)
			nvgFontSize(vg, size * width / nameWidth);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, EP_LCD_GREEN);
		nvgText(vg, QUANTIZZ_LCD_PAD_X, 44.f, s.name, nullptr);

		// Keyboard: C to B.
		bool inScale[12] = {};
		for (int d = 0; d < s.count; ++d)
			inScale[(rootClass + s.notes[d]) % 12] = true;
		static const int whiteClass[7] = {0, 2, 4, 5, 7, 9, 11};
		static const int blackClass[5] = {1, 3, 6, 8, 10};
		static const int blackAfterWhite[5] = {0, 1, 3, 4, 5};
		const float keyWidth = width / 7.f;
		const float blackTop = 55.f, whiteTop = 66.f, blackHeight = 9.f, whiteHeight = 11.f;
		for (int i = 0; i < 7; ++i)
			drawKey(vg, QUANTIZZ_LCD_PAD_X + i * keyWidth, whiteTop, keyWidth - 1.5f, whiteHeight, whiteClass[i], inScale, rootClass);
		for (int i = 0; i < 5; ++i) {
			float centre = QUANTIZZ_LCD_PAD_X + (blackAfterWhite[i] + 1) * keyWidth - 0.75f;
			drawKey(vg, centre - 4.f, blackTop, 8.f, blackHeight, blackClass[i], inScale, rootClass);
		}
	}
};
