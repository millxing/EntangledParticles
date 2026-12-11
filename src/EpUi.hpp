#pragma once
#include "EpDisplayColor.hpp"

// Shared panel parts for Entangled Particles modules (same style as Bounce).

// Font of the panel labels and the LCD displays.
static inline std::shared_ptr<window::Font> epFont() {
    return APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
}

// Jack: metal bezel, black body with a dark ring, and a hole.
// It has no connection light: a cable plug covers the jack.
struct EpJack : app::PortWidget {
    EpJack() { box.size=Vec(26,26); }
    void draw(const DrawArgs& args) override {
        NVGcontext* vg=args.vg;
        // Outer metal bezel.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,12.5f);
        if (epDarkPanel(module))
            nvgFillColor(vg, nvgRGB(148, 148, 148));
        else
            nvgFillPaint(vg, nvgLinearGradient(vg, 3, 3, 23, 23, nvgRGB(200, 200, 200), nvgRGB(70, 70, 70)));
        nvgFill(vg);
        // Black body.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,10.5f);
        nvgFillColor(vg,nvgRGB(21,21,21));
        nvgFill(vg);
        // Dark ring.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,8.6f);
        nvgStrokeColor(vg,nvgRGB(44,44,44));
        nvgStrokeWidth(vg,1.8f);
        nvgStroke(vg);
        // Hole.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,6.f);
        nvgFillColor(vg,nvgRGB(5,5,5));
        nvgFill(vg);
        nvgStrokeColor(vg,nvgRGB(85,85,85));
        nvgStrokeWidth(vg,0.9f);
        nvgStroke(vg);
        Widget::draw(args);
    }
};
struct EpInputJack : EpJack {};
struct EpOutputJack : EpJack {};


// Plate behind output jacks. Rule of the plugin: each output jack (with its label) is on a plate of
// this shade, and no input jack is on this shade. Thus you can find the outputs of a module quickly.
static const float EP_PLATE_SIDE = 18.f;    // from the centre of the first or last jack to the edge of the plate
static const float EP_PLATE_TOP = 9.f;      // from the centre of the label up to the top of the plate
static const float EP_PLATE_HEIGHT = 47.f;  // one row: a label, and a jack 21 px below the label

static inline void epDrawPlate(NVGcontext* vg, NVGcolor color, float left, float top, float width, float height) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, left, top, width, height, 4.f);
	nvgFillColor(vg, color);
	nvgFill(vg);
}

// Plate for one row of output jacks. `firstX` and `lastX` are the centres of the first and last jack,
// `labelY` is the centre of the labels above the jacks.
static inline void epDrawOutputPlate(NVGcontext* vg, NVGcolor color, float firstX, float lastX, float labelY, float height = EP_PLATE_HEIGHT) {
	epDrawPlate(vg, color, firstX - EP_PLATE_SIDE, labelY - EP_PLATE_TOP, lastX - firstX + 2.f * EP_PLATE_SIDE, height);
}


// Stock black knob with a pointer in a colour of your choice.
// The coloured bar covers the white pointer of the stock knob graphic.
struct EpColorKnob : RoundBlackKnob {
    virtual NVGcolor pointerColor() { return nvgRGB(237,237,237); }
    void draw(const DrawArgs& args) override {
        RoundBlackKnob::draw(args);
        float angle=0.f;
        engine::ParamQuantity* pq=getParamQuantity();
        if(pq && pq->isBounded() && pq->getRange()!=0.f)
            angle=math::rescale(pq->getValue(),pq->getMinValue(),pq->getMaxValue(),minAngle,maxAngle);
        Vec c=box.size.div(2);
        NVGcontext* vg=args.vg;
        nvgSave(vg);
        nvgTranslate(vg,c.x,c.y);
        nvgRotate(vg,angle);
        nvgBeginPath(vg);
        nvgRoundedRect(vg,-0.9f,-c.y,1.8f,c.y,0.5f);
        nvgFillColor(vg,pointerColor());
        nvgFill(vg);
        nvgRestore(vg);
    }
};


// Colours of the LCD displays.
static const NVGcolor EP_LCD_GREEN = nvgRGB(143, 227, 160);
static const NVGcolor EP_LCD_DIM = nvgRGB(128, 136, 131);
static const NVGcolor EP_LCD_BACK = nvgRGB(15, 19, 17);

// Draw the border on the current LCD outline. Ripple also uses this for its three inset screens.
static inline void epStrokeLcdBorder(NVGcontext* vg, const EpPanelColors& colors) {
	nvgStrokeColor(vg, colors.lcdBorder);
	nvgStrokeWidth(vg, colors.lcdBorderWidth);
	nvgStroke(vg);
}

static inline void epDrawLcdBody(NVGcontext* vg, math::Vec size, const Module* module, NVGcolor background = EP_LCD_BACK) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, 0, 0, size.x, size.y, 3);
	nvgFillColor(vg, background);
	nvgFill(vg);
	epStrokeLcdBorder(vg, epPanelColors(epDarkPanel(module)));
}

// The text, and one mark for each setting. The bright mark is the setting in use (`current`).
// With `current` at -1, no mark is bright.
static inline void epDrawTextSwitchText(NVGcontext* vg, math::Vec size, const char* text, int markCount, int current, NVGcolor ink = EP_LCD_GREEN) {
	std::shared_ptr<window::Font> font = epFont();
	if (!font)
		return;
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, 10);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, ink);
	nvgText(vg, size.x / 2.f, 8.f, text, nullptr);
	float markWidth = 7.f;
	float left = size.x / 2.f - (markCount * markWidth + (markCount - 1) * 3.f) / 2.f;
	for (int i = 0; i < markCount; ++i) {
		nvgBeginPath(vg);
		nvgRect(vg, left + i * (markWidth + 3.f), 15.f, markWidth, 1.6f);
		nvgFillColor(vg, i == current ? ink : nvgRGB(52, 66, 58));
		nvgFill(vg);
	}
}

// Switch that shows its setting as text, as a small LCD. Click it to go to the next setting.
// A module makes a subclass that sets `labels` and `labelCount` (and the size, if 66 x 20 is not correct).
struct EpTextSwitch : app::Switch {
	const char* const* labels = nullptr;
	int labelCount = 0;
	int browserIndex = 0;  // setting to show in the module browser, where there is no module

	EpTextSwitch() {
		box.size = Vec(66.f, 20.f);
	}

	int index() {
		engine::ParamQuantity* quantity = getParamQuantity();
		int i = quantity ? (int) std::round(quantity->getValue()) : browserIndex;
		return math::clamp(i, 0, std::max(labelCount - 1, 0));
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && labels) {
			int current = index();
			epDrawTextSwitchText(args.vg, box.size, labels[current], labelCount, current, epDisplayInk(module).bright);
		}
		Widget::drawLayer(args, layer);
	}
};


// Modulation marks around a knob: a faint ring of the full travel, a blue arc from the knob
// setting to the value in use (knob + voltage), and a blue dot at the value in use.
// `setting` and `used` are fractions of the travel (0 to 1). Call this from the draw() of the knob.
// `gap` is the distance from the edge of the knob to the ring.
static inline void epDrawKnobModulation(NVGcontext* vg, app::Knob* knob, float setting, float used, float gap = 3.2f) {
	// The same travel as the knob. NanoVG angles start at 3 o'clock.
	const NVGcolor modulation = epPanelColors(epDarkPanel(knob->module)).modulation;
	const float a0 = knob->minAngle - 0.5f * M_PI;
	const float a1 = knob->maxAngle - 0.5f * M_PI;
	const float radius = knob->box.size.x / 2.f + gap;
	nvgSave(vg);
	nvgTranslate(vg, knob->box.size.x / 2.f, knob->box.size.y / 2.f);
	nvgLineCap(vg, NVG_ROUND);
	nvgStrokeWidth(vg, 1.5f);
	nvgBeginPath(vg);
	nvgArc(vg, 0, 0, radius, a0, a1, NVG_CW);
	nvgStrokeColor(vg, nvgRGB(172, 172, 172));
	nvgStroke(vg);
	if (std::fabs(used - setting) > 0.004f) {
		nvgBeginPath(vg);
		nvgArc(vg, 0, 0, radius, a0 + (a1 - a0) * std::min(setting, used), a0 + (a1 - a0) * std::max(setting, used), NVG_CW);
		nvgStrokeColor(vg, modulation);
		nvgStroke(vg);
	}
	// The end mark stays visible when the voltage is zero.
	float end = a0 + (a1 - a0) * used;
	nvgBeginPath(vg);
	nvgCircle(vg, radius * std::cos(end), radius * std::sin(end), 1.8f);
	nvgFillColor(vg, modulation);
	nvgFill(vg);
	nvgRestore(vg);
}


// Panel screw of the plugin: a steel head with a "spin pair" mark (a bar with a solid dot
// at one end and a ring at the other end), in place of a slot.
struct EpScrew : widget::Widget {
	float angle = 0.f;

	EpScrew() {
		box.size = Vec(RACK_GRID_WIDTH, RACK_GRID_WIDTH);
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float c = box.size.x / 2.f;
		// Shadow below the head.
		nvgBeginPath(vg);
		nvgCircle(vg, c + 0.4f, c + 0.8f, 6.6f);
		nvgFillColor(vg, nvgRGBA(0, 0, 0, 45));
		nvgFill(vg);
		// Head: steel, light at the top left.
		nvgBeginPath(vg);
		nvgCircle(vg, c, c, 6.3f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 2, 2, 13, 13, nvgRGB(236, 236, 236), nvgRGB(132, 132, 132)));
		nvgFill(vg);
		nvgStrokeColor(vg, nvgRGB(100, 100, 100));
		nvgStrokeWidth(vg, 0.7f);
		nvgStroke(vg);
		// Shallow dish in the head.
		nvgBeginPath(vg);
		nvgCircle(vg, c, c, 4.6f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 3, 3, 12, 12, nvgRGB(168, 168, 168), nvgRGB(214, 214, 214)));
		nvgFill(vg);
		// Spin pair.
		const NVGcolor ink = nvgRGB(38, 38, 38);
		nvgSave(vg);
		nvgTranslate(vg, c, c);
		nvgRotate(vg, angle);
		nvgBeginPath(vg);
		nvgMoveTo(vg, -2.6f, 0);
		nvgLineTo(vg, 2.6f, 0);
		nvgStrokeColor(vg, ink);
		nvgStrokeWidth(vg, 0.9f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, -2.9f, 0, 1.35f);
		nvgFillColor(vg, ink);
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, 2.9f, 0, 1.15f);
		nvgFillColor(vg, nvgRGB(214, 214, 214));
		nvgFill(vg);
		nvgStrokeColor(vg, ink);
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

// Adds the screws to a module panel. Call it after setPanel() (it uses the panel width), and
// after the other children, so that the screws are on top.
// The two screws on a diagonal are an "entangled" pair: the same axis, but opposite directions.
// Each pair gets a new random angle each time the panel is made (patch load, new module,
// module browser). The angles are not saved in the patch.
// A panel of 4 HP or less gets only one pair: on 3 HP or less, one screw in the centre at the top
// and one at the bottom; on 4 HP, top left and bottom right.
static inline void epAddScrews(app::ModuleWidget* mw) {
	const float pairA = 2.f * M_PI * random::uniform();
	const float pairB = 2.f * M_PI * random::uniform();
	const float left = RACK_GRID_WIDTH;
	const float right = mw->box.size.x - 2 * RACK_GRID_WIDTH;
	const float bottom = RACK_GRID_HEIGHT - RACK_GRID_WIDTH;
	auto add = [&](float x, float y, float angle) {
		EpScrew* screw = new EpScrew;
		screw->box.pos = Vec(x, y);
		screw->angle = angle;
		mw->addChild(screw);
	};
	if (mw->box.size.x <= 3 * RACK_GRID_WIDTH) {
		const float centre = (mw->box.size.x - RACK_GRID_WIDTH) / 2.f;
		add(centre, 0, pairA);
		add(centre, bottom, pairA + M_PI);
		return;
	}
	add(left, 0, pairA);
	add(right, bottom, pairA + M_PI);
	if (mw->box.size.x > 4 * RACK_GRID_WIDTH) {
		add(right, 0, pairB);
		add(left, bottom, pairB + M_PI);
	}
}
