#include "../src/Bounce.cpp"
#include "../src/BounceView.cpp"
#include <cassert>
#include <iostream>
Plugin* pluginInstance=nullptr;
int main() {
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
    m.range=7; json_t* saved=m.dataToJson(); Bounce restored; restored.dataFromJson(saved); json_decref(saved);
    assert(restored.range==7 && restored.polyphony==16);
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
    {   // Bounce View expander: Y output, HIT triggers and trail.
        Bounce b; BounceView v;
        b.model=modelBounce; v.model=modelBounceView;
        b.rightExpander.module=&v; v.leftExpander.module=&b;
        Module::ProcessArgs ea{}; ea.sampleRate=48000; ea.sampleTime=1.f/48000;
        b.outputs[Bounce::X].channels=1;
        b.params[Bounce::SPEED].setValue(100);
        // Fixed starts (0.33 and 0.71) so the run is repeatable.
        b.inputs[Bounce::INITIAL].channels=2;
        b.inputs[Bounce::INITIAL].setVoltage(3.3f,0); b.inputs[Bounce::INITIAL].setVoltage(7.1f,1);
        v.outputs[BounceView::Y].channels=1; v.outputs[BounceView::HIT].channels=1; // As if cabled.
        auto step=[&](){
            b.process(ea);
            if(b.rightExpander.messageFlipRequested) { // The engine does this at the end of each sample.
                std::swap(b.rightExpander.producerMessage,b.rightExpander.consumerMessage);
                b.rightExpander.messageFlipRequested=false;
            }
            v.process(ea);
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
        v.params[BounceView::CHANNEL].setValue(2); step();
        assert(v.shownChannel.load()==2 && v.trailCount.load()==1);
        // Without Bounce on the left, outputs go quiet.
        v.leftExpander.module=nullptr; step();
        assert(v.outputs[BounceView::Y].getVoltage()==0.f && !v.hasBall.load());
    }
    {   // Bounce View color is saved and restored, and bad values are clamped.
        BounceView v; v.color=3;
        json_t* saved=v.dataToJson(); BounceView r; r.dataFromJson(saved);
        assert(r.color==3);
        json_object_set_new(saved,"color",json_integer(99)); r.dataFromJson(saved);
        assert(r.color==BounceView::COLOR_COUNT-1);
        json_object_set_new(saved,"color",json_integer(-5)); r.dataFromJson(saved);
        assert(r.color==0);
        json_decref(saved);
    }
    std::cout<<"Polyphony, initial changes, mono/poly S&H, pause, persistence, sample rates, reset loops and independent poly resets passed\n";
}
