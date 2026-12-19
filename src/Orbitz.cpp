#include "plugin.hpp"
#include "EpUi.hpp"
#include "EpCvRange.hpp"
#include "OrbitzCore.hpp"

struct OrbitzSeedQuantity : ParamQuantity {
    std::string getDisplayValueString() override;
};

struct Orbitz : EpDisplayModule {
    enum { LENGTH, DENSITY, DETAIL, SMOOTH, SEED, EVOLVE, NEW, PARAMS_LEN };
    enum { CLOCK, RESET, PHASE, SEED_CV, SAMPLE_HOLD, INPUTS_LEN };
    enum { CV, OUTPUTS_LEN };
    enum Mode { FREE, LEARN, SYNC, EXTERNAL };
    std::atomic<int> range{6}, polyphony{1}, displayMode{FREE};
    std::atomic<float> playhead{0}, offset{0}, seconds{0};
    dsp::SchmittTrigger clockEdge, resetEdge;
    dsp::BooleanTrigger newEdge;
    dsp::SchmittTrigger sampleEdge[16];
    double held[16] = {};
    int heldChannels = 0;
    std::atomic<int> displaySeed[16];
    // Negative means the manual parameter controls the knob.
    std::atomic<int> seedOverride{-1};
    std::atomic<int> displayChannels{1};
    std::atomic<bool> showAll{true};

    int traceCount(int channels) const {
        return showAll.load() ? channels : 1;
    }
    int mode = -1, beat = 0;
    double phase = 0, drift = 0, elapsed = 0, period = 0;
    bool started = false, pendingReset = false;

    Orbitz() {
        for (auto& seed : displaySeed) seed.store(42);
        menuChoice("Output range", range, epCv::ranges());
        menuNumber("Polyphony", polyphony, 1, 16);
        menuChoice("Display channels", showAll, {"First channel", "All channels"});
        configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, 0);
        configParam(LENGTH,1,128,16,"Length (seconds or clock pulses)")->snapEnabled = true;
        configParam(DENSITY,2,48,8,"Density");
        configParam(DETAIL,0,1,.35,"Detail","%",0,100);
        configParam(SMOOTH,0,1,.25,"Smooth","%",0,100);
        configParam<OrbitzSeedQuantity>(SEED,0,9999,42,"Seed")->snapEnabled = true;
        configParam(EVOLVE,0,1,0,"Evolve","%",0,100);
        configButton(NEW,"New seed");
        configInput(CLOCK,"Clock");
        configInput(RESET,"Reset (learn interval without clock)");
        configInput(PHASE,"Phase (0–10 V overrides clock and reset)");
        configInput(SEED_CV,"Seed (0–10 V overrides Seed and New)");
        configInput(SAMPLE_HOLD,"Sample and hold trigger");
        configOutput(CV,"Loop");
    }
    json_t* dataToJson() override {
        json_t* root = EpDisplayModule::dataToJson();
        json_object_set_new(root,"outputRange",json_integer(range.load()));
        json_object_set_new(root,"polyphony",json_integer(polyphony.load()));
        json_object_set_new(root,"showAllChannels",json_boolean(showAll.load()));
        return root;
    }
    void dataFromJson(json_t* root) override {
        EpDisplayModule::dataFromJson(root);
        showAll = !json_is_false(json_object_get(root,"showAllChannels"));
        polyphony = clamp(int(json_integer_value(json_object_get(root,"polyphony"))),1,16);
        if (auto* saved = json_object_get(root,"outputRange")) {
            range = clamp(int(json_integer_value(saved)),0,9);
        } else {
            // Early Orbitz patches stored ±5 V, 0–10 V and 0–5 V in this order.
            static const int legacy[] = {6,0,1};
            range = legacy[clamp(int(json_integer_value(json_object_get(root,"range"))),0,2)];
        }
    }
    void onReset() override {
        EpDisplayModule::onReset();
        mode = -1;
        range = 6;
        polyphony = 1;
        showAll = true;
        newEdge.reset();
        heldChannels = 0;
        seedOverride = -1;
    }
    orbitz::Curve curve() {
        orbitz::Curve c;
        c.seed = int(std::round(params[SEED].getValue()));
        c.density = params[DENSITY].getValue();
        c.detail = params[DETAIL].getValue();
        c.smooth = params[SMOOTH].getValue();
        return c;
    }
    void process(const ProcessArgs& args) override {
        int next = inputs[PHASE].isConnected() ? EXTERNAL :
            inputs[CLOCK].isConnected() ? SYNC : inputs[RESET].isConnected() ? LEARN : FREE;
        if (next != mode) {
            mode = next;
            started = pendingReset = false;
            beat = 0;
            phase = elapsed = period = drift = 0;
            clockEdge.reset();
            resetEdge.reset();
            clockEdge.process(0.f);
            resetEdge.process(0.f);
            displayMode.store(mode);
        }
        if (newEdge.process(params[NEW].getValue() > .5f) && !inputs[SEED_CV].isConnected())
            params[SEED].setValue((int(params[SEED].getValue())+1+random::u32()%9999)%10000);
        int length = std::max(1,int(std::round(params[LENGTH].getValue())));
        double dt = 1./args.sampleRate;
        double previous = phase;
        bool reset = resetEdge.process(inputs[RESET].getVoltage(),.1f,1.f);
        bool clock = clockEdge.process(inputs[CLOCK].getVoltage(),.1f,1.f);
        if (mode == EXTERNAL) {
            phase = clamp(inputs[PHASE].getVoltage(),0.f,10.f)*.1;
        } else if (mode == FREE) {
            phase = orbitz::wrap(phase + dt/length);
        } else if (mode == LEARN) {
            if (reset) {
                if (started) period = elapsed;
                started = true;
                phase = elapsed = 0;
            } else if (period > 0) {
                phase = orbitz::wrap(elapsed/period);
            }
            elapsed += dt;
        } else {
            // A reset between pulses arms beat zero for the next clock.
            if (reset) {
                pendingReset = true;
                beat = 0;
            }
            if (clock) {
                if (started) period = elapsed;
                beat = (!started || pendingReset) ? 0 : (beat+1)%length;
                pendingReset = false;
                started = true;
                elapsed = 0;
            }
            double fraction = period > 0 ? std::min(1.,elapsed/period) : 0.;
            phase = pendingReset ? 0 : orbitz::wrap((beat+fraction)/length);
            elapsed += dt;
        }
        // Integrate signed travel across the wrap, including reverse ramps.
        double travel = phase-previous;
        if (!reset || mode == EXTERNAL)
            drift += (travel-std::round(travel))*params[EVOLVE].getValue();
        auto c = curve();
        const int r = range.load();
        const int seeds = inputs[SEED_CV].getChannels();
        const int channels = seeds > 1 ? seeds : polyphony.load();
        const bool hold = inputs[SAMPLE_HOLD].isConnected();
        outputs[CV].setChannels(channels);
        for (int ch=0; ch<channels; ++ch) {
            if (seeds) {
                float v = inputs[SEED_CV].getPolyVoltage(ch);
                c.seed = std::isfinite(v) ? std::min(9999,int(std::round(clamp(v,0.f,10.f)*1000.f))) : 0;
            }
            displaySeed[ch].store(c.seed,std::memory_order_relaxed);
            if (!ch) seedOverride.store(seeds ? c.seed : -1,std::memory_order_relaxed);
            // Sample after timing and seed changes, including a simultaneous reset.
            bool capture = !hold || ch >= heldChannels;
            if (hold) {
                if (capture) {
                    sampleEdge[ch].reset();
                    sampleEdge[ch].process(0.f);
                }
                if (sampleEdge[ch].process(inputs[SAMPLE_HOLD].getPolyVoltage(ch),.1f,1.f))
                    capture = true;
            }
            if (capture) held[ch] = c.sample(phase,drift,ch);
            outputs[CV].setVoltage(epCv::voltage((held[ch]+1)*.5,r),ch);
        }
        heldChannels = hold ? channels : 0;
        displayChannels.store(channels,std::memory_order_relaxed);
        playhead.store(phase,std::memory_order_relaxed);
        offset.store(drift,std::memory_order_relaxed);
        seconds.store(period,std::memory_order_relaxed);
    }
};

std::string OrbitzSeedQuantity::getDisplayValueString() {
    if (module) {
        int seed = static_cast<Orbitz*>(module)->seedOverride.load();
        if (seed >= 0) return string::f("%04d (CV, channel 1)",seed);
    }
    return ParamQuantity::getDisplayValueString();
}

namespace orbitz {
// Rotate only the graphic. The stored parameter always belongs to the user.
struct SeedKnob : RoundBlackKnob {
    int shown = -1;
    float angle = 0.f;

    int overrideSeed() const {
        return module ? static_cast<Orbitz*>(module)->seedOverride.load() : -1;
    }
    void step() override {
        RoundBlackKnob::step();
        int seed = overrideSeed();
        if (seed == shown) return;
        shown = seed;
        if (seed < 0) {
            RoundBlackKnob::onChange(ChangeEvent{});
            return;
        }
        angle = math::rescale(float(seed),0.f,9999.f,minAngle,maxAngle);
        tw->identity();
        tw->rotate(angle,box.size.div(2));
        fb->dirty = true;
    }
    void onChange(const ChangeEvent& e) override {
        RoundBlackKnob::onChange(e);
        // A parameter update from a preset can reset the SVG transform.
        shown = -1;
    }
    void draw(const DrawArgs& args) override {
        RoundBlackKnob::draw(args);
        if (shown < 0) return;
        Vec center = box.size.div(2);
        auto vg = args.vg;
        nvgSave(vg);
        nvgTranslate(vg,center.x,center.y);
        nvgRotate(vg,angle);
        nvgBeginPath(vg);
        nvgRoundedRect(vg,-1.12f,-center.y,2.24f,center.y,.45f);
        nvgCircle(vg,0,-center.y+1.5f,2.f);
        nvgFillColor(vg,epDisplayInk(module).bright);
        nvgFill(vg);
        nvgRestore(vg);
    }
    void onButton(const ButtonEvent& e) override {
        if (overrideSeed() >= 0) return e.stopPropagating();
        RoundBlackKnob::onButton(e);
    }
    void onDoubleClick(const DoubleClickEvent& e) override {
        if (overrideSeed() >= 0) return e.stopPropagating();
        RoundBlackKnob::onDoubleClick(e);
    }
    void onHoverScroll(const HoverScrollEvent& e) override {
        if (overrideSeed() >= 0) return e.stopPropagating();
        RoundBlackKnob::onHoverScroll(e);
    }
    void onDragMove(const DragMoveEvent& e) override {
        if (overrideSeed() < 0) RoundBlackKnob::onDragMove(e);
    }
};

inline Vec knob(int i) { return Vec(32+58*(i%3),160+58*(i/3)); }
inline Vec upper(int i) { return Vec(32+58*i,281); }
inline Vec lower(int i) { return Vec(22.5f+45*i,337); }

struct Labels : EpPanelArtwork {
    void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
        auto font = epFont();
        if (!font) return;
        auto vg = args.vg;
        epDrawOutputPlate(vg,colors.outputPlate,lower(3).x,lower(3).x,316);
        nvgFontFaceId(vg,font->handle);
        nvgTextAlign(vg,NVG_ALIGN_CENTER|NVG_ALIGN_MIDDLE);
        nvgFillColor(vg,colors.label);
        nvgFontSize(vg,16);
        nvgText(vg,90,22,"orbitz",nullptr);
        nvgFontSize(vg,11);
        const char* names[] = {"LENGTH","DENSITY","DETAIL","SMOOTH","SEED","EVOLVE"};
        for (int i=0;i<6;++i) nvgText(vg,knob(i).x,knob(i).y-26,names[i],nullptr);
        const char* top[] = {"NEW","SEED CV","S&H"};
        const char* bottom[] = {"CLK","RESET","PHASE","CV"};
        nvgFontSize(vg,10);
        for (int i=0;i<3;++i) nvgText(vg,upper(i).x,upper(i).y-21,top[i],nullptr);
        for (int i=0;i<4;++i) nvgText(vg,lower(i).x,lower(i).y-21,bottom[i],nullptr);
    }
};

struct Display : TransparentWidget {
    Orbitz* m = nullptr;
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        epDrawLcdBody(vg,box.size,m,nvgRGB(16,23,15));
        auto font = epFont();
        if (!font) return;
        auto c = m ? m->curve() : Curve();
        if (m) c.seed = m->displaySeed[0].load();
        float p = m ? m->playhead.load() : .32f;
        float drift = m ? m->offset.load() : 0;
        int length = m ? int(std::round(m->params[Orbitz::LENGTH].getValue())) : 16;
        int mode = m ? m->displayMode.load() : Orbitz::FREE;
        float period = m ? m->seconds.load() : 0;
        std::string status = string::f("%d SEC",length);
        if (mode == Orbitz::SYNC) status = string::f("%d CLK",length);
        if (mode == Orbitz::LEARN) status = period > 0 ? string::f("%.2f SEC",period) : "LEARNING";
        if (mode == Orbitz::EXTERNAL) status = "PHASE";
        const auto& ink = epDisplayInk(m);
        nvgFontFaceId(vg,font->handle);
        nvgFontSize(vg,12);
        nvgFillColor(vg,ink.bright);
        nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
        nvgText(vg,7,12,status.c_str(),nullptr);
        nvgTextAlign(vg,NVG_ALIGN_RIGHT|NVG_ALIGN_MIDDLE);
        int channels = m ? m->displayChannels.load() : 1;
        nvgText(vg,157,12,string::f("SEED %04d",c.seed).c_str(),nullptr);
        nvgFontSize(vg,11);
        nvgText(vg,157,76,string::f("%d CH",channels).c_str(),nullptr);
        nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
        int range = m ? m->range.load() : 6;
        nvgText(vg,7,76,epCv::ranges()[range].c_str(),nullptr);
        const float mid = 44, amplitude = 21;
        nvgBeginPath(vg);
        for (int i=0;i<=4;++i) {
            nvgMoveTo(vg,7+37.5*i,mid-amplitude);
            nvgLineTo(vg,7+37.5*i,mid+amplitude);
        }
        nvgMoveTo(vg,7,mid);
        nvgLineTo(vg,157,mid);
        nvgStrokeColor(vg,ink.shade(.28f));
        nvgStrokeWidth(vg,.75f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg,7+150*p,mid-amplitude);
        nvgLineTo(vg,7+150*p,mid+amplitude);
        nvgStrokeColor(vg,ink.shade(.65f));
        nvgStroke(vg);
        // Draw channel 1 last so its curve and playhead remain visible.
        int traces = m ? m->traceCount(channels) : 1;
        for (int ch=traces-1; ch>=0; --ch) {
            auto line = c;
            if (ch) line.seed = m->displaySeed[ch].load(std::memory_order_relaxed);
            nvgBeginPath(vg);
            for (int i=0;i<=300;++i) {
                float y = mid-amplitude*line.sample(i/300.,drift,ch);
                if (!i) nvgMoveTo(vg,7,y);
                else nvgLineTo(vg,7+i*.5f,y);
            }
            // Stable hues as voices are added. Spread adjacent channels apart.
            float hue = std::fmod(.56f + (ch-1)*.618034f,1.f);
            nvgStrokeColor(vg,ch ? nvgHSLA(hue,.84f,.69f,traces>8 ? 155 : 210) : ink.bright);
            nvgStrokeWidth(vg,ch ? 1.f : 1.5f);
            nvgStroke(vg);
        }
        nvgBeginPath(vg);
        nvgCircle(vg,7+150*p,mid-amplitude*c.sample(p,drift),3.2);
        nvgFill(vg);
    }
};

struct Panel : EpModuleWidget {
    Panel(Orbitz* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/Orbitz.svg")));
        auto labels = new Labels;
        labels->box.size = box.size;
        addChild(labels);
        auto display = new Display;
        display->m = m;
        display->box.pos = Vec(8,35);
        display->box.size = Vec(164,86);
        addChild(display);
        for (int i=0;i<6;++i) {
            if (i == Orbitz::SEED) addParam(createParamCentered<SeedKnob>(knob(i),m,i));
            else addParam(createParamCentered<RoundBlackKnob>(knob(i),m,i));
        }
        addParam(createParamCentered<VCVButton>(upper(0),m,Orbitz::NEW));
        addInput(createInputCentered<EpInputJack>(upper(1),m,Orbitz::SEED_CV));
        addInput(createInputCentered<EpInputJack>(upper(2),m,Orbitz::SAMPLE_HOLD));
        for (int i=0;i<3;++i) addInput(createInputCentered<EpInputJack>(lower(i),m,i));
        addOutput(createOutputCentered<EpOutputJack>(lower(3),m,Orbitz::CV));
        epAddScrews(this);
    }
    void appendContextMenu(Menu* menu) override {
        auto* m = dynamic_cast<Orbitz*>(module);
        if (!m) return;
        menu->addChild(new MenuSeparator);
        menu->addChild(createIndexSubmenuItem("Output range",epCv::ranges(),
            [m](){return m->range.load();},[m](int value){m->range=value;}));
        std::vector<std::string> counts;
        for (int i=1; i<=16; ++i) counts.push_back(std::to_string(i));
        menu->addChild(createIndexSubmenuItem("Polyphony",counts,
            [m](){return m->polyphony.load()-1;},[m](int value){m->polyphony=value+1;}));
        menu->addChild(createIndexSubmenuItem("Display channels",{"First channel","All channels"},
            [m](){return int(m->showAll.load());},[m](int value){m->showAll=value!=0;}));
        m->addPanelThemeMenu(menu);
        m->addDisplayColorMenu(menu);
    }
};
}
Model* modelOrbitz = createModel<Orbitz,orbitz::Panel>("Orbitz");
