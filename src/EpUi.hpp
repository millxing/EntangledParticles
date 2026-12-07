#pragma once
#include "plugin.hpp"

// Shared panel parts for Entangled Particles modules (same style as Bounce).

// Font of the panel labels and the LCD displays.
static inline std::shared_ptr<window::Font> epFont() {
    return APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
}

// Jack with a ring that lights when a cable is connected (red for inputs, green for outputs).
struct EpJack : app::PortWidget {
    NVGcolor ring;
    explicit EpJack(NVGcolor color) : ring(color) { box.size=Vec(26,26); }
    bool lit() {
        if(!module) return false;
        engine::Port* port=getPort();
        return port && port->isConnected();
    }
    void drawRing(NVGcontext* vg, NVGcolor color, float width) {
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,8.6f);
        nvgStrokeColor(vg,color);
        nvgStrokeWidth(vg,width);
        nvgStroke(vg);
    }
    void draw(const DrawArgs& args) override {
        NVGcontext* vg=args.vg;
        // Outer metal bezel.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,12.5f);
        nvgFillPaint(vg,nvgLinearGradient(vg,3,3,23,23,nvgRGB(200,200,200),nvgRGB(70,70,70)));
        nvgFill(vg);
        // Black body.
        nvgBeginPath(vg);
        nvgCircle(vg,13,13,10.5f);
        nvgFillColor(vg,nvgRGB(21,21,21));
        nvgFill(vg);
        // Ring: dark when empty, colored when a cable is connected.
        drawRing(vg,lit() ? ring : nvgRGB(44,44,44),1.8f);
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
    void drawLayer(const DrawArgs& args, int layer) override {
        // Glow stays visible when Rack dims the room.
        if(layer==1 && lit()) {
            NVGcolor glow=ring; glow.a=0.35f;
            drawRing(args.vg,glow,4.f);
            drawRing(args.vg,ring,1.8f);
        }
        Widget::drawLayer(args,layer);
    }
};
struct EpInputJack : EpJack { EpInputJack() : EpJack(nvgRGB(255,42,42)) {} };
struct EpOutputJack : EpJack { EpOutputJack() : EpJack(nvgRGB(40,230,90)) {} };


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
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 3);
		nvgFillColor(args.vg, EP_LCD_BACK);
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, nvgRGB(136, 136, 136));
		nvgStrokeWidth(args.vg, 0.8f);
		nvgStroke(args.vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		std::shared_ptr<window::Font> font = epFont();
		if (layer == 1 && font && labels) {
			NVGcontext* vg = args.vg;
			int current = index();
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 10);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, EP_LCD_GREEN);
			nvgText(vg, box.size.x / 2.f, 8.f, labels[current], nullptr);
			// One mark for each setting. The bright mark is the setting in use.
			float markWidth = 7.f;
			float left = box.size.x / 2.f - (labelCount * markWidth + (labelCount - 1) * 3.f) / 2.f;
			for (int i = 0; i < labelCount; ++i) {
				nvgBeginPath(vg);
				nvgRect(vg, left + i * (markWidth + 3.f), 15.f, markWidth, 1.6f);
				nvgFillColor(vg, i == current ? EP_LCD_GREEN : nvgRGB(52, 66, 58));
				nvgFill(vg);
			}
		}
		Widget::drawLayer(args, layer);
	}
};


// Colour for a value that a voltage changes at this moment (blue, on the light panel).
static const NVGcolor EP_MOD_ON_PANEL = nvgRGB(0x16, 0x5c, 0xa8);

// Modulation marks around a knob: a faint ring of the full travel, a blue arc from the knob
// setting to the value in use (knob + voltage), and a blue dot at the value in use.
// `setting` and `used` are fractions of the travel (0 to 1). Call this from the draw() of the knob.
// `gap` is the distance from the edge of the knob to the ring.
static inline void epDrawKnobModulation(NVGcontext* vg, app::Knob* knob, float setting, float used, float gap = 3.2f) {
	// The same travel as the knob. NanoVG angles start at 3 o'clock.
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
		nvgStrokeColor(vg, EP_MOD_ON_PANEL);
		nvgStroke(vg);
	}
	// The end mark stays visible when the voltage is zero.
	float end = a0 + (a1 - a0) * used;
	nvgBeginPath(vg);
	nvgCircle(vg, radius * std::cos(end), radius * std::sin(end), 1.8f);
	nvgFillColor(vg, EP_MOD_ON_PANEL);
	nvgFill(vg);
	nvgRestore(vg);
}
