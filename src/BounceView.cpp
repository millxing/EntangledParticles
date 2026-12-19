#include "plugin.hpp"
#include "BounceCore.hpp"
#include "BounceLink.hpp"
#include "BounceUi.hpp"
#include "EpUi.hpp"
#include <atomic>

// Expander for Bounce. Place it directly to the right of Bounce.
// Draws the ball in the bowl with a trail that fades over 4 bounces,
// gives Y (ball height) and HIT (trigger at each bounce) outputs,
// and provides a smoothing knob for both Bounce's X and View's Y outputs.
// The picture is turned 90 degrees to fit a narrow panel, so gravity points left.
struct BounceView : EpDisplayModule {
    enum { SMOOTH, PARAMS_LEN };
    enum { INPUTS_LEN };
    enum { Y, HIT, OUTPUTS_LEN };
    enum { TRAIL_SIZE=4096 };
    static constexpr int FADE_BOUNCES=4;

    // Written by the audio thread, read by the display. A torn read only
    // glitches one drawn point, so no lock is used.
    float trailX[TRAIL_SIZE], trailY[TRAIL_SIZE];
    uint32_t trailImpacts[TRAIL_SIZE];
    std::atomic<uint32_t> trailCount{0};
    std::atomic<float> ballX{0.f}, ballY{0.f};
    std::atomic<uint32_t> ballImpacts{0};
    std::atomic<int> channel{1}; // Selected channel (1-16); saved with the patch.
    std::atomic<int> shownChannel{1};
    std::atomic<bool> hasBall{false};

    dsp::PulseGenerator pulses[16];
    uint32_t lastImpacts[16]={};
    bounce::Smoother smootherY[16];
    bounce::SmoothingCoeffs smoothCoeffs;
    bool synced=false;
    int previousChannels=0;
    int lastSelected=-1;
    uint32_t lastDrops=0, lastPushedImpacts=0;
    float lastPushedX=0.f, lastPushedY=0.f;
    float lastSmooth=-1.f;
    double lastSampleTime=0.;

    BounceView() {
        menuNumber("Channel shown", channel, 1, 16);
        configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, 0);
        configParam(SMOOTH,0.f,1.f,0.f,"Smoothing","%",0.f,100.f);
        getParamQuantity(SMOOTH)->description="Smooths both X (on Bounce) and Y (on View) with automatic range compensation (0% = off, 100% = 2.5 s).";
        configOutput(Y,"Y position (height; same range as Bounce X)");
        configOutput(HIT,"Hit (trigger at each bounce)");
        // Reply buffers back to Bounce (carries the smoothing amount; see BounceLink.hpp).
        leftExpander.producerMessage=new BounceViewLink;
        leftExpander.consumerMessage=new BounceViewLink;
    }
    ~BounceView() override {
        delete static_cast<BounceViewLink*>(leftExpander.producerMessage);
        delete static_cast<BounceViewLink*>(leftExpander.consumerMessage);
    }
    void onReset() override {
        EpDisplayModule::onReset();
        channel=1; previousChannels=0;
        lastSmooth=-1.f; lastSampleTime=0.; smoothCoeffs.active=false;
        for(auto& s:smootherY) s.reset();
    }
    json_t* dataToJson() override {
        json_t* root = EpDisplayModule::dataToJson();
        json_object_set_new(root, "channel", json_integer(channel.load()));
        return root;
    }
    void dataFromJson(json_t* root) override {
        EpDisplayModule::dataFromJson(root);
        json_t* ch=json_object_get(root,"channel");
        if(json_is_integer(ch)) channel=int(std::max<json_int_t>(1,std::min<json_int_t>(16,json_integer_value(ch))));
    }
    void pushPoint(float x, float y, uint32_t impacts) {
        uint32_t count=trailCount.load(std::memory_order_relaxed);
        uint32_t slot=count%TRAIL_SIZE;
        trailX[slot]=x; trailY[slot]=y; trailImpacts[slot]=impacts;
        trailCount.store(count+1,std::memory_order_release);
        lastPushedX=x; lastPushedY=y; lastPushedImpacts=impacts;
    }
    void process(const ProcessArgs& args) override {
        float smooth=clamp(params[SMOOTH].getValue(),0.f,1.f);
        if(smooth!=lastSmooth || double(args.sampleTime)!=lastSampleTime) {
            lastSmooth=smooth; lastSampleTime=double(args.sampleTime);
            smoothCoeffs.update(smooth,lastSampleTime);
        }
        const BounceLink* link=nullptr;
        if(leftExpander.module && leftExpander.module->model && leftExpander.module->model->slug=="Bounce") {
            link=static_cast<const BounceLink*>(leftExpander.module->rightExpander.consumerMessage);
            BounceViewLink* reply=static_cast<BounceViewLink*>(leftExpander.producerMessage);
            reply->smooth=smooth;
            leftExpander.requestMessageFlip();
        }
        if(!link) {
            outputs[Y].setChannels(1); outputs[Y].setVoltage(0.f);
            outputs[HIT].setChannels(1); outputs[HIT].setVoltage(0.f);
            synced=false; hasBall=false; previousChannels=0;
            shownChannel=clamp(channel.load(),1,16);
            return;
        }
        int channels=clamp(link->channels,1,16);
        if(!synced) {
            for(int c=0;c<16;++c) lastImpacts[c]=link->impacts[c];
            previousChannels=0;
            synced=true;
        }
        outputs[Y].setChannels(channels);
        outputs[HIT].setChannels(channels);
        for(int c=0;c<channels;++c) {
            // Rim is the top of the range, bowl bottom is the bottom.
            double height=std::max(0.,std::min(1.,1.0+link->y[c]));
            if(c>=previousChannels) smootherY[c].reset();
            double outY=smootherY[c].process(height,smoothCoeffs);
            outputs[Y].setVoltage(bounce::voltage(outY,link->range),c);
            if(link->impacts[c]!=lastImpacts[c]) {
                pulses[c].trigger(1e-3f);
                lastImpacts[c]=link->impacts[c];
            }
            outputs[HIT].setVoltage(pulses[c].process(args.sampleTime) ? 10.f : 0.f,c);
        }
        previousChannels=channels;
        // Trail for the selected channel. Points are spaced by distance, so the
        // shape stays smooth at any Speed. A new point is also added at each bounce.
        int selected=clamp(channel.load()-1,0,channels-1);
        shownChannel=selected+1;
        float x=float(link->x[selected]), y=float(link->y[selected]);
        uint32_t impacts=link->impacts[selected];
        if(selected!=lastSelected || link->drops[selected]!=lastDrops || trailCount.load()==0) {
            trailCount.store(0,std::memory_order_release);
            lastSelected=selected; lastDrops=link->drops[selected];
            pushPoint(x,y,impacts);
        } else {
            float dx=x-lastPushedX, dy=y-lastPushedY;
            if(dx*dx+dy*dy>0.02f*0.02f || impacts!=lastPushedImpacts) pushPoint(x,y,impacts);
        }
        ballX=x; ballY=y; ballImpacts=impacts; hasBall=true;
    }
};

// Bowl and trail. The bowl is a half circle drawn with its bottom on the left.
struct BounceViewDisplay : TransparentWidget {
    BounceView* module=nullptr;
    static constexpr float CX=72.f, CY=65.f, R=59.f;

    static Vec toScreen(float x, float y) { return Vec(CX+y*R, CY+x*R); }
    void drawTrail(NVGcontext* vg) {
        const auto& ink = epDisplayInk(module);
        uint32_t count=module->trailCount.load(std::memory_order_acquire);
        uint32_t available=std::min<uint32_t>(count,BounceView::TRAIL_SIZE);
        uint32_t now=module->ballImpacts.load();
        // Find the oldest point that is still within the fade window.
        uint32_t first=count;
        for(uint32_t i=0;i<available;++i) {
            uint32_t idx=(count-1-i)%BounceView::TRAIL_SIZE;
            if(uint32_t(now-module->trailImpacts[idx])>=uint32_t(BounceView::FADE_BOUNCES)) break;
            first=count-1-i;
        }
        if(first>=count) return;
        // Position of each flight's first and last point, for a smooth fade within a flight.
        uint32_t flightFirst[BounceView::FADE_BOUNCES], flightLast[BounceView::FADE_BOUNCES];
        bool seen[BounceView::FADE_BOUNCES]={};
        for(uint32_t i=first;i<count;++i) {
            uint32_t age=now-module->trailImpacts[i%BounceView::TRAIL_SIZE];
            if(age>=uint32_t(BounceView::FADE_BOUNCES)) continue;
            if(!seen[age]) { seen[age]=true; flightFirst[age]=i; }
            flightLast[age]=i;
        }
        nvgLineCap(vg,NVG_ROUND);
        nvgStrokeWidth(vg,1.3f);
        for(uint32_t i=first+1;i<count;++i) {
            uint32_t a=(i-1)%BounceView::TRAIL_SIZE, b=i%BounceView::TRAIL_SIZE;
            uint32_t age=now-module->trailImpacts[b];
            if(age>=uint32_t(BounceView::FADE_BOUNCES)) continue;
            // Newest point of the current flight is fully bright; the oldest point of the
            // oldest flight has faded to nothing.
            float span=float(flightFirst[age]<flightLast[age] ? flightLast[age]-flightFirst[age] : 1);
            float u=float(i-flightFirst[age])/span;
            float alpha=1.f-(float(age)+1.f-u)/float(BounceView::FADE_BOUNCES);
            if(alpha<=0.f) continue;
            Vec p=toScreen(module->trailX[a],module->trailY[a]);
            Vec q=toScreen(module->trailX[b],module->trailY[b]);
            nvgBeginPath(vg);
            nvgMoveTo(vg,p.x,p.y); nvgLineTo(vg,q.x,q.y);
            nvgStrokeColor(vg,nvgTransRGBAf(ink.bright, alpha));
            nvgStroke(vg);
        }
    }
    void draw(const DrawArgs& args) override {
        NVGcontext* vg=args.vg;
        const auto& ink = epDisplayInk(module);
        epDrawLcdBody(vg, box.size, module, ink.shade(0.1f));
        // Bowl outline: arc from top, through the left side, to bottom, then the rim.
        nvgBeginPath(vg);
        nvgArc(vg,CX,CY,R,-M_PI/2,M_PI/2,NVG_CCW);
        nvgClosePath(vg);
        nvgStrokeColor(vg,ink.shade(0.55f));
        nvgStrokeWidth(vg,1.f);
        nvgStroke(vg);
        if(module) drawTrail(vg);
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(font) {
            nvgFontFaceId(vg,font->handle);
            nvgFontSize(vg,8);
            nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_TOP);
            nvgFillColor(vg,ink.shade(0.55f));
            std::string text="CH "+std::to_string(module ? module->shownChannel.load() : 1);
            nvgText(vg,4,3,text.c_str(),nullptr);
        }
    }
    void drawLayer(const DrawArgs& args, int layer) override {
        if(layer==1) {
            NVGcontext* vg=args.vg;
            const auto& ink = epDisplayInk(module);
            Vec p=module ? toScreen(module->ballX.load(),module->ballY.load()) : toScreen(0.3f,-0.6f);
            if(!module || module->hasBall.load()) {
                nvgBeginPath(vg);
                nvgCircle(vg,p.x,p.y,5.5f);
                nvgFillColor(vg,nvgTransRGBAf(ink.bright, 0.3f));
                nvgFill(vg);
                nvgBeginPath(vg);
                nvgCircle(vg,p.x,p.y,3.f);
                nvgFillColor(vg,nvgLerpRGBA(ink.bright, nvgRGB(255, 255, 255), 0.6f));
                nvgFill(vg);
            }
        }
        Widget::drawLayer(args,layer);
    }
};

struct BounceViewLabels : EpPanelArtwork {
    void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
        auto font=APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if(!font) return;
        // One plate behind the two outputs (the same as on the other modules of the plugin).
        epDrawOutputPlate(args.vg, colors.outputPlate, 45,45,258,313-258+EP_PLATE_HEIGHT);
        nvgFontFaceId(args.vg,font->handle);
        nvgTextAlign(args.vg,NVG_ALIGN_CENTER|NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg,colors.label);
        nvgFontSize(args.vg,13);
        nvgText(args.vg,45,29,"view",nullptr);  // low: space below the screws
        nvgFontSize(args.vg,10);
        nvgText(args.vg,45,190,"SMOOTH",nullptr);
        nvgText(args.vg,45,258,"Y",nullptr);
        nvgText(args.vg,45,313,"HIT",nullptr);
    }
};

struct BounceViewWidget : EpModuleWidget {
    BounceViewWidget(BounceView* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance,"res/BounceView.svg")));
        // The labels are first: they draw the plate of the outputs, and the jacks must be on top of it.
        auto labels=new BounceViewLabels; labels->box.size=box.size; addChild(labels);
        addParam(createParamCentered<RoundBlackKnob>(Vec(45,215),module,BounceView::SMOOTH));
        addOutput(createOutputCentered<BounceOutputJack>(Vec(45,280),module,BounceView::Y));
        addOutput(createOutputCentered<BounceOutputJack>(Vec(45,335),module,BounceView::HIT));
        auto display=new BounceViewDisplay; display->module=module;
        display->box.pos=Vec(8,40); display->box.size=Vec(76,130); addChild(display);
        epAddScrews(this);
    }
    void appendContextMenu(Menu* menu) override {
        auto* m=dynamic_cast<BounceView*>(module); if(!m) return;
        menu->addChild(new MenuSeparator);
        std::vector<std::string> channels;
        for(int i=1;i<=16;++i) channels.push_back(std::to_string(i));
        menu->addChild(createIndexSubmenuItem("Channel shown",channels,
            [m](){return m->channel.load()-1;},[m](int value){m->channel=value+1;}));
        m->addPanelThemeMenu(menu);
        m->addDisplayColorMenu(menu);
    }
};
Model* modelBounceView=createModel<BounceView,BounceViewWidget>("BounceView");
