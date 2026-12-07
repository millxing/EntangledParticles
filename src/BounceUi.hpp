#pragma once
#include "plugin.hpp"

// Jack with a ring that lights when a cable is connected (red for inputs, green for outputs).
struct BounceJack : app::PortWidget {
    NVGcolor ring;
    explicit BounceJack(NVGcolor color) : ring(color) { box.size=Vec(26,26); }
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
struct BounceInputJack : BounceJack { BounceInputJack() : BounceJack(nvgRGB(255,42,42)) {} };
struct BounceOutputJack : BounceJack { BounceOutputJack() : BounceJack(nvgRGB(40,230,90)) {} };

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
