#include "plugin.hpp"
#include "BounceCore.hpp"
#include "BounceLink.hpp"
#include "BounceUi.hpp"
#include "EpUi.hpp"
#include <atomic>

struct Bounce : EpDisplayModule {
    enum { SPEED, PARAMS_LEN };
    enum { INITIAL, SAMPLE_HOLD, RESET, INPUTS_LEN };
    enum { X, OUTPUTS_LEN };
    std::atomic<int> polyphony{1}, range{0}, activeChannels{1}, startX{0};
    // Random starts in LCD units. -1 means this channel needs its first draw.
    std::atomic<int> randomStarts[16];
    bounce::Ball balls[16];
    dsp::SchmittTrigger triggers[16], resetTriggers[16];
    double held[16]={}, accumulator[16]={}, dropPosition[16]={};
    bounce::Smoother smootherX[16];
    bounce::SmoothingCoeffs smoothCoeffs;
    int initial[16]={}, previousChannels=0;
    bool previousInitial=false, previousHold=false;
    float lastSmooth=-1.f;
    double lastSampleTime=0.;

    Bounce() {
        for (auto& start : randomStarts) start = -1;
        menuChoice("Output range", range, {"0–10 V", "0–5 V", "0–3 V", "0–2 V", "0–1 V", "±10 V", "±5 V", "±3 V", "±2 V", "±1 V"});
        menuNumber("Polyphony (when Initial unpatched)", polyphony, 1, 16);
        configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, 0);
        configParam(SPEED,0,100,10,"Speed","%");
        configInput(INITIAL,"Initial X (0–10V = 0–10000; changes re-drop)");
        configInput(SAMPLE_HOLD,"Sample and hold trigger");
        configInput(RESET,"Reset (re-drop at initial position)");
        configOutput(X,"X position");
        // Buffers for the Bounce View expander (it reads them; see BounceLink.hpp).
        rightExpander.producerMessage=new BounceLink;
        rightExpander.consumerMessage=new BounceLink;
    }
    ~Bounce() override {
        delete static_cast<BounceLink*>(rightExpander.producerMessage);
        delete static_cast<BounceLink*>(rightExpander.consumerMessage);
    }
    void onReset() override {
        EpDisplayModule::onReset();
        polyphony=1; range=0; previousChannels=0;
        for (auto& start : randomStarts) start = -1;
        lastSmooth=-1.f; lastSampleTime=0.; smoothCoeffs.active=false;
        for(auto& s:smootherX) s.reset();
        for(auto& time:accumulator) time=0;
        previousInitial=previousHold=false;
        for(auto& trigger:triggers) trigger.reset();
        for(auto& trigger:resetTriggers) trigger.reset();
    }
    json_t* dataToJson() override {
        json_t* root = EpDisplayModule::dataToJson();
        json_object_set_new(root, "polyphony", json_integer(polyphony.load()));
        json_object_set_new(root, "range", json_integer(range.load()));
        json_t* starts = json_array();
        for (const auto& start : randomStarts) {
            int value = start.load();
            if (value < 0) break;
            json_array_append_new(starts, json_integer(value));
        }
        json_object_set_new(root, "randomStarts", starts);
        return root;
    }
    void dataFromJson(json_t* root) override {
        EpDisplayModule::dataFromJson(root);
        json_t* p=json_object_get(root,"polyphony");
        if(json_is_integer(p)) polyphony=std::max<json_int_t>(1,std::min<json_int_t>(16,json_integer_value(p)));
        p=json_object_get(root,"range");
        if(json_is_integer(p)) range=std::max<json_int_t>(0,std::min<json_int_t>(9,json_integer_value(p)));
        json_t* starts = json_object_get(root, "randomStarts");
        for (int c = 0; c < 16; ++c) {
            json_t* entry = json_array_get(starts, c);
            json_int_t value = json_integer_value(entry);
            randomStarts[c] = json_is_integer(entry) && value >= 0 && value <= 10000 ? int(value) : -1;
        }
        previousInitial=false;
        previousChannels=0;
    }
    void process(const ProcessArgs& args) override {
        bool connected=inputs[INITIAL].isConnected(), hold=inputs[SAMPLE_HOLD].isConnected();
        int channels=connected ? clamp(inputs[INITIAL].getChannels(),1,16) : polyphony.load();
        for (int c = channels; c < previousChannels; ++c)
            randomStarts[c] = -1;
        for(int c=0;c<channels;++c) {
            float v=inputs[INITIAL].getVoltage(c);
            if(!std::isfinite(v)) v=0;
            int value=int(std::round(clamp(v,0.f,10.f)*1000.f));
            bool fresh=c>=previousChannels;
            if(fresh || connected!=previousInitial || (connected && value!=initial[c])) {
                // Random starts are rounded to the same 0-10000 grid as the Initial input,
                // so a displayed start X, patched into Initial, reproduces the run exactly.
                int start = value;
                if (!connected) {
                    start = randomStarts[c].load();
                    if (previousInitial || start < 0) {
                        start = int(std::round(random::uniform() * 10000.));
                        randomStarts[c] = start;
                    }
                }
                dropPosition[c] = start / 10000.;
                balls[c].drop(dropPosition[c]);
                accumulator[c]=0;
                initial[c]=value;
                if(fresh) { held[c]=balls[c].position(); triggers[c].reset(); resetTriggers[c].reset(); resetTriggers[c].process(0.f,0.1f,1.f); }
            }
            if(hold && !previousHold) { held[c]=balls[c].position(); triggers[c].reset(); }
            float resetGate=inputs[RESET].isConnected()
                ? inputs[RESET].getVoltage(inputs[RESET].getChannels()==1 ? 0 : c) : 0.f;
            if(resetTriggers[c].process(resetGate,0.1f,1.f)) {
                balls[c].drop(dropPosition[c]);
                accumulator[c]=0;
            } else {
                // Each voice has its own phase so a poly reset cannot disturb others.
                accumulator[c]+=args.sampleTime*(params[SPEED].getValue()*0.05);
                while(accumulator[c]>=0.0005) {
                    balls[c].step(0.0005);
                    accumulator[c]-=0.0005;
                }
            }
        }
        // Reset precedes S&H: simultaneous edges sample the exact drop position.
        outputs[X].setChannels(channels);
        activeChannels.store(channels,std::memory_order_relaxed);
        startX.store(int(std::round(dropPosition[0]*10000.)),std::memory_order_relaxed);
        int outputRange=range.load();
        bool hasView=rightExpander.module && rightExpander.module->model && rightExpander.module->model->slug=="BounceView";
        float smooth=0.f;
        if(hasView) {
            const BounceViewLink* viewLink=static_cast<const BounceViewLink*>(rightExpander.module->leftExpander.consumerMessage);
            if(viewLink) smooth=viewLink->smooth;
        }
        if(smooth!=lastSmooth || double(args.sampleTime)!=lastSampleTime) {
            lastSmooth=smooth; lastSampleTime=double(args.sampleTime);
            smoothCoeffs.update(smooth,lastSampleTime);
        }
        for(int c=0;c<channels;++c) {
            if(hold) {
                float gate=inputs[SAMPLE_HOLD].getVoltage(inputs[SAMPLE_HOLD].getChannels()==1 ? 0 : c);
                if(triggers[c].process(gate,0.1f,1.f)) held[c]=balls[c].position();
            } else held[c]=balls[c].position();
            if(c>=previousChannels) smootherX[c].reset();
            double outX=smootherX[c].process(held[c],smoothCoeffs);
            outputs[X].setVoltage(bounce::voltage(outX,outputRange),c);
        }
        if(hasView) {
            BounceLink* link=static_cast<BounceLink*>(rightExpander.producerMessage);
            link->channels=channels; link->range=outputRange;
            for(int c=0;c<channels;++c) {
                link->x[c]=balls[c].x; link->y[c]=balls[c].y;
                link->impacts[c]=balls[c].impacts; link->drops[c]=balls[c].drops;
            }
            rightExpander.requestMessageFlip();
        }
        previousChannels=channels; previousInitial=connected; previousHold=hold;
    }
};

namespace bouncePanel {
const Vec speed(45, 174);
const Vec initial(45, 234);
const Vec sampleHold(24, 290);
const Vec reset(66, 290);
const Vec output(45, 348);
}
struct BounceLabels : EpPanelArtwork {
    void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(!font) return;
        // Plate behind the output (the same as on the other modules of the plugin).
        epDrawOutputPlate(args.vg, colors.outputPlate, bouncePanel::output.x, bouncePanel::output.x, bouncePanel::output.y - 22);
        nvgFontFaceId(args.vg,font->handle);
        nvgTextAlign(args.vg,NVG_ALIGN_CENTER|NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg,colors.label);
        nvgFontSize(args.vg,13);
        nvgText(args.vg,45,29,"bounce",nullptr);  // low: space below the screws
        nvgFontSize(args.vg,10);
        auto label = [&](Vec center, float offset, const char* text) {
            nvgText(args.vg, center.x, center.y - offset, text, nullptr);
        };
        label(bouncePanel::speed, 25, "SPEED");
        label(bouncePanel::initial, 22, "INITIAL");
        label(bouncePanel::sampleHold, 22, "S&H");
        label(bouncePanel::reset, 22, "RESET");
        label(bouncePanel::output, 22, "X");
    }
};
// LCD readout: live poly channel count, output range and channel 1 start X.
struct BounceDisplay : TransparentWidget {
    Bounce* module=nullptr;
    void draw(const DrawArgs& args) override {
        epDrawLcdBody(args.vg, box.size, module, nvgRGB(16,23,15));
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(!font) return;
        static const char* ranges[]={"0–10 V","0–5 V","0–3 V","0–2 V","0–1 V","±10 V","±5 V","±3 V","±2 V","±1 V"};
        int channels=module ? module->activeChannels.load(std::memory_order_relaxed) : 1;
        int range=module ? module->range.load() : 0;
        range=std::max(0,std::min(9,range));
        const auto& ink = epDisplayInk(module);
        nvgFontFaceId(args.vg,font->handle);
        auto row = [&](float y, const char* label, const std::string& value) {
            nvgFontSize(args.vg, 11);
            nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            nvgFillColor(args.vg, ink.shade(0.76f));
            nvgText(args.vg, 4, y, label, nullptr);
            nvgFontSize(args.vg, 14);
            nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            nvgFillColor(args.vg, ink.bright);
            nvgText(args.vg, box.size.x - 4, y, value.c_str(), nullptr);
        };
        const float rowHeight = box.size.y / 3.f;
        row(0.5f * rowHeight, "POLY", std::to_string(channels));
        row(1.5f * rowHeight, "OUT", ranges[range]);
        row(2.5f * rowHeight, "INIT", std::to_string(module ? module->startX.load(std::memory_order_relaxed) : 0));
    }
};
struct BounceWidget : EpModuleWidget {
    BounceWidget(Bounce* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/Bounce.svg")));
        // The labels are first: they draw the plate of the output, and the jack must be on top of it.
        auto labels=new BounceLabels; labels->box.size=box.size; addChild(labels);
        addParam(createParamCentered<RoundBlackKnob>(bouncePanel::speed,module,Bounce::SPEED));
        addInput(createInputCentered<BounceInputJack>(bouncePanel::initial,module,Bounce::INITIAL));
        addInput(createInputCentered<BounceInputJack>(bouncePanel::sampleHold,module,Bounce::SAMPLE_HOLD));
        addInput(createInputCentered<BounceInputJack>(bouncePanel::reset,module,Bounce::RESET));
        addOutput(createOutputCentered<BounceOutputJack>(bouncePanel::output,module,Bounce::X));
        auto display=new BounceDisplay; display->module=module;
        display->box.pos=Vec(5,44); display->box.size=Vec(80,88); addChild(display);
        epAddScrews(this);
    }
    void appendContextMenu(Menu* menu) override {
        auto* m=dynamic_cast<Bounce*>(module); if(!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem("Output range",{"0–10 V","0–5 V","0–3 V","0–2 V","0–1 V","±10 V","±5 V","±3 V","±2 V","±1 V"},
            [m](){return m->range.load();},[m](int value){m->range=value;}));
        std::vector<std::string> counts;
        for(int i=1;i<=16;++i) counts.push_back(std::to_string(i));
        menu->addChild(createIndexSubmenuItem("Polyphony (when Initial unpatched)",counts,
            [m](){return m->polyphony.load()-1;},[m](int value){m->polyphony=value+1;}));
        m->addPanelThemeMenu(menu);
        m->addDisplayColorMenu(menu);
    }
};
Model* modelBounce=createModel<Bounce,BounceWidget>("Bounce");
