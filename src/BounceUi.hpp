#pragma once
#include "plugin.hpp"

// Jack: metal bezel, black body with a dark ring, and a hole.
// It has no connection light: a cable plug covers the jack.
struct BounceJack : app::PortWidget {
    BounceJack() { box.size=Vec(26,26); }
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
struct BounceInputJack : BounceJack {};
struct BounceOutputJack : BounceJack {};

// Cable indicator beside a jack. A patched cable plug covers the jack itself,
// so this LED sits to the right of the plug: red for inputs, green for the output.
struct ConnectionLed : TransparentWidget {
    Module* module=nullptr;
    bool isOutput=false;
    int portId=0;
    NVGcolor color;
    ConnectionLed() { box.size=Vec(6,6); }
    bool lit() const {
        if(!module) return false;
        return isOutput ? module->outputs[portId].isConnected() : module->inputs[portId].isConnected();
    }
    void draw(const DrawArgs& args) override {
        NVGcontext* vg=args.vg;
        nvgBeginPath(vg);
        nvgCircle(vg,3,3,2.7f);
        nvgFillColor(vg,nvgRGB(60,60,60));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg,3,3,2.f);
        nvgFillColor(vg,lit() ? color : nvgRGB(35,35,35));
        nvgFill(vg);
    }
    void drawLayer(const DrawArgs& args, int layer) override {
        if(layer==1 && lit()) {
            NVGcontext* vg=args.vg;
            NVGcolor glow=color; glow.a=0.4f;
            nvgBeginPath(vg);
            nvgCircle(vg,3,3,4.6f);
            nvgFillColor(vg,glow);
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgCircle(vg,3,3,2.f);
            nvgFillColor(vg,color);
            nvgFill(vg);
        }
        Widget::drawLayer(args,layer);
    }
};
