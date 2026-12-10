// Run with make test-rack.
#include "../src/Ripple.cpp"
#include <cassert>
#include <cstdio>
Plugin* pluginInstance = nullptr;

static void connectOutputs(Ripple& m) {
	for (auto& out : m.outputs) out.channels = 1;
}

static void checkPolyphony() {
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	Ripple chord;
	Ripple reference[16];
	connectOutputs(chord);
	for (auto& voice : reference) connectOutputs(voice);
	chord.inputs[Ripple::VOCT].channels = 16;
	for (int c = 0; c < 16; ++c) {
		float pitch = (c-8)/12.f;
		chord.inputs[Ripple::VOCT].setVoltage(pitch, c);
		reference[c].inputs[Ripple::VOCT].channels = 1;
		reference[c].inputs[Ripple::VOCT].setVoltage(pitch);
	}
	chord.params[Ripple::PITCH_FM].setValue(0.5f);
	chord.params[Ripple::GLOBAL_FM].setValue(0.2f);
	for (auto& voice : reference) {
		voice.params[Ripple::PITCH_FM].setValue(0.5f);
		voice.params[Ripple::GLOBAL_FM].setValue(0.2f);
	}
	for (int input = 1; input < Ripple::INPUTS; ++input) {
		int width = input % 2 ? 1 : 12;
		chord.inputs[input].channels = width;
		for (int c = 0; c < width; ++c)
			chord.inputs[input].setVoltage(0.1f + 0.02f*c, c);
		for (int c = 0; c < 16; ++c) {
			reference[c].inputs[input].channels = 1;
			reference[c].inputs[input].setVoltage(chord.inputs[input].getPolyVoltage(c));
		}
	}
	for (int i = 0; i < 1024; ++i) {
		chord.process(args);
		for (int c = 0; c < 16; ++c) {
			reference[c].process(args);
			for (int j = 0; j < Ripple::OUTPUTS; ++j) {
				assert(chord.outputs[j].getChannels() == 16);
				assert(std::fabs(chord.outputs[j].getVoltage(c) - reference[c].outputs[j].getVoltage()) < 0.0001f);
			}
		}
	}
	chord.inputs[Ripple::VOCT].setChannels(3);
	chord.process(args);
	for (auto& output : chord.outputs) assert(output.getChannels() == 3);
	chord.inputs[Ripple::VOCT].channels = 0;
	chord.process(args);
	for (auto& output : chord.outputs) assert(output.getChannels() == 1);
}

static void checkThroughZero() {
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (int input : {Ripple::PFM, Ripple::GFM}) {
		Ripple m;
		connectOutputs(m);
		assert(m.params[Ripple::PITCH_MODE].getValue() == 1);
		assert(m.params[Ripple::GLOBAL_MODE].getValue() == 1);
		m.inputs[input].channels = 1;
		m.params[input == Ripple::PFM ? Ripple::PITCH_FM : Ripple::GLOBAL_FM].setValue(1);
		for (int i = 0; i < 37; ++i) m.process(args);
		m.inputs[input].setVoltage(-1);
		double stopped = m.voices[0].phase;
		float before = m.outputs[Ripple::IMP_A].getVoltage();
		float raw = m.outputs[Ripple::RAW_A].getVoltage();
		float motion = 0;
		for (int i = 0; i < 256; ++i) {
			m.process(args);
			float v = m.outputs[Ripple::RAW_A].getVoltage();
			if (i > 16) motion += std::fabs(v - raw);
			raw = v;
		}
		assert(m.voices[0].phase == stopped);
		if (input == Ripple::GFM) {
			assert(motion > 1);
			assert(m.outputs[Ripple::IMP_A].getVoltage() < before);
		}
		else assert(motion < 0.001);
		m.inputs[input].setVoltage(-2);
		m.process(args);
		assert(std::fabs(m.voices[0].phase - stopped + referenceHz*args.sampleTime) < 1e-7);
		m.inputs[input].setVoltage(0);
		m.process(args);
		assert(std::fabs(m.voices[0].phase - stopped) < 1e-7);
	}
}

// Each damp and warp CV input has a depth control. New modules: depth 0 (plugin rule). Older patches: depth 1.
static void checkDepthControls() {
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (int i = 0; i < 2; ++i) {
		{
			Ripple m;
			assert(m.params[Ripple::DEPTH_A+i].getValue() == 0);
			assert(m.params[Ripple::DAMP_DEPTH_A+i].getValue() == 0);
			assert(m.params[Ripple::WARP_DEPTH_A+i].getValue() == 0);
		}
		float impulse[3];
		int step = 0;
		for (float depth : {0.f, 0.5f, 1.f}) {
			Ripple m;
			connectOutputs(m);
			m.params[Ripple::DAMP_A+i].setValue(0.5f);
			m.params[Ripple::DAMP_DEPTH_A+i].setValue(depth);
			m.params[Ripple::WARP_DEPTH_A+i].setValue(depth);
			m.inputs[Ripple::DAMP_CV+i].channels = 1;
			m.inputs[Ripple::DAMP_CV+i].setVoltage(2);
			m.inputs[Ripple::WARP_CV+i].channels = 1;
			m.inputs[Ripple::WARP_CV+i].setVoltage(-5);
			// The first call stores the values in use (knob + CV x depth).
			m.process(args);
			assert(std::fabs(m.effective[Ripple::DAMP_A+i] - (0.5f + 0.2f*depth)) < 1e-6f);
			assert(std::fabs(m.effective[Ripple::WARP_A+i] - (0.5f - 0.25f*depth)) < 1e-6f);
			assert(std::fabs(m.burst[i][2] + 0.5f*depth) < 1e-6f);
			// The other element does not change.
			assert(m.effective[Ripple::DAMP_A+1-i] < 0);
			// A longer decay gives a higher mean level at the impulse output.
			float sum = 0;
			for (int s = 0; s < 4800; ++s) {
				m.process(args);
				sum += m.outputs[Ripple::IMP_A+i].getVoltage();
			}
			impulse[step++] = sum;
		}
		assert(impulse[0] < impulse[1] && impulse[1] < impulse[2]);
	}
	// CHIRP depth is bipolar (-100 to +100 %): a negative depth moves CHIRP in the opposite direction.
	for (int i = 0; i < 2; ++i) {
		Ripple m;
		connectOutputs(m);
		m.params[Ripple::WARP_DEPTH_A+i].setValue(-1.f);
		m.inputs[Ripple::WARP_CV+i].channels = 1;
		m.inputs[Ripple::WARP_CV+i].setVoltage(-5);
		m.process(args);
		assert(std::fabs(m.effective[Ripple::WARP_A+i] - 0.75f) < 1e-6f);
		assert(m.paramQuantities[Ripple::WARP_DEPTH_A+i]->getMinValue() == -1.f);
	}
	// A patch made before the ring and chirp depth knobs has no values for them: they load at full depth.
	// (Module::fromJson needs the plugin list of Rack, so the test calls the part that loads the params. Saved
	// values cannot be tested here: Rack sets them through the engine, and the test has no engine.)
	{
		Ripple old;
		json_t* paramsJ = json_array();
		old.paramsFromJson(paramsJ);
		json_decref(paramsJ);
		for (int i = 0; i < 2; ++i) {
			assert(old.params[Ripple::DAMP_DEPTH_A+i].getValue() == 1);
			assert(old.params[Ripple::WARP_DEPTH_A+i].getValue() == 1);
			assert(old.params[Ripple::DEPTH_A+i].getValue() == 0);
		}
		assert(old.params[Ripple::PITCH_MODE].getValue() == 0);
	}
	// The burst picture: waves per cycle and decay per cycle at the default settings.
	Ripple m;
	connectOutputs(m);
	m.process(args);
	assert(std::fabs(m.burst[0][0] - 0.5f*std::pow(480.f, RIPPLE_DEFAULT_FREQ)) < 1e-3f);
	assert(std::fabs(m.burst[1][0] - 0.5f*std::pow(480.f, RIPPLE_DEFAULT_FREQ)) < 1e-3f);
	assert(std::fabs(m.burst[0][1] - 460.f*std::pow(0.00025f, RIPPLE_DEFAULT_RING)) < 1e-3f);
	// One octave up with FIXED ratio: half as many waves fit in a cycle.
	Ripple fixed;
	connectOutputs(fixed);
	fixed.params[Ripple::TRACK_R_A].setValue(0);
	fixed.inputs[Ripple::VOCT].channels = 1;
	fixed.inputs[Ripple::VOCT].setVoltage(1);
	fixed.process(args);
	assert(std::fabs(fixed.burst[0][0] - 0.25f*std::pow(480.f, RIPPLE_DEFAULT_FREQ)) < 1e-3f);
	assert(std::fabs(fixed.burst[1][0] - 0.5f*std::pow(480.f, RIPPLE_DEFAULT_FREQ)) < 1e-3f);
}

int main() {
	checkThroughZero();
	checkDepthControls();
	checkPolyphony();
	for (float rate : {44100.f, 48000.f, 96000.f}) {
		Ripple m;
		connectOutputs(m);
		Module::ProcessArgs args{};
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		auto patch = [&](int id, float v) {
			m.inputs[id].channels = 1;
			m.inputs[id].setVoltage(v);
		};
		auto countCycles = [&]() {
			int crossings = 0;
			float last = 0.f;
			for (int s = 0; s < int(rate); ++s) {
				m.process(args);
				for (int i = 0; i < Ripple::OUTPUTS; ++i) {
					float v = m.outputs[i].getVoltage();
					assert(std::isfinite(v));
					assert(v >= (i < Ripple::IMP_A ? -5.f : 0.f));
					assert(v <= (i < Ripple::IMP_A ? 5.f : 8.f));
				}
				float v = m.outputs[Ripple::FUND].getVoltage();
				if (last < 0 && v >= 0) ++crossings;
				last = v;
			}
			return crossings;
		};
		assert(std::abs(countCycles()-262) <= 2);
		float formant = m.readout[1].load();
		patch(Ripple::VOCT, 1);
		assert(std::abs(countCycles()-523) <= 2);
		assert(std::fabs(m.readout[1]-2*formant) < 0.1f);
		m.params[Ripple::TRACK_R_A].setValue(0);
		m.params[Ripple::GLOBAL_MODE].setValue(0);
		m.params[Ripple::GLOBAL_FM].setValue(1);
		patch(Ripple::GFM, 1);
		assert(std::abs(countCycles()-1047) <= 2);
		assert(std::fabs(m.readout[1]-formant) < 0.1f);
		assert(std::fabs(m.readout[2]-referenceHz*std::pow(480.f,RIPPLE_DEFAULT_FREQ)) < 0.5f);
	}
	// Compare the element outputs with main while isolating element A.
	Ripple m;
	connectOutputs(m);
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	m.params[Ripple::MIX_AB].setValue(0);
	m.params[Ripple::MIX_FUND].setValue(1);
	float difference = 0, energy = 0, errorEnergy = 0;
	for (int i=0; i<4096; ++i) {
		m.process(args);
		float raw = m.outputs[Ripple::RAW_A].getVoltage();
		float main = m.outputs[Ripple::MAIN].getVoltage();
		energy += main*main;
		difference += std::fabs(raw-main);
		float error = main - raw*m.outputs[Ripple::IMP_A].getVoltage()/8.f;
		errorEnergy += error*error;
	}
	// The three independent downsampling filters differ at burst edges.
	assert(errorEnergy < 0.01f * energy);
	assert(energy > 10 && difference > 100);
	std::puts("Ripple Rack tests passed");
}
