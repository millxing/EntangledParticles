// Run with make test-rack. Exercise the actual Rack signal paths at audio rate.
#include "../src/Fourier2.cpp"
#include "../src/Ripple2.cpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>

Plugin* pluginInstance = nullptr;
using R = Ripple2;

static Module::ProcessArgs clockAt(float rate) {
	Module::ProcessArgs args{};
	args.sampleRate = rate;
	args.sampleTime = 1.f / rate;
	return args;
}
static void patchInput(Module& m, int input, float v, int channel = 0) {
	m.inputs[input].channels = std::max(channel+1, m.inputs[input].getChannels());
	m.inputs[input].setVoltage(v, channel);
}
static void connect(Module& m) {
	for (auto& out : m.outputs) out.channels = 1;
	for (auto* q : m.paramQuantities) assert(q);
	for (auto* in : m.inputInfos) assert(in);
	for (auto* out : m.outputInfos) assert(out);
}
static float peak(Module& m, Module::ProcessArgs args, int n, int id, int ch = 0) {
	float result = 0;
	for (int i = 0; i < n; ++i) {
		m.process(args);
		result = std::max(result, std::fabs(m.outputs[id].getVoltage(ch)));
	}
	return result;
}
static void strikes(float rate) {
	auto args = clockAt(rate);
	F m;
	connect(m);
	m.params[F::DECAY].setValue(0.f);
	m.params[F::TILT_PARAM].setValue(1.f);
	patchInput(m, F::TRIG, 0);
	patchInput(m, F::TRIG, 0, 1);
	patchInput(m, F::PITCH_INPUT, 0);
	patchInput(m, F::PITCH_INPUT, 1, 1);
	assert(peak(m, args, 500, F::A_OUTPUT) == 0);
	patchInput(m, F::TRIG, 10);
	assert(peak(m, args, 100, F::A_OUTPUT) > 1);
	assert(m.outputs[F::FUND_OUTPUT].getChannels() == 2);
	assert(peak(m, args, 100, F::FUND_OUTPUT, 1) == 0);
	assert(m.energy[0] > m.energy[3] * 1.5f);
	peak(m, args, int(rate*0.06), F::A_OUTPUT);
	assert(peak(m, args, 500, F::A_OUTPUT) < 0.001f);
	assert(peak(m, args, 500, F::FUND_OUTPUT) < 0.001f);
	patchInput(m, F::TRIG, 10, 1);
	assert(peak(m, args, 150, F::FUND_OUTPUT, 1) > 1);
	assert(peak(m, args, 150, F::A_OUTPUT) < 0.001f);
	patchInput(m, F::TRIG, 0);
	m.process(args);
	patchInput(m, F::TRIG, 10);
	assert(peak(m, args, 150, F::FUND_OUTPUT) > 1);
	m.inputs[F::TRIG].channels = 0;
	assert(peak(m, args, 1000, F::A_OUTPUT) > 1);
}

static void bandsAndModels() {
	F m;
	connect(m);
	auto args = clockAt(48000);
	for (int b = 0; b < 16; ++b) patchInput(m, F::BANDS, 0, b);
	assert(peak(m, args, 512, F::A_OUTPUT) == 0);
	assert(m.outputs[F::A_OUTPUT].getChannels() == 1);
	patchInput(m, F::BANDS, 10, 2);
	float full = peak(m, args, 512, F::A_OUTPUT);
	assert(full > 0.5f);
	assert(m.energy[2] > 0 && m.energy[0] == 0 && m.energy[3] == 0);
	m.params[F::LEVEL+2].setValue(0.5f);
	peak(m, args, 64, F::A_OUTPUT);
	assert(std::fabs(peak(m, args, 512, F::A_OUTPUT) / full - 0.5f) < 0.001f);
	m.params[F::MODEL].setValue(fourier2::BAR);
	peak(m, args, 64, 0);
	assert(m.lanes[0].bank.ratio[1] > 2.7f);
	m.params[F::MODEL].setValue(fourier2::SKIN);
	patchInput(m, F::DECAY_CV, 10);
	peak(m, args, 64, 0);
	assert(m.lanes[0].bank.ratio[1] < 1.6f && m.lanes[0].bank.ratio[0] == 1.f);
	assert(m.used[F::DECAY] == 1.f);
	fourier2::Motion motion;
	motion.advance(42, 0.3f, true);
	float start = motion.gain(3, 1);
	motion.advance(42, 0.3f, false);
	assert(motion.gain(3, 1) != start);
	motion.advance(42, 0.3f, true);
	assert(motion.gain(3, 1) == start);
	motion.advance(43, 0.3f, true);
	assert(motion.gain(3, 1) != start);
}

static void vowels() {
	R m;
	connect(m);
	auto args = clockAt(48000);
	for (int j = 0; j <= 8; ++j) {
		patchInput(m, R::VOWEL_CV, j * 1.25f);
		peak(m, args, 256, R::MAIN);
		for (int i = 0; i < 4; ++i) {
			float expected = 0.5f * (formants[j/2][i] + formants[(j+1)/2][i]);
			assert(std::fabs(m.readout[i+1] - expected) < 0.01f);
		}
		assert(std::fabs(m.effective[R::VOWEL] - j/8.f) < 0.0001f);
	}
	m.params[R::TRACK_FREQ+2].setValue(1);
	patchInput(m, R::VOCT, 2);
	peak(m, args, 256, R::MAIN);
	assert(m.readout[1] == formants[4][0]);
	assert(std::fabs(m.readout[3] - 2.f * formants[4][2]) < 0.01f);
	patchInput(m, R::EXT+3, -2.5f);
	peak(m, args, 256, R::MAIN);
	assert(std::fabs(m.outputs[R::RAW+3].getVoltage() + 2.5f) < 0.01f);
	assert(m.readout[4] == -1.f);
}

static void masks() {
	// Exactly 200 samples per cycle.
	auto args = clockAt(referenceHz * 200.f);
	for (int mask = 1; mask <= 8; ++mask) {
		R m;
		connect(m);
		m.params[R::OCTAVE].setValue(4);
		m.params[R::MASK].setValue(mask);
		m.params[R::BLEND].setValue(1);
		for (int cycle = 0; cycle < 16; ++cycle) {
			float env = 0, fund = 0, main = 0;
			for (int s = 0; s < 200; ++s) {
				m.process(args);
				if (s < 16) continue; // Allow the downsampling filter to settle.
				env = std::max(env, m.outputs[R::ENV+2].getVoltage());
				fund = std::max(fund, m.outputs[R::FUND].getVoltage());
				main = std::max(main, std::fabs(m.outputs[R::MAIN].getVoltage()));
			}
			assert(fund > 4.9f);
			if (cycle % mask == 0) assert(env > 5 && main > 0.4f);
			else assert(env == 0 && main == 0);
		}
		patchInput(m, R::RESET, 10);
		assert(peak(m, args, 60, R::ENV) > 5);
	}
	R soft;
	connect(soft);
	soft.params[R::RISE].setValue(1);
	soft.params[R::RISE+1].setValue(0);
	peak(soft, args, 12, 0);
	assert(soft.outputs[R::ENV].getVoltage() < 0.1f);
	assert(soft.outputs[R::ENV+1].getVoltage() > 6.f);
	soft.params[R::TIMING].setValue(1);
	peak(soft, args, 40, 0);
	assert(soft.outputs[R::ENV+1].getVoltage() == 0);
	assert(peak(soft, args, 100, R::ENV+1) > 6.f);
}

static void spectrum() {
	F m;
	m.analyze = true;
	m.fundSquare = true;
	m.color = 3;
	auto saved = m.dataToJson();
	m.onReset();
	assert(!m.analyze && !m.fundSquare);
	m.dataFromJson(saved);
	json_decref(saved);
	assert(m.analyze && m.fundSquare && m.color == 3);
	EpSpectrumView view(&m, Vec(), Vec(400,73), "OUT A");
	for (int i = 0; i < m.N; ++i) m.record(5.f * std::sin(2.f*M_PI*32*i/m.N), 48000);
	assert(m.ready);
	view.step();
	int x = int(view.columns * view.position(750.f));
	assert(!m.ready && view.heights[x] > 0.99f && view.heights[x+5] < 0.01f);
}

template<class T>
static void stress(float rate, int voct, int fmInput, int fmDepth) {
	T m;
	connect(m);
	auto args = clockAt(rate);
	m.params[fmDepth].setValue(1);
	for (int c = 0; c < 16; ++c) patchInput(m, voct, (c-8)*0.5f, c);
	for (int i = 0; i < 2048; ++i) {
		patchInput(m, fmInput, i < 256 ? -1.f : 4.f*std::sin(i*0.017f));
		m.process(args);
		for (int j = 0; j < int(m.outputs.size()); ++j) {
			assert(m.outputs[j].getChannels() == 16);
			bool envelope = m.outputs.size() == R::OUTPUTS && j >= R::ENV;
			for (int c = 0; c < 16; ++c) {
				float x = m.outputs[j].getVoltage(c);
				assert(std::isfinite(x) && (envelope ? x >= 0 && x <= 8 : std::fabs(x) <= 10));
			}
		}
	}
}

static void benchmark(int channels, int mode) {
	F m;
	connect(m);
	m.params[F::VOICES_PARAM].setValue(mode);
	m.params[F::SPREAD_PARAM].setValue(.4f);
	for (int i = 0; i < channels; ++i) patchInput(m, F::PITCH_INPUT, -4.f, i);
	auto start = std::chrono::steady_clock::now();
	float level = peak(m, clockAt(48000), 48000, F::A_OUTPUT);
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	assert(level > 0 && m.shownPartials == float(512/channels));
	std::printf("Onde Spectrale, 48 kHz, %d channels x %d unison x %.0f partials: %.1f ms per second\n",
	            channels, m.voices, m.shownPartials.load(), seconds*1000);
}

// DETUNE jack: each note reads its own channel. A mono cable controls all notes.
static void detunePerNote() {
	auto args = clockAt(48000);
	auto run = [&](int detuneChannels, float v0, float v1, float* a, float* b) {
		F m;
		connect(m);
		m.params[F::VOICES_PARAM].setValue(1);
		patchInput(m, F::PITCH_INPUT, 0);
		patchInput(m, F::PITCH_INPUT, 0, 1);
		if (detuneChannels > 0) patchInput(m, F::SPREAD_INPUT, v0);
		if (detuneChannels > 1) patchInput(m, F::SPREAD_INPUT, v1, 1);
		for (int i = 0; i < 2000; ++i) {
			m.process(args);
			a[i] = m.outputs[F::A_OUTPUT].getVoltage(0);
			b[i] = m.outputs[F::A_OUTPUT].getVoltage(1);
		}
	};
	static float none[2][2000], poly[2][2000], mono[2][2000];
	run(0, 0, 0, none[0], none[1]);
	run(2, 0.f, 10.f, poly[0], poly[1]);
	run(1, 10.f, 0, mono[0], mono[1]);
	assert(std::memcmp(none[0], none[1], sizeof none[0]) == 0);
	assert(std::memcmp(none[0], poly[0], sizeof none[0]) == 0);
	assert(std::memcmp(none[1], poly[1], sizeof none[1]) != 0);
	assert(std::memcmp(mono[0], mono[1], sizeof mono[0]) == 0);
	assert(std::memcmp(none[0], mono[0], sizeof none[0]) != 0);
	assert(std::memcmp(poly[1], mono[1], sizeof mono[1]) == 0);
}

static void patchStorage() {
	F f;
	Spectrum editor;
	editor.m = &f;
	editor.box.size = Vec(400,73);
	assert(editor.index(8) == 0 && editor.index(392) == 15);
	assert(editor.value(58) == 0 && editor.value(22) == 1);
	editor.set(0, 0.25f);
	editor.set(15, 0.75f);
	f.params[F::MODEL].setValue(2);
	f.params[F::SEED].setValue(125);
	auto data = f.paramsToJson();
	F clone;
	clone.paramsFromJson(data);
	json_decref(data);
	assert(clone.params[F::LEVEL].getValue() == 0.25f);
	assert(clone.params[F::LEVEL+15].getValue() == 0.75f);
	assert(clone.params[F::MODEL].getValue() == 2 && clone.params[F::SEED].getValue() == 125);

	R r;
	r.params[R::VOWEL].setValue(2.25f);
	r.params[R::LEVEL+3].setValue(0.5f);
	r.params[R::MASK].setValue(3);
	data = r.paramsToJson();
	R restored;
	restored.paramsFromJson(data);
	json_decref(data);
	assert(restored.params[R::VOWEL].getValue() == 2.25f);
	assert(restored.params[R::LEVEL+3].getValue() == 0.5f);
	assert(restored.params[R::MASK].getValue() == 3);
}

static void formantCvTravel() {
	auto args = clockAt(48000);
	auto check = [&](int param, int input, int depth = -1) {
		for (float volts : {0.f, 2.5f, 5.f, 7.5f, 10.f, -5.f}) {
			R cv, manual;
			connect(cv);
			connect(manual);
			auto* q = cv.paramQuantities[param];
			float start = volts < 0 ? q->getMaxValue() : q->getMinValue();
			float target = start + (q->getMaxValue() - q->getMinValue()) * (volts / 10.f);
			if (param == R::MASK) target = std::round(target);
			cv.params[param].setValue(start);
			manual.params[param].setValue(target);
			if (depth >= 0) cv.params[depth].setValue(1.f);
			patchInput(cv, input, volts);
			for (int n = 0; n < 512; ++n) {
				cv.process(args);
				manual.process(args);
				assert(std::fabs(cv.outputs[R::MAIN].getVoltage() - manual.outputs[R::MAIN].getVoltage()) < 1e-5f);
			}
			float position = (target - q->getMinValue()) / (q->getMaxValue() - q->getMinValue());
			assert(std::fabs(cv.effective[param].load() - position) < 1e-6f);
		}
	};
	check(R::BLEND, R::BLEND_CV);
	check(R::BALANCE, R::BAL_CV);
	check(R::VOWEL, R::VOWEL_CV);
	check(R::MASK, R::MASK_CV);
	for (int i = 0; i < 4; ++i) {
		check(R::FREQ+i, R::FREQ_CV+i, R::FREQ_DEPTH+i);
		check(R::RING+i, R::RING_CV+i, R::RING_DEPTH+i);
		check(R::CHIRP+i, R::CHIRP_CV+i, R::CHIRP_DEPTH+i);
	}
}

static void ringResponse() {
	R m;
	connect(m);
	auto args = clockAt(48000);
	float previous = 0.f;
	for (int step = 0; step <= 1000; ++step) {
		float knob = step / 1000.f;
		for (int i = 0; i < 4; ++i) {
			m.params[R::TRACK_RING+i].setValue(1.f);
			m.params[R::RING+i].setValue(i % 2 ? 0.f : knob);
			m.params[R::RING_DEPTH+i].setValue(1.f);
			if (i % 2) patchInput(m, R::RING_CV+i, knob * 10.f);
		}
		m.displayClock = 0;
		m.process(args);
		float rate = m.burst[0][1].load();
		if (step) assert(rate < previous);
		previous = rate;
		for (int i = 1; i < 4; ++i)
			assert(std::fabs(m.burst[i][1].load() / rate - 1.f) < 1e-5f);
		assert(std::fabs(m.effective[R::RING+1].load() - knob) < 1e-6f);
		if (step == 0 || step >= 680 || step == 100 || step == 250) {
			float exponent = step == 100 ? 0.37f : step == 250 ? 0.445f : knob;
			assert(std::fabs(rate / (460.f * std::pow(0.00025f, exponent)) - 1.f) < 1e-5f);
		}
	}
}

static void chirpCv() {
	struct Case { float knob, depth, volts, expected; };
	for (Case c : {Case{-1, 1, 10, 1}, {-1, 1, 5, 0}, {-1, 1, 0, -1},
	               {0, 1, -5, -1}, {0, 1, 5, 1}, {0, -1, 2.5f, -0.5f},
	               {0, 0.5f, 5, 0.5f}, {0, 0.25f, 20, 0.5f}, {0, 1, 10, 1}}) {
		R m;
		connect(m);
		for (int i = 0; i < 4; ++i) {
			m.params[R::CHIRP+i].setValue(c.knob);
			m.params[R::CHIRP_DEPTH+i].setValue(c.depth);
			patchInput(m, R::CHIRP_CV+i, c.volts);
		}
		m.process(clockAt(48000));
		for (int i = 0; i < 4; ++i) {
			assert(m.burst[i][2].load() == c.expected);
			assert(m.effective[R::CHIRP+i].load() == (c.expected + 1.f) / 2.f);
		}
	}
}

int main() {
	Context context;
	context.engine = new engine::Engine;
	contextSet(&context);
	patchStorage();
	detunePerNote();
	bandsAndModels();
	vowels();
	chirpCv();
	formantCvTravel();
	ringResponse();
	masks();
	spectrum();
	for (float rate : {44100.f, 48000.f, 96000.f}) {
		strikes(rate);
		stress<F>(rate, F::PITCH_INPUT, F::LIN_FM_INPUT, F::LIN_FM_PARAM);
		stress<R>(rate, R::VOCT, R::GFM, R::GLOBAL_FM);
	}
	benchmark(1, 0);
	benchmark(16, 0);
	benchmark(16, 2);
	std::puts("Onde Spectrale and Onde Formantique Rack tests passed");
}
