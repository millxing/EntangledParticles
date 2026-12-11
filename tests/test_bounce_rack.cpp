#include "../src/Bounce.cpp"
#include "../src/BounceView.cpp"
#include <cassert>
#include <iostream>
Plugin* pluginInstance=nullptr;
int main() {
    random::local().seed(12345, 67890);
    Bounce m;
    Module::ProcessArgs args{}; args.sampleRate=48000; args.sampleTime=1.f/48000;
    m.outputs[Bounce::X].channels=1;
    auto tick=[&](){m.process(args); ++args.frame;};
    m.polyphony=16; tick(); assert(m.outputs[Bounce::X].getChannels()==16);
    m.inputs[Bounce::INITIAL].channels=2;
    m.inputs[Bounce::INITIAL].setVoltage(2,0); m.inputs[Bounce::INITIAL].setVoltage(8,1);
    tick(); assert(m.outputs[Bounce::X].getChannels()==2);
    assert(m.initial[0]==2000 && m.initial[1]==8000);
    m.inputs[Bounce::SAMPLE_HOLD].channels=1;
    tick(); float held=m.outputs[Bounce::X].getVoltage();
    for(int i=0;i<96000;++i) tick();
    assert(m.outputs[Bounce::X].getVoltage()==held);
    m.inputs[Bounce::SAMPLE_HOLD].setVoltage(10); tick();
    for(int c=0;c<2;++c) assert(std::abs(m.held[c]-m.balls[c].position())<1e-10);
    held=m.outputs[Bounce::X].getVoltage();
    for(int i=0;i<1000;++i) tick();
    assert(m.outputs[Bounce::X].getVoltage()==held);
    m.inputs[Bounce::SAMPLE_HOLD].channels=2;
    m.inputs[Bounce::SAMPLE_HOLD].setVoltage(0,0); tick();
    double first=m.held[0];
    m.inputs[Bounce::SAMPLE_HOLD].setVoltage(10,1); tick();
    assert(m.held[0]==first && m.held[1]==m.balls[1].position());
    m.inputs[Bounce::SAMPLE_HOLD].channels=0; tick();
    m.params[Bounce::SPEED].setValue(0); auto before=m.balls[0];
    for(int i=0;i<1000;++i) tick(); assert(m.balls[0].x==before.x && m.balls[0].y==before.y);
    m.inputs[Bounce::INITIAL].setVoltage(3.456,0); tick(); assert(m.initial[0]==3456);
    assert(std::abs(m.balls[0].position()-0.3456)<1e-12);
    m.inputs[Bounce::INITIAL].channels=0; tick(); assert(m.outputs[Bounce::X].getChannels()==16);
    // Save while the balls are moving, then open the patch in a fresh module.
    m.params[Bounce::SPEED].setValue(10);
    for (int i = 0; i < 4000; ++i) tick();
    m.range=7; json_t* saved=m.dataToJson(); Bounce restored; restored.dataFromJson(saved);
    assert(restored.range==7 && restored.polyphony==16);
    restored.process(args);
    assert(restored.startX == m.startX);
    for (int c = 0; c < 16; ++c)
        assert(restored.dropPosition[c] == m.dropPosition[c]);
    // A connected INITIAL has priority over the saved random starts, including at 0 V.
    Bounce patched;
    patched.dataFromJson(saved);
    patched.inputs[Bounce::INITIAL].channels = 2;
    patched.inputs[Bounce::INITIAL].setVoltage(10.f, 1);
    patched.process(args);
    assert(patched.startX == 0 && patched.dropPosition[1] == 1.);
    // A legacy patch gets random starts once. Its next save retains them.
    json_object_del(saved, "randomStarts");
    Bounce legacy;
    legacy.dataFromJson(saved);
    legacy.process(args);
    assert(legacy.startX != m.startX);  // The test RNG has a fixed seed.
    json_t* upgraded = legacy.dataToJson();
    restored.dataFromJson(upgraded);
    restored.process(args);
    for (int c = 0; c < 16; ++c)
        assert(restored.dropPosition[c] == legacy.dropPosition[c]);
    json_decref(upgraded);
    json_decref(saved);
    for(float rate:{44100.f,48000.f,96000.f}) {
        Bounce n; n.outputs[Bounce::X].channels=1; n.inputs[Bounce::INITIAL].channels=1;
        n.inputs[Bounce::INITIAL].setVoltage(2); n.params[Bounce::SPEED].setValue(100);
        args.sampleRate=rate; args.sampleTime=1/rate;
        for(int i=0;i<int(rate);++i) n.process(args);
        assert(std::isfinite(n.outputs[Bounce::X].getVoltage()));
    }
    // Reset loops repeat exactly even when the loop length is not a physics-step multiple.
    for(float rate:{44100.f,48000.f,96000.f}) {
        Bounce n; n.outputs[Bounce::X].channels=1;
        n.inputs[Bounce::INITIAL].channels=2;
        n.inputs[Bounce::INITIAL].setVoltage(2,0); n.inputs[Bounce::INITIAL].setVoltage(8,1);
        n.inputs[Bounce::RESET].channels=1; n.inputs[Bounce::SAMPLE_HOLD].channels=1;
        n.params[Bounce::SPEED].setValue(73);
        args.sampleRate=rate; args.sampleTime=1/rate;
        std::vector<float> reference;
        for(int loop=0;loop<3;++loop) for(int frame=0;frame<24007;++frame) {
            n.inputs[Bounce::RESET].setVoltage(frame==0 ? 10 : 0);
            n.inputs[Bounce::SAMPLE_HOLD].setVoltage(frame%1000==0 ? 10 : 0);
            n.process(args);
            for(int c=0;c<2;++c) {
                float v=n.outputs[Bounce::X].getVoltage(c);
                if(loop==0) reference.push_back(v);
                else assert(v==reference[frame*2+c]);
                if(frame==0) assert(std::abs(v-(c==0 ? 2.f : 8.f))<1e-6);
            }
        }
        // Reset one voice without changing the other voice's timing or held voltage.
        n.inputs[Bounce::RESET].channels=2;
        n.inputs[Bounce::RESET].setVoltage(0,0); n.inputs[Bounce::RESET].setVoltage(0,1);
        n.inputs[Bounce::SAMPLE_HOLD].setVoltage(0); n.process(args);
        n.params[Bounce::SPEED].setValue(0);
        auto other=n.balls[1]; double phase=n.accumulator[1], held=n.held[0];
        n.inputs[Bounce::RESET].setVoltage(10,0); n.process(args);
        assert(n.balls[0].y==0 && n.balls[0].vx==0 && n.balls[0].vy==0);
        assert(n.balls[1].x==other.x && n.balls[1].y==other.y && n.accumulator[1]==phase);
        assert(n.held[0]==held);
        n.params[Bounce::SPEED].setValue(100);
        for(int i=0;i<100;++i) n.process(args);
        assert(n.balls[0].y<0); // A sustained gate must not repeatedly reset.
        n.inputs[Bounce::INITIAL].channels=0; n.process(args);
        double randomStart=n.dropPosition[0];
        assert(std::abs(randomStart*10000-std::round(randomStart*10000))<1e-9);
        n.inputs[Bounce::RESET].setVoltage(0); n.process(args);
        n.inputs[Bounce::RESET].setVoltage(10); n.process(args);
        assert(n.dropPosition[0]==randomStart && n.balls[0].y==0);
        assert(std::abs(n.balls[0].position()-randomStart)<1e-6);
    }
    {   // A random start, patched back into Initial as an integer, reproduces the run exactly.
        Bounce a, b;
        Module::ProcessArgs pa{}; pa.sampleRate=48000; pa.sampleTime=1.f/48000;
        a.outputs[Bounce::X].channels=1; b.outputs[Bounce::X].channels=1;
        a.process(pa);
        int start=int(std::round(a.dropPosition[0]*10000));
        b.inputs[Bounce::INITIAL].channels=1; b.inputs[Bounce::INITIAL].setVoltage(start/1000.f);
        b.process(pa);
        assert(b.dropPosition[0]==a.dropPosition[0]);
        for(int i=0;i<200000;++i) { a.process(pa); b.process(pa); }
        assert(a.balls[0].x==b.balls[0].x && a.balls[0].y==b.balls[0].y);
    }
    {   // Bounce View expander: Y output, HIT triggers, trail, channel menu and X/Y smoothing.
        Bounce b; BounceView v;
        b.model=modelBounce; v.model=modelBounceView;
        b.rightExpander.module=&v; v.leftExpander.module=&b;
        Module::ProcessArgs ea{}; ea.sampleRate=48000; ea.sampleTime=1.f/48000;
        b.outputs[Bounce::X].channels=1;
        b.params[Bounce::SPEED].setValue(100);
        assert(v.params[BounceView::SMOOTH].getValue()==0.f);
        // Fixed starts (0.33 and 0.71) so the run is repeatable.
        b.inputs[Bounce::INITIAL].channels=2;
        b.inputs[Bounce::INITIAL].setVoltage(3.3f,0); b.inputs[Bounce::INITIAL].setVoltage(7.1f,1);
        v.outputs[BounceView::Y].channels=1; v.outputs[BounceView::HIT].channels=1; // As if cabled.
        auto step=[&](){
            b.process(ea);
            v.process(ea);
            if(b.rightExpander.messageFlipRequested) { // The engine does this at the end of each sample.
                std::swap(b.rightExpander.producerMessage,b.rightExpander.consumerMessage);
                b.rightExpander.messageFlipRequested=false;
            }
            if(v.leftExpander.messageFlipRequested) {
                std::swap(v.leftExpander.producerMessage,v.leftExpander.consumerMessage);
                v.leftExpander.messageFlipRequested=false;
            }
        };
        int edges=0; bool wasHigh=false; float minY=100, maxY=-100;
        for(int i=0;i<96000;++i) {
            step();
            bool high=v.outputs[BounceView::HIT].getVoltage(0)>5.f;
            if(high && !wasHigh) ++edges;
            wasHigh=high;
            float y=v.outputs[BounceView::Y].getVoltage(0);
            minY=std::min(minY,y); maxY=std::max(maxY,y);
        }
        assert(v.outputs[BounceView::Y].getChannels()==2 && v.outputs[BounceView::HIT].getChannels()==2);
        assert(b.balls[0].impacts>=2);
        // One HIT trigger per bounce; only bounces closer than 1 ms could merge.
        assert(edges<=int(b.balls[0].impacts)+1 && edges+2>=int(b.balls[0].impacts));
        assert(minY>=0.f && maxY<=10.f && maxY>minY);
        assert(v.trailCount.load()>10 && v.hasBall.load());
        // Choosing channel 2 restarts the trail on that channel.
        v.channel=2; step();
        assert(v.shownChannel.load()==2 && v.trailCount.load()==1);

        // Smoothing knob smooths both Bounce X and Bounce View Y (2-pole Butterworth + makeup gain).
        const float testSmooth=0.2f;
        const int oneTau=int(std::round(bounce::smoothingTime(testSmooth)*ea.sampleRate));
        v.params[BounceView::SMOOTH].setValue(testSmooth);
        b.params[Bounce::SPEED].setValue(100);
        b.inputs[Bounce::INITIAL].channels=1;
        b.inputs[Bounce::INITIAL].setVoltage(2.f,0);
        step(); // Drop the ball at x=2V (y=0) and deliver smooth over the expander link.
        // Advance until ball is well below the rim (y < -0.5).
        for(int i=0;i<48000 && b.balls[0].y>-0.5;++i) step();
        assert(b.balls[0].y<=-0.5);
        b.params[Bounce::SPEED].setValue(0);
        // Let smoothed outputs and statistics settle to the frozen ball position.
        for(int i=0;i<48000*6;++i) step();
        float xBefore=b.outputs[Bounce::X].getVoltage(0);
        float yBefore=v.outputs[BounceView::Y].getVoltage(0);
        assert(yBefore<6.f);
        // Sudden drop to x=8V, y=rim (10V).
        b.inputs[Bounce::INITIAL].setVoltage(8.f,0);
        step(); // sample 0 of step: smoothed outputs must lag behind the target.
        step();
        float xEarly=b.outputs[Bounce::X].getVoltage(0);
        float yEarly=v.outputs[BounceView::Y].getVoltage(0);
        assert(xEarly>=xBefore && xEarly<7.5f);
        assert(yEarly>=yBefore && yEarly<9.5f);
        // After ~1 time constant, both move substantially toward target.
        for(int i=0;i<oneTau;++i) step();
        float xMid=b.outputs[Bounce::X].getVoltage(0);
        float yMid=v.outputs[BounceView::Y].getVoltage(0);
        assert(xMid>xEarly+0.5f && xMid<=10.f);
        assert(yMid>yEarly+0.5f && yMid<=10.f);
        // After settling, both converge cleanly to target (8V and 10V).
        for(int i=0;i<48000*8;++i) step();
        assert(std::abs(b.outputs[Bounce::X].getVoltage(0)-8.f)<0.02f);
        assert(std::abs(v.outputs[BounceView::Y].getVoltage(0)-10.f)<0.02f);

        // Removing Bounce View stops smoothing on Bounce X immediately and quiets View.
        b.rightExpander.module=nullptr; v.leftExpander.module=nullptr;
        b.inputs[Bounce::INITIAL].setVoltage(1.f,0);
        step();
        assert(std::abs(b.outputs[Bounce::X].getVoltage(0)-1.f)<1e-6f);
        assert(v.outputs[BounceView::Y].getVoltage()==0.f && !v.hasBall.load());
    }
    {   // Bounce View color and channel are saved and restored, and bad values are clamped.
        BounceView v; v.color=3; v.channel=7;
        json_t* saved=v.dataToJson(); BounceView r; r.dataFromJson(saved);
        assert(r.color==3 && r.channel==7);
        json_object_set_new(saved,"color",json_integer(99));
        json_object_set_new(saved,"channel",json_integer(99));
        r.dataFromJson(saved);
        assert(r.color==BounceView::COLOR_COUNT-1 && r.channel==16);
        json_object_set_new(saved,"color",json_integer(-5));
        json_object_set_new(saved,"channel",json_integer(0));
        r.dataFromJson(saved);
        assert(r.color==0 && r.channel==1);
        json_decref(saved);
        // Legacy JSON without channel keeps default channel 1.
        json_t* legacy=json_pack("{s:i}","color",2);
        BounceView l; l.dataFromJson(legacy); json_decref(legacy);
        assert(l.color==2 && l.channel==1);
    }
    std::cout<<"Polyphony, initial changes, mono/poly S&H, pause, persistence, sample rates, reset loops and independent poly resets passed\n";
}
