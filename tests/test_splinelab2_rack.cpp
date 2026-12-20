// Exercise the real module processor without a Rack window or an audio device.
#include "../src/SplineLab2.cpp"
#include <cassert>
#include <cstdio>
#include <random>
Plugin* pluginInstance = nullptr;
using namespace spline2;

static void checkDrawing() {
	Drawing d;
	d.preset(0);
	Curve wave;
	float origin = d.morph(wave, {{1,0,0,0}});
	assert(origin == 0 && std::abs(wave.nodes[1].x - .475f) < 1e-6f);
	assert(std::abs(wave.nodes[3].x - .525f) < 1e-6f);
	d.inserted(d.base.add(.15f, 1, 0));
	assert(d.routes[1][0].x == 0 && d.routes[2][0].x == 1);
	d.remove(1);
	assert(d.routes[1][0].x == 1);
	std::mt19937 rng(31);
	std::uniform_real_distribution<float> random(-1,1);
	for (int iter = 0; iter < 10000; ++iter) {
		d.base.count = 2 + iter % 15;
		for (int i = 0; i < d.base.count; ++i) {
			d.base.set(i, std::abs(random(rng)), 5*random(rng), 0);
			for (auto& r : d.routes[i]) {
				r.x = random(rng);
				r.y = 10*random(rng);
			}
		}
		d.base.sanitize();
		d.morph(wave, {{random(rng),random(rng),random(rng),random(rng)}});
		assert(wave.nodes[0].x == 0);
		for (int i = 0; i < wave.count; ++i) {
			float next = i+1 == wave.count ? 1 : wave.nodes[i+1].x;
			assert(next - wave.nodes[i].x >= MIN_GAP - 1e-6f);
			float value = sample(wave, .5f*(next + wave.nodes[i].x), 0, 0);
			assert(std::abs(value) <= 5.00001f);
		}
	}
}

static void checkEditor() {
	Osc m;
	Display display;
	display.osc = &m;
	Widget::ButtonEvent click{};
	click.button = GLFW_MOUSE_BUTTON_LEFT;
	click.action = GLFW_PRESS;
	click.pos = Vec(67,146);
	display.onButton(click);
	assert(display.lane == 0);
	click.pos = Vec(60,10);
	display.onButton(click);
	Widget::DragMoveEvent move{};
	move.button = GLFW_MOUSE_BUTTON_LEFT;
	move.mouseDelta = Vec(22.5f,30);
	display.onDragMove(move);
	auto d = m.get();
	assert(std::abs(d.routes[1][0].x - .5f) < 1e-5f);
	assert(d.routes[1][0].y == -3);
	assert(d.base.nodes[1].y == 5);
	click.pos = Vec(82.5f,40);
	display.onButton(click);
	display.onDoubleClick(Widget::DoubleClickEvent{});
	assert(m.get().routes[1][0].x == 0 && m.get().routes[1][0].y == 0);
	click.pos = Vec(20,146);
	display.onButton(click);
	click.pos = Vec(33,54);
	display.onButton(click);
	display.onDoubleClick(Widget::DoubleClickEvent{});
	assert(m.get().base.count == 5);
	display.onDoubleClick(Widget::DoubleClickEvent{});
	assert(m.get().base.count == 4);
}

// At 48 kHz a 240 Hz oscillator runs for 200 samples per cycle.
// Compare to a free-running voice with exactly the same starting phase.
static void checkSync(FILE* preview) {
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (int period : {400,300,200,150}) {
		Osc m;
		m.params[Osc::FREQ].setValue(std::log2(240.f / 261.6256f));
		m.outputs[0].channels = 2;
		m.inputs[Osc::SYNC].channels = 2;
		double error = 0;
		for (int i = 0; i < 48000; ++i) {
			m.inputs[Osc::SYNC].setVoltage(i % period == 0 ? 5.f : 0.f, 1);
			m.process(args);
			float v = m.outputs[0].getVoltage(1);
			float delta = v - m.outputs[0].getVoltage(0);
			error += delta * delta;
			if (preview) std::fwrite(&v,sizeof(v),1,preview);
		}
		double rms = std::sqrt(error / 48000);
		std::printf("Sync %d Hz, RMS difference %.6f V\n", 48000 / period, rms);
		assert(period % 200 == 0 ? rms < .001 : rms > 1);
	}
}

int main(int argc, char** argv) {
	Context context;
	context.engine = new engine::Engine;
	contextSet(&context);
	FILE* sync = argc > 2 ? std::fopen(argv[2], "wb") : nullptr;
	checkSync(sync);
	if (sync) std::fclose(sync);
	checkEditor();
	checkDrawing();
	Osc m;
	assert(m.compensate);
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	m.outputs[0].channels = 1;
	auto step = [&]() {
		m.process(args);
		float v = m.outputs[0].getVoltage();
		assert(std::isfinite(v) && std::abs(v) <= 10);
		return v;
	};
	int crossings = 0;
	float last = 0;
	for (int i = 0; i < 48000; ++i) {
		float v = step();
		if (last <= 0 && v > 0 && i >= 4800) ++crossings;
		last = v;
	}
	assert(std::abs(crossings - .9 * 261.6256) <= 1);
	auto octave = m.paramQuantities[Osc::OCT];
	assert(octave->minValue == 2 && octave->defaultValue == 4 && octave->maxValue == 6);
	Octave selector;
	selector.module = &m;
	selector.paramId = Osc::OCT;
	for (int shift = -2; shift <= 2; ++shift) {
		m.params[Osc::OCT].setValue(4 + shift);
		step();
		assert(selector.index() == shift + 2);
		assert(octave->getDisplayValueString() == selector.labels[selector.index()]);
		assert(std::abs(m.hz - std::ldexp(261.6256f, shift)) < .001f);
	}
	m.params[Osc::OCT].setValue(4);
	m.inputs[Osc::PITCH].channels = 16;
	m.inputs[Osc::PITCH].setVoltage(1);
	for (int k = 0; k < 4; ++k) {
		auto& port = m.inputs[Osc::CV+k];
		auto& knob = m.params[Osc::MOD+k];
		for (float depth : {0.f,.5f,1.f}) {
			knob.setValue(depth);
			port.channels = 0;
			step();
			assert(m.shown[k] == depth);
			port.channels = 1;
			for (float volts : {-2.f,0.f,5.f,10.f,12.f}) {
				port.setVoltage(volts);
				step();
				assert(m.shown[k] == depth * math::clamp(volts / 10.f,0.f,1.f));
			}
		}
		port.channels = 0;
		knob.setValue(0);
	}
	m.params[Osc::MOD].setValue(.5f);
	step();
	assert(m.outputs[0].channels == 16 && m.shown[0] == .5f);
	assert(std::abs(m.hz - 523.2512f) < .01f);
	m.inputs[Osc::CV].channels = 1;
	m.inputs[Osc::CV].setVoltage(5.f);
	m.inputs[Osc::VCA].channels = 1;
	assert(step() == 0 && m.shown[0] == .25f);
	m.inputs[Osc::SYNC].channels = 1;
	m.inputs[Osc::SYNC].setVoltage(5);
	step();
	assert(std::abs(m.voices[0].phase - 523.2512/48000) < 1e-6);
	auto fm = m.paramQuantities[Osc::FM_DEPTH];
	assert(fm->minValue == 0 && fm->maxValue == 1 && fm->defaultValue == 0);
	m.inputs[Osc::FM].channels = 1;
	m.inputs[Osc::FM].setVoltage(-5);
	m.params[Osc::FM_DEPTH].setValue(1);
	step();
	assert(std::abs(m.hz) < .0001f);
	for (auto& port : m.inputs) { port.channels = 0; port.setVoltage(0); }
	m.compensate = false;
	m.onReset();
	assert(m.compensate);
	m.params[Osc::OCT].setValue(3);
	FILE* file = argc > 1 ? std::fopen(argv[1], "wb") : nullptr;
	for (int p = 0; p < PRESETS; ++p) {
		m.load(p);
		m.compensate = true;
		json_t* state = m.dataToJson();
		m.clear(4);
		m.compensate = false;
		// Older patches may request 16x. Ignore the retired option.
		json_object_set_new(state, "high", json_true());
		m.dataFromJson(state);
		json_object_del(state, "high");
		json_t* saved = m.dataToJson();
		assert(json_equal(state,saved));
		json_decref(saved);
		json_decref(state);
		for (int i = 0; i < 96000; ++i) {
			m.params[Osc::MOD].setValue(.5f - .5f*std::cos(2*M_PI*i/96000));
			float v = step();
			if (file) std::fwrite(&v,sizeof(v),1,file);
		}
	}
	if (file) std::fclose(file);
	m.slow = true;
	m.params[Osc::OCT].setValue(4);
	step();
	assert(m.hz == 1);
	std::puts("SplineLab 2 tests passed");
}
