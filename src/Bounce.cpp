#include "plugin.hpp"
#include "BounceCore.hpp"
#include "BounceLink.hpp"
#include "BounceUi.hpp"
#include "EpUi.hpp"
#include <atomic>

struct Bounce : Module {
    enum { SPEED, PARAMS_LEN };
    enum { INITIAL, SAMPLE_HOLD, RESET, INPUTS_LEN };
    enum { X, OUTPUTS_LEN };
    std::atomic<int> polyphony{1}, range{0}, activeChannels{1}, startX{0};
    bounce::Ball balls[16];
    dsp::SchmittTrigger triggers[16], resetTriggers[16];
    double held[16]={}, accumulator[16]={}, dropPosition[16]={};
    int initial[16]={}, previousChannels=0;
    bool previousInitial=false, previousHold=false;

    Bounce() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, 0);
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
        polyphony=1; range=0; previousChannels=0;
        for(auto& time:accumulator) time=0;
        previousInitial=previousHold=false;
        for(auto& trigger:triggers) trigger.reset();
        for(auto& trigger:resetTriggers) trigger.reset();
    }
    json_t* dataToJson() override {
        return json_pack("{s:i,s:i}","polyphony",polyphony.load(),"range",range.load());
    }
    void dataFromJson(json_t* root) override {
        json_t* p=json_object_get(root,"polyphony");
        if(json_is_integer(p)) polyphony=std::max<json_int_t>(1,std::min<json_int_t>(16,json_integer_value(p)));
        p=json_object_get(root,"range");
        if(json_is_integer(p)) range=std::max<json_int_t>(0,std::min<json_int_t>(9,json_integer_value(p)));
        previousChannels=0;
    }
    void process(const ProcessArgs& args) override {
        bool connected=inputs[INITIAL].isConnected(), hold=inputs[SAMPLE_HOLD].isConnected();
        int channels=connected ? clamp(inputs[INITIAL].getChannels(),1,16) : polyphony.load();
        for(int c=0;c<channels;++c) {
            float v=inputs[INITIAL].getVoltage(c);
            if(!std::isfinite(v)) v=0;
            int value=int(std::round(clamp(v,0.f,10.f)*1000.f));
            bool fresh=c>=previousChannels;
            if(fresh || connected!=previousInitial || (connected && value!=initial[c])) {
                // Random starts are rounded to the same 0-10000 grid as the Initial input,
                // so a displayed start X, patched into Initial, reproduces the run exactly.
                dropPosition[c]=connected ? value/10000. : std::round(random::uniform()*10000.)/10000.;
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
        for(int c=0;c<channels;++c) {
            if(hold) {
                float gate=inputs[SAMPLE_HOLD].getVoltage(inputs[SAMPLE_HOLD].getChannels()==1 ? 0 : c);
                if(triggers[c].process(gate,0.1f,1.f)) held[c]=balls[c].position();
            } else held[c]=balls[c].position();
            outputs[X].setVoltage(bounce::voltage(held[c],outputRange),c);
        }
        if(rightExpander.module && rightExpander.module->model && rightExpander.module->model->slug=="BounceView") {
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

struct BounceLabels : TransparentWidget {
    void draw(const DrawArgs& args) override {
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(!font) return;
        // Plate behind the output (the same as on the other modules of the plugin).
        epDrawOutputPlate(args.vg,45,45,326);
        nvgFontFaceId(args.vg,font->handle);
        nvgTextAlign(args.vg,NVG_ALIGN_CENTER|NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg,nvgRGB(25,25,25));
        nvgFontSize(args.vg,13);
        nvgText(args.vg,45,29,"bounce",nullptr);  // low: space below the screws
        nvgFontSize(args.vg,10);
        const char* labels[]={"SPEED","INITIAL","S&H","RESET","X"};
        const float ys[]={107,170,222,274,326};
        for(int i=0;i<5;++i) nvgText(args.vg,45,ys[i],labels[i],nullptr);
    }
};
// Small LCD-style readout: live poly channel count, output range and channel 1 start X.
struct BounceDisplay : TransparentWidget {
    Bounce* module=nullptr;
    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg,0,0,box.size.x,box.size.y,3);
        nvgFillColor(args.vg,nvgRGB(16,23,15));
        nvgFill(args.vg);
        nvgStrokeColor(args.vg,nvgRGB(136,136,136));
        nvgStrokeWidth(args.vg,0.8f);
        nvgStroke(args.vg);
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(!font) return;
        static const char* ranges[]={"0–10 V","0–5 V","0–3 V","0–2 V","0–1 V","±10 V","±5 V","±3 V","±2 V","±1 V"};
        int channels=module ? module->activeChannels.load(std::memory_order_relaxed) : 1;
        int range=module ? module->range.load() : 0;
        range=std::max(0,std::min(9,range));
        nvgFontFaceId(args.vg,font->handle);
        nvgFontSize(args.vg,9);
        nvgTextAlign(args.vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg,nvgRGB(79,138,92));
        nvgText(args.vg,5,9,"POLY",nullptr);
        nvgText(args.vg,5,19,"OUT",nullptr);
        nvgText(args.vg,5,29,"INIT",nullptr);
        nvgTextAlign(args.vg,NVG_ALIGN_RIGHT|NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg,nvgRGB(143,227,160));
        nvgText(args.vg,box.size.x-5,9,std::to_string(channels).c_str(),nullptr);
        nvgText(args.vg,box.size.x-5,19,ranges[range],nullptr);
        nvgText(args.vg,box.size.x-5,29,std::to_string(module ? module->startX.load(std::memory_order_relaxed) : 0).c_str(),nullptr);
    }
};
struct BounceWidget : ModuleWidget {
    BounceWidget(Bounce* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/Bounce.svg")));
        // The labels are first: they draw the plate of the output, and the jack must be on top of it.
        auto labels=new BounceLabels; labels->box.size=box.size; addChild(labels);
        addParam(createParamCentered<RoundBlackKnob>(Vec(45,132),module,Bounce::SPEED));
        addInput(createInputCentered<BounceInputJack>(Vec(45,192),module,Bounce::INITIAL));
        addInput(createInputCentered<BounceInputJack>(Vec(45,244),module,Bounce::SAMPLE_HOLD));
        addInput(createInputCentered<BounceInputJack>(Vec(45,296),module,Bounce::RESET));
        addOutput(createOutputCentered<BounceOutputJack>(Vec(45,348),module,Bounce::X));
        auto addLed=[&](bool output,int id,float y,NVGcolor color){
            auto* led=new ConnectionLed;
            led->module=module; led->isOutput=output; led->portId=id; led->color=color;
            led->box.pos=Vec(76-3,y-3);
            addChild(led);
        };
        const NVGcolor red=nvgRGB(255,42,42), green=nvgRGB(40,230,90);
        addLed(false,Bounce::INITIAL,192,red);
        addLed(false,Bounce::SAMPLE_HOLD,244,red);
        addLed(false,Bounce::RESET,296,red);
        addLed(true,Bounce::X,348,green);
        auto display=new BounceDisplay; display->module=module;
        display->box.pos=Vec(10,48); display->box.size=Vec(70,38); addChild(display);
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
    }
};
Model* modelBounce=createModel<Bounce,BounceWidget>("Bounce");
