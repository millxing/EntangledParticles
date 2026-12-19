#include "../src/Orbitz.cpp"
#include <cassert>
#include <iostream>
Plugin* pluginInstance = nullptr;

int main() {
    // Rack reads the manual tooltip value through the engine.
    Context context;
    context.engine = new engine::Engine;
    contextSet(&context);
    random::local().seed(123,456);
    using O = Orbitz;
    O m;
    Module::ProcessArgs args{};
    args.sampleRate = 48000;
    args.sampleTime = 1.f/48000;
    auto tick = [&]() {
        m.process(args);
        ++args.frame;
        return m.outputs[O::CV].getVoltage();
    };
    auto& out = m.outputs[O::CV];
    out.channels = 1;
    auto c = m.curve();
    for (int seed=0;seed<100;++seed) {
        c.seed = seed;
        c.detail = 1;
        c.smooth = 0;
        c.density = 48;
        assert(c.sample(0,0) == c.sample(1,0));
        double h = 1e-8;
        double left = (c.sample(1,0)-c.sample(1-h,0))/h;
        double right = (c.sample(h,0)-c.sample(0,0))/h;
        assert(std::abs(left-right)<.005);
    }
    // Two complete four-bar loops at 120 BPM after learning the interval.
    const int loop = 8*48000;
    std::vector<float> take(loop);
    auto& reset = m.inputs[O::RESET];
    auto& clock = m.inputs[O::CLOCK];
    reset.channels = 1;
    for (int mode=0;mode<2;++mode) {
        clock.channels = mode;
        reset.channels = 1-mode;
        for (int i=0;i<3*loop;++i) {
            reset.setVoltage(!mode && i%loop == 0 ? 10 : 0);
            clock.setVoltage(mode && i%24000 == 0 ? 10 : 0);
            float v = tick();
            assert(v>=-5 && v<=5);
            if (i>=2*loop) assert(v == take[i%loop]);
            take[i%loop] = v;
        }
        assert(*std::max_element(take.begin(),take.end()) -
               *std::min_element(take.begin(),take.end()) > 1);
        assert(std::abs(take.front()-take.back()) < .001);
        std::cout << (mode ? "Clock" : "Reset") << " seam in volts: "
                  << take.front()-take.back() << "\n";
    }
    auto& phase = m.inputs[O::PHASE];
    phase.channels = 1;
    float start = tick();
    phase.setVoltage(10);
    assert(tick()==start);
    phase.setVoltage(4);
    float held = tick();
    assert(tick()==held && held!=start);
    phase.setVoltage(3);
    assert(std::abs(tick()-5*m.curve().sample(.3,0)) < 1e-5);
    // Scan a full ramp twice. All channels must loop independently.
    assert(out.getChannels()==1);
    float mono = tick();
    m.polyphony = 16;
    assert(tick()==mono);
    assert(out.getChannels()==16);
    std::vector<float> patterns[16];
    for (int pass=0;pass<2;++pass) {
        for (int i=0;i<=1024;++i) {
            phase.setVoltage(10.f*i/1024);
            tick();
            for (int ch=0;ch<16;++ch) {
                float v = out.getVoltage(ch);
                assert(v>=-5 && v<=5);
                if (!pass) patterns[ch].push_back(v);
                else assert(v==patterns[ch][i]);
            }
        }
    }
    for (int ch=0;ch<16;++ch) {
        assert(patterns[ch].front()==patterns[ch].back());
        for (int other=0;other<ch;++other) assert(patterns[ch]!=patterns[other]);
    }
    for (int count=1;count<=16;++count) {
        m.polyphony = count;
        tick();
        assert(out.getChannels()==count);
        for (int ch=0;ch<count;++ch) assert(out.getVoltage(ch)==patterns[ch].front());
    }
    m.params[O::NEW].setValue(1);
    tick();
    for (int ch=0;ch<16;++ch) assert(out.getVoltage(ch)!=patterns[ch].front());
    int seed = m.curve().seed;
    tick();
    assert(seed!=42 && seed==m.curve().seed);
    assert(m.range==6);
    O restored;
    const double limits[] = {10,5,3,2,1};
    for (int r=0;r<10;++r) {
        m.range = r;
        tick();
        for (int ch=0;ch<16;++ch) {
            double x = m.curve().sample(0,0,ch);
            double expected = limits[r%5]*(r<5 ? (x+1)*.5 : x);
            assert(std::abs(out.getVoltage(ch)-expected)<2e-6);
        }
        json_t* saved = m.dataToJson();
        restored.dataFromJson(saved);
        assert(restored.range==r);
        json_decref(saved);
    }
    for (int old=0;old<3;++old) {
        json_t* saved = json_pack("{s:i}","range",old);
        restored.dataFromJson(saved);
        assert(restored.range==(old==0 ? 6 : old-1));
        json_decref(saved);
    }
    m.range = 1;
    json_t* data = m.dataToJson();
    O copy;
    copy.dataFromJson(data);
    assert(copy.polyphony==16);
    json_object_del(data,"polyphony");
    copy.dataFromJson(data);
    assert(copy.polyphony==1);
    json_decref(data);
    assert(copy.range==1);
    phase.channels = reset.channels = clock.channels = 0;
    m.params[O::LENGTH].setValue(1);
    start = tick();
    for (int i=0;i<48000;++i) held = tick();
    assert(std::abs(held-start)<1e-6 && held>=0 && held<=5);
    m.params[O::EVOLVE].setValue(.5);
    for (int i=0;i<48000;++i) tick();
    assert(std::abs(m.drift-.5)<1e-6);

    // The original timing ports keep their IDs for saved patches.
    static_assert(O::CLOCK==0 && O::RESET==1 && O::PHASE==2,"timing ports");
    m.onReset();
    m.params[O::EVOLVE].setValue(0);
    m.params[O::SEED].setValue(42);
    m.params[O::NEW].setValue(0);
    phase.channels = 1;
    phase.setVoltage(2);
    float original = tick();
    auto& seeds = m.inputs[O::SEED_CV];
    auto& gates = m.inputs[O::SAMPLE_HOLD];
    seeds.channels = 1;
    seeds.setVoltage(.042f);
    assert(tick()==original);
    assert(m.traceCount(16)==16);
    seeds.channels = 16;
    for (int ch=0;ch<16;++ch) seeds.setVoltage(.1f*(ch+1),ch);
    tick();
    assert(m.seedOverride==100);
    assert(m.getParamQuantity(O::SEED)->getDisplayValueString()=="0100 (CV, channel 1)");
    float before[16];
    for (int ch=0;ch<16;++ch) {
        assert(m.displaySeed[ch]==100*(ch+1));
        before[ch] = out.getVoltage(ch);
    }
    m.showAll = false;
    tick();
    assert(m.traceCount(16)==1 && out.getChannels()==16);
    for (int ch=0;ch<16;++ch) assert(before[ch]==out.getVoltage(ch));
    json_t* view = m.dataToJson();
    copy.dataFromJson(view);
    assert(copy.traceCount(16)==1);
    json_object_del(view,"showAllChannels");
    copy.dataFromJson(view);
    assert(copy.traceCount(16)==16);
    json_decref(view);
    m.showAll = true;
    seeds.channels = 1;
    seeds.setVoltage(-1); tick(); assert(m.displaySeed[0]==0);
    seeds.setVoltage(10); tick(); assert(m.displaySeed[0]==9999);
    seeds.setVoltage(5.285f);
    m.polyphony = 16;
    m.params[O::NEW].setValue(1);
    tick();
    assert(m.displaySeed[0]==5285 && m.curve().seed==42 && out.getChannels()==16);
    assert(m.seedOverride==5285 && m.params[O::SEED].getValue()==42);
    seeds.channels = 2;
    seeds.setVoltage(1.234f,1);
    tick();
    assert(out.getChannels()==2 && m.displayChannels==2);
    auto expected = [&](int ch,int seedValue) {
        auto c = m.curve();
        c.seed = seedValue;
        return epCv::voltage((c.sample(m.phase,m.drift,ch)+1)*.5,m.range.load());
    };
    assert(out.getVoltage(1)==expected(1,1234));
    gates.channels = 2;
    float first = tick(), second = out.getVoltage(1);
    phase.setVoltage(6);
    seeds.setVoltage(3);
    assert(tick()==first && out.getVoltage(1)==second);
    gates.setVoltage(10,1);
    assert(tick()==first && out.getVoltage(1)==expected(1,1234));
    assert(out.getVoltage(1)!=second);
    second = out.getVoltage(1);
    phase.setVoltage(7);
    assert(tick()==first && out.getVoltage(1)==second);
    gates.channels = 1;
    gates.setVoltage(0); tick();
    gates.setVoltage(10);
    assert(tick()==expected(0,3000) && out.getVoltage(1)==expected(1,1234));
    gates.setVoltage(0); tick();
    phase.channels = 0;
    reset.channels = 1;
    reset.setVoltage(10);
    gates.setVoltage(10);
    assert(tick()==expected(0,3000) && m.phase==0);
    gates.channels = seeds.channels = reset.channels = 0;
    phase.channels = 1;
    phase.setVoltage(2);
    assert(tick()==original && out.getChannels()==16);
    assert(m.seedOverride==-1 && m.params[O::SEED].getValue()==42);
    assert(m.getParamQuantity(O::SEED)->getDisplayValueString().find("CV")==std::string::npos);
    std::cout << "Seed CV and sample and hold passed\n";
}
