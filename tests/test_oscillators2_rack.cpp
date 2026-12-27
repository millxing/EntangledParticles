// Run with make test-rack. Exercise the actual Rack signal paths at audio rate.
#include "../src/Fourier2.cpp"
#include "../src/Ripple2.cpp"
#include "../src/Impulse.cpp"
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
	assert(m.meters[0].energy[0] > m.meters[0].energy[3] * 1.5f);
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

static void roundRobin(float rate) {
	auto args = clockAt(rate);
	F m;
	connect(m);
	assert(m.assignment == 0 && !m.followPitch);
	m.params[F::DECAY].setValue(0.5f);
	int index = 0;
	for (int width : {2, 3, 4, 8}) {
		m.assignment = ++index;
		patchInput(m, F::TRIG, 0);
		patchInput(m, F::PITCH_INPUT, 0);
		for (int i = 0; i < width; ++i) patchInput(m, F::DECAY_CV, i * 0.5f, i);
		m.process(args);
		for (auto& out : m.outputs) assert(out.getChannels() == width);
		for (int n = 0; n <= width; ++n) {
			int ch = n % width;
			patchInput(m, F::PITCH_INPUT, 0.25f * n);
			patchInput(m, F::TRIG, 10);
			assert(peak(m, args, 128, F::FUND_OUTPUT, ch) > 1.f);
			assert(m.newest == ch);
			if (n == 0) assert(peak(m, args, 64, F::FUND_OUTPUT, 1) == 0);
			patchInput(m, F::TRIG, 0);
			patchInput(m, F::PITCH_INPUT, -1);
			m.process(args);
			assert(m.heldPitch[ch] == 0.25f * n);
			if (ch) assert(m.lanes[ch].decayStep < m.lanes[ch-1].decayStep);
		}
		for (int ch = 0; ch < width; ++ch)
			assert(peak(m, args, 128, F::FUND_OUTPUT, ch) > 1.f);
	}

	m.followPitch = true;
	m.process(args);
	assert(m.heldPitch[0] == -1);
	patchInput(m, F::PITCH_INPUT, 1);
	patchInput(m, F::TRIG, 10);
	m.process(args);
	patchInput(m, F::PITCH_INPUT, 2);
	patchInput(m, F::TRIG, 0);
	m.process(args);
	assert(m.heldPitch[0] == -1 && m.heldPitch[1] == 2);
	assert(m.heldPitch[2] == 0.5f);
	// Live modulation continues on older notes.
	patchInput(m, F::DECAY_CV, 5);
	m.inputs[F::DECAY_CV].channels = 1;
	peak(m, args, 128, F::A_OUTPUT);
	assert(m.lanes[0].decayStep == m.lanes[1].decayStep);

	patchInput(m, F::PITCH_INPUT, 0, 7);
	m.process(args);
	assert(!m.assigning && m.channels == 8);
	m.inputs[F::PITCH_INPUT].channels = 1;
	patchInput(m, F::TRIG, 10, 15);
	assert(peak(m, args, 128, F::FUND_OUTPUT, 15) > 1);
	assert(!m.assigning && m.channels == 16);
	m.inputs[F::TRIG].channels = 1;
	patchInput(m, F::TRIG, 10);
	m.process(args);
	assert(m.assigning && m.channels == 8 && m.newest == 0);
	m.inputs[F::TRIG].channels = 0;
	m.process(args);
	assert(!m.assigning && m.channels == 1);

	auto data = m.dataToJson();
	m.onReset();
	assert(m.assignment == 0 && !m.followPitch);
	m.dataFromJson(data);
	assert(m.assignment == 4 && m.followPitch);
	json_decref(data);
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
	assert(m.meters[0].energy[2] > 0 && m.meters[0].energy[0] == 0 && m.meters[0].energy[3] == 0);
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
			float fund = 0, main = 0;
			for (int s = 0; s < 200; ++s) {
				m.process(args);
				if (s < 16) continue; // Allow the downsampling filter to settle.
				fund = std::max(fund, m.outputs[R::FUND].getVoltage());
				main = std::max(main, std::fabs(m.outputs[R::MAIN].getVoltage()));
			}
			assert(fund > 4.9f);
			if (cycle % mask == 0) assert(main > 0.4f);
			else assert(main == 0);
		}
		patchInput(m, R::RESET, 10);
		assert(peak(m, args, 60, R::MAIN) > 0.4f);
	}
	// Isolate formant B with a constant carrier to observe its envelope at MAIN.
	R soft;
	connect(soft);
	soft.params[R::BLEND].setValue(1);
	soft.params[R::BALANCE].setValue(0);
	soft.params[R::LEVEL].setValue(0);
	patchInput(soft, R::EXT+1, 5);
	soft.params[R::RISE+1].setValue(1);
	assert(peak(soft, args, 12, R::MAIN) < 0.1f);
	soft.params[R::RISE+1].setValue(0);
	assert(peak(soft, args, 16, R::MAIN) > 0.3f);
	soft.params[R::TIMING].setValue(1);
	peak(soft, args, 40, R::MAIN);
	assert(soft.outputs[R::MAIN].getVoltage() == 0);
	assert(peak(soft, args, 100, R::MAIN) > 0.3f);
}

static void formantAssignment(float rate) {
	auto args = clockAt(rate);
	R m;
	connect(m);
	patchInput(m, R::VOCT, -0.25f);
	patchInput(m, R::GATE, 5);
	m.process(args);
	assert(m.outputs[R::PITCH_OUT].getVoltage() == -0.25f);
	assert(m.outputs[R::GATE_OUT].getVoltage() == 5);
	int index = 0;
	for (int width : {2, 3, 4, 8}) {
		m.assignment = ++index;
		m.process(args);
		assert(m.newest == -1);
		for (auto& out : m.outputs) assert(out.getChannels() == width);
		for (int i = 0; i < width+1; ++i) {
			int ch = i % width;
			patchInput(m, R::GATE, 0);
			m.process(args);
			assert(m.outputs[R::GATE_OUT].getVoltageSum() == 0);
			patchInput(m, R::VOCT, i * 0.25f);
			patchInput(m, R::GATE, 5);
			peak(m, args, R::settle, R::MAIN);
			patchInput(m, R::VOCT, -1);
			for (int t = 0; t < 20; ++t) {
				m.process(args);
				assert(m.outputs[R::PITCH_OUT].getVoltage(ch) == i * 0.25f);
				assert(m.outputs[R::GATE_OUT].getVoltage(ch) == 5);
				assert(m.outputs[R::GATE_OUT].getVoltageSum() == 5);
			}
		}
	}
	m.followPitch = true;
	patchInput(m, R::GATE, 0);
	peak(m, args, R::settle, R::MAIN);
	patchInput(m, R::GATE, 10);
	patchInput(m, R::VOCT, 1);
	m.process(args);
	patchInput(m, R::VOCT, 1.5f);
	m.process(args);
	assert(m.outputs[R::PITCH_OUT].getVoltage(0) == -1);
	assert(m.outputs[R::PITCH_OUT].getVoltage(1) == 1.5f);
	patchInput(m, R::VOCT, 2, 7);
	m.process(args);
	assert(!m.assigning && m.outputs[R::PITCH_OUT].getVoltage(7) == 2);
	assert(m.outputs[R::GATE_OUT].getVoltage(7) == 10);
	m.inputs[R::VOCT].channels = 1;
	patchInput(m, R::GATE, 7, 15);
	m.process(args);
	assert(!m.assigning && m.activeVoices == 16);
	assert(m.outputs[R::PITCH_OUT].getVoltage(15) == 1.5f);
	assert(m.outputs[R::GATE_OUT].getVoltage(15) == 7);
	m.inputs[R::GATE].channels = 1;
	m.process(args);
	assert(m.assigning && m.newest == -1);
	m.inputs[R::GATE].channels = 0;
	m.process(args);
	assert(!m.assigning && m.activeVoices == 1 && m.outputs[R::GATE_OUT].getVoltage() == 0);
	auto data = m.dataToJson();
	m.onReset();
	assert(!m.assignment && !m.followPitch);
	m.dataFromJson(data);
	json_decref(data);
	assert(m.assignment == 4 && m.followPitch);
}

// The pitch and the gate of one note can come through a different number of cables, and each
// cable is one sample. No voice may take the pitch of the note before or after it.
template <typename M>
static void lateAndEarlyPitch(float rate, int voct, int gate) {
	auto args = clockAt(rate);
	const float notes[] = {0.5f, 1.25f, -0.75f, 2.f, 0.25f};
	for (bool follow : {false, true}) {
		for (int lag : {-20, -3, -1, 0, 1, 3, 20}) {
			M m;
			connect(m);
			m.assignment = 3;
			m.followPitch = follow;
			patchInput(m, voct, 0);
			patchInput(m, gate, 0);
			peak(m, args, 100, 0);
			for (int n = 0; n < 5; ++n) {
				for (int t = 0; t < 2000; ++t) {
					if (t == 100 + lag) patchInput(m, voct, notes[n]);
					if (t == 100) patchInput(m, gate, 10);
					if (t == 900) patchInput(m, gate, 0);
					m.process(args);
				}
				for (int old = std::max(0, n-3); old <= n; ++old)
					assert(m.heldPitch[old % 4] == notes[old]);
			}
		}
	}
	// Two notes closer together than the window keep their own pitches.
	M m;
	connect(m);
	m.assignment = 3;
	patchInput(m, voct, 0);
	patchInput(m, gate, 0);
	peak(m, args, 100, 0);
	for (int n = 0; n < 4; ++n) {
		patchInput(m, voct, notes[n]);
		patchInput(m, gate, 10);
		peak(m, args, 5, 0);
		patchInput(m, gate, 0);
		peak(m, args, 5, 0);
	}
	for (int n = 0; n < 4; ++n) assert(m.heldPitch[n] == notes[n]);
}

// A new voice count keeps the pitch of the notes that ring. The single-voice displays and the
// knob marks show the newest note, or the channel that is open in Onde Spectrale.
static void routingAndMarks() {
	auto args = clockAt(48000);
	R r;
	connect(r);
	r.assignment = 3;
	patchInput(r, R::VOCT, 0);
	patchInput(r, R::GATE, 0);
	r.params[R::TRACK_FREQ].setValue(1);
	for (int c = 0; c < 4; ++c) patchInput(r, R::BAL_CV, c, c);
	peak(r, args, 100, 0);
	for (int n = 0; n < 3; ++n) {
		patchInput(r, R::VOCT, n + 1);
		patchInput(r, R::GATE, 10);
		peak(r, args, 600, 0);
		patchInput(r, R::GATE, 0);
		peak(r, args, 600, 0);
		assert(std::fabs(r.effective[R::BALANCE] - (0.5f + 0.1f*n)) < 1e-6f);
		assert(std::fabs(r.readout[1] / (400.f * std::exp2(float(n+1)))  - 1.f) < 1e-3f);
	}
	// Voice shown > Voice 1 keeps the burst screens and the marks on the first voice.
	r.showFirst = true;
	peak(r, args, 600, 0);
	assert(std::fabs(r.effective[R::BALANCE] - 0.5f) < 1e-6f);
	assert(std::fabs(r.readout[1] / 800.f - 1.f) < 1e-3f);
	auto* data = r.dataToJson();
	r.onReset();
	assert(!r.showFirst);
	r.dataFromJson(data);
	assert(r.showFirst);
	json_decref(data);
	r.showFirst = false;
	r.process(args);
	for (int n = 0; n < 3; ++n) {
		patchInput(r, R::VOCT, n + 1);
		patchInput(r, R::GATE, 10);
		peak(r, args, 100, 0);
		patchInput(r, R::GATE, 0);
		peak(r, args, 100, 0);
	}
	r.assignment = 4;
	r.process(args);
	for (int c = 0; c < 3; ++c) assert(r.heldPitch[c] == c + 1);
	for (int c = 4; c < 8; ++c) assert(r.heldPitch[c] == 3);
	assert(r.shownVoice() == 0);

	// The old ENV outputs keep their numbers and stay silent.
	assert(R::PITCH_OUT == 10 && R::GATE_OUT == 11);
	for (int i = 6; i < 10; ++i) assert(peak(r, args, 300, i) == 0);

	F f;
	connect(f);
	f.assignment = 3;
	patchInput(f, F::TRIG, 0);
	f.params[F::TILT_PARAM].setValue(0);
	for (int c = 0; c < 4; ++c) patchInput(f, F::TILT_INPUT, 2*c, c);
	auto tilt = [&](float wanted) {
		peak(f, args, 100, 0);
		assert(std::fabs(f.used[F::TILT_PARAM] - wanted) < 1e-6f);
	};
	tilt(0);
	for (int n = 0; n < 2; ++n) {
		patchInput(f, F::TRIG, 10);
		peak(f, args, 100, 0);
		patchInput(f, F::TRIG, 0);
		tilt(0.2f*n);
	}
	Spectrum screen;
	screen.m = &f;
	screen.box.size = Vec(400, 73);
	screen.selected = 3;
	screen.step();
	tilt(0.6f);
	screen.selected = -1;
	screen.step();
	tilt(0.2f);
	f.showFirst = true;
	tilt(0);
	screen.selected = 3;
	screen.step();
	tilt(0.6f);
}

// Eight voices must be easy to tell apart in each display color.
static void voiceColors() {
	for (const auto& ink : EP_DISPLAY_INKS) {
		for (int a = 0; a < 16; ++a) {
			for (int b = 0; b < a; ++b) {
				auto x = epVoiceColor(ink, a), y = epVoiceColor(ink, b);
				float d = std::sqrt((x.r-y.r)*(x.r-y.r) + (x.g-y.g)*(x.g-y.g) + (x.b-y.b)*(x.b-y.b));
				assert(d > (a < 8 ? 0.19f : 0.14f));
			}
		}
	}
}

static void vowelDisplay() {
	R m;
	connect(m);
	auto args = clockAt(48000);
	m.params[R::VOWEL].setValue(2);
	patchInput(m, R::GATE, 0);
	for (int c = 0; c < 16; ++c)
		patchInput(m, R::VOWEL_CV, (c-7)*1.25f, c);
	auto checkWidth = [&](int width) {
		m.process(args);
		assert(m.shownChannels == width);
		for (int c = 0; c < width; ++c)
			assert(m.shownVowel[c] == math::clamp(2.f + (c-7)*0.5f, 0.f, 4.f));
		assert(m.effective[R::VOWEL] == 0.f);
	};
	int index = 0;
	for (int width : {1, 2, 3, 4, 8}) {
		m.assignment = index++;
		checkWidth(width);
	}
	m.assignment = 0;
	for (int width = 16; width >= 1; --width) {
		m.inputs[R::VOCT].channels = width;
		checkWidth(width);
	}
	m.assignment = 3;
	m.process(args);
	m.inputs[R::VOWEL_CV].channels = 1;
	patchInput(m, R::VOWEL_CV, 2.5f);
	for (int i = 0; i < 256; ++i) m.process(args);
	for (int c = 0; c < 4; ++c) assert(m.shownVowel[c] == 3.f);
}

static void formantImpulse() {
	auto args = clockAt(48000);
	R m, layer;
	Impulse amp;
	connect(m);
	connect(amp);
	connect(layer);
	m.assignment = 3;
	amp.params[Impulse::DECAY_PARAM].setValue(0.614f);
	for (int c = 0; c < 4; ++c) {
		patchInput(m, R::VOWEL_CV, 2.5f*c, c);
		patchInput(layer, R::VOWEL_CV, 2.5f*c, c);
	}
	float peaks[4]{};
	for (int t = 0; t < 4800; ++t) {
		patchInput(m, R::GATE, t % 1200 >= 1 && t % 1200 <= 48 ? 10 : 0);
		patchInput(m, R::VOCT, (t / 1200) * 0.25f);
		m.process(args);
		for (int c = 0; c < 4; ++c) {
			patchInput(layer, R::VOCT, m.outputs[R::PITCH_OUT].getVoltage(c), c);
			patchInput(amp, Impulse::TRIG_INPUT, m.outputs[R::GATE_OUT].getVoltage(c), c);
			patchInput(amp, Impulse::IN_INPUT, m.outputs[R::MAIN].getVoltage(c), c);
		}
		layer.process(args);
		amp.process(args);
		for (int c = 0; c < 4; ++c) {
			assert(std::fabs(m.outputs[R::MAIN].getVoltage(c) - layer.outputs[R::MAIN].getVoltage(c)) < 1e-5f);
			float out = std::fabs(amp.outputs[Impulse::OUT_OUTPUT].getVoltage(c));
			if (t < 1200*c) assert(out == 0);
			if (t >= 3800) peaks[c] = std::max(peaks[c], out);
		}
	}
	for (float level : peaks) assert(level > 0.1f);
}

static void spectralDisplay() {
	F m;
	connect(m);
	Spectrum screen;
	screen.m = &m;
	screen.box.size = Vec(400,73);
	auto args = clockAt(48000);
	m.params[F::PARTIALS_PARAM].setValue(0.f);
	for (int ch = 0; ch < 16; ++ch)
		patchInput(m, F::PARTIALS_INPUT, ch % 2 ? 10 : 0, ch);
	for (int width = 2; width <= 16; ++width) {
		m.inputs[F::PITCH_INPUT].channels = width;
		m.process(args);
		assert(m.shownChannels == width);
		for (int ch = 0; ch < width; ++ch) {
			auto& meter = m.meters[ch];
			assert(meter.partials == (ch % 2 ? 512/width : 1));
			assert((meter.energy[1] > 0.f) == bool(ch % 2));
			for (int b = 0; b < fourier2::bands; ++b)
				assert(meter.energy[b] == m.lanes[ch].bank.energy[b]);
			int rows = width > 8 ? 8 : std::min(width,4);
			Vec center(100 + 200*(ch/rows), 18 + 52*(ch%rows+.5f)/rows);
			assert(screen.navigate(center, width) && screen.selected == ch);
			assert(!screen.navigate(center, width));
			assert(screen.navigate(Vec(370,10), width) && screen.selected == -1);
		}
	}
	assert(screen.navigate(Vec(390,10),16) && screen.selected == 0);
	screen.set(0,0.f);
	peak(m,args,64,F::A_OUTPUT);
	for (auto& meter : m.meters) assert(meter.energy[0] == 0.f);
	m.inputs[F::PITCH_INPUT].channels = 1;
	m.process(args);
	screen.step();
	assert(screen.selected == -1 && !screen.navigate(Vec(40,32),1));

	// A mono sequencer drives four independent spectra, including silent channels.
	m.assignment = 3;
	patchInput(m,F::TRIG,0);
	m.process(args);
	patchInput(m,F::TRIG,10);
	m.process(args);
	patchInput(m,F::TRIG,0);
	m.process(args);
	patchInput(m,F::TRIG,10);
	m.process(args);
	assert(m.shownChannels == 4 && m.meters[1].partials == 128.f);
	assert(m.meters[1].energy[1] > 0 && m.meters[3].energy[1] == 0);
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
			for (int c = 0; c < 16; ++c) {
				float x = m.outputs[j].getVoltage(c);
				assert(std::isfinite(x) && std::fabs(x) <= 10);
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
	assert(level > 0 && m.meters[0].partials == float(512/channels));
	std::printf("Onde Spectrale, 48 kHz, %d channels x %d unison x %.0f partials: %.1f ms per second\n",
	            channels, m.voices, m.meters[0].partials.load(), seconds*1000);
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
	vowelDisplay();
	formantImpulse();
	routingAndMarks();
	voiceColors();
	detunePerNote();
	bandsAndModels();
	vowels();
	chirpCv();
	formantCvTravel();
	ringResponse();
	masks();
	spectralDisplay();
	spectrum();
	for (float rate : {44100.f, 48000.f, 96000.f}) {
		strikes(rate);
		roundRobin(rate);
		formantAssignment(rate);
		lateAndEarlyPitch<F>(rate, F::PITCH_INPUT, F::TRIG);
		lateAndEarlyPitch<R>(rate, R::VOCT, R::GATE);
		stress<F>(rate, F::PITCH_INPUT, F::LIN_FM_INPUT, F::LIN_FM_PARAM);
		stress<R>(rate, R::VOCT, R::GFM, R::GLOBAL_FM);
	}
	benchmark(1, 0);
	benchmark(16, 0);
	benchmark(16, 2);
	std::puts("Onde Spectrale and Onde Formantique Rack tests passed");
}
