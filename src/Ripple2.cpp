#include "EpVoiceModule.hpp"
#include "FourierCore.hpp"
#include <atomic>

namespace {
constexpr float referenceHz = 261.625565f;
constexpr int oversample = 4;

// Match the Rack decimator kernel. Mirror the circular history so each dot
// product reads a contiguous block and the compiler can vectorize it.
constexpr int filterLength = oversample * 12;
struct OutputHistory {
	float buffer[2 * filterLength]{};
	float push(const float* samples, int offset, const float* kernel, bool connected) {
		std::copy_n(samples, oversample, buffer + offset);
		std::copy_n(samples, oversample, buffer + offset + filterLength);
		if (!connected) return 0.f;
		const float* history = buffer + offset + oversample;
		float sum = 0.f;
		for (int i = 0; i < filterLength; ++i)
			sum += history[i] * kernel[i];
		return sum;
	}
};

// Reuse the exponential mapping for steady controls, including steady CV.
struct ControlPower {
	float previous = -1.f;
	float result = 0.f;
	float get(float base, float normalized) {
		if (previous != normalized) {
			previous = normalized;
			result = std::pow(base, normalized);
		}
		return result;
	}
};

// Linear interpolation at 1/128 of a time constant. Beyond 20 time
// constants the impulse is below 17 nanovolts even at its 8 V peak.
struct DecayTable {
	static constexpr int resolution = 128;
	float values[20 * resolution + 1];
	DecayTable() {
		for (int i = 0; i <= 20 * resolution; ++i)
			values[i] = std::exp(-float(i) / resolution);
	}
	float at(float elapsed) const {
		if (elapsed >= 20.f) return 0.f;
		float index = elapsed * resolution;
		int i = int(index);
		return values[i] + (index - i) * (values[i+1] - values[i]);
	}
};

const DecayTable decayEnvelope;

struct RippleElement {
	float chirp, rise, level, hz, rate, external, previous;
	bool square, patched;

	float waveform(float phase, float delta) const {
		float gain = math::clamp((0.125f - delta) * 64.f, 0.f, 1.f);
		if (gain == 0.f)
			return 0.f;
		phase -= std::floor(phase);
		float wave = square ? fourier::squareWave(phase, delta) : fourier::sin2pi(phase);
		return wave * gain;
	}
};

// Tuned targets for this instrument, in Hz. Vowel position is continuous.
// Separate gains keep the high formants in the background for round vowels.
constexpr float formants[5][4] = {
	{800, 1150, 2850, 3500}, {500, 1800, 2550, 3450}, {280, 2250, 3000, 3550},
	{500, 800, 2600, 3400}, {325, 700, 2350, 3250}
};
constexpr float weights[5][4] = {
	{1, .65f, .32f, .16f}, {1, .54f, .40f, .18f}, {1, .48f, .32f, .20f},
	{1, .75f, .17f, .09f}, {1, .42f, .10f, .06f}
};
constexpr float defaultRing = 0.68f;
constexpr float defaultRise = 0.12f;
const char* vowelNames[] = {"A", "E", "I", "O", "U"};

// Keep the shortest clicks near zero and give the middle range finer control.
// The quadratic ends match the adjacent slopes at 10%, 60% and 68%.
float ringExponent(float ring) {
	if (ring < 0.1f)
		return ring * (6.9f - 32.f * ring);
	if (ring < 0.6f)
		return 0.32f + 0.5f * ring;
	if (ring < defaultRing) {
		float gap = defaultRing - ring;
		return ring + 3.125f * gap * gap;
	}
	return ring;
}

float riseGain(float age, float rise) {
	if (rise <= 0.f || age >= rise) return 1.f;
	float t = age / rise;
	return t * t * (3.f - 2.f * t);
}

std::string vowelName(float position) {
	int k = math::clamp(int(position), 0, 4);
	int percent = int(std::round(100 * (position-k)));
	if (k == 4 || percent == 0) return vowelNames[k];
	if (percent == 100) return vowelNames[k+1];
	return string::f("%s > %s %d%%", vowelNames[k], vowelNames[k+1], percent);
}

struct Ripple2 : EpVoiceModule {
	enum ParamId {
		PITCH, OCTAVE, PITCH_FM, GLOBAL_FM, PITCH_MODE, GLOBAL_MODE,
		BALANCE, BLEND, VOWEL, MASK, TIMING,
		FREQ, RING = FREQ+4, CHIRP = RING+4, RISE = CHIRP+4, LEVEL = RISE+4,
		FREQ_DEPTH = LEVEL+4, RING_DEPTH = FREQ_DEPTH+4, CHIRP_DEPTH = RING_DEPTH+4,
		TRACK_FREQ = CHIRP_DEPTH+4, TRACK_RING = TRACK_FREQ+4, WAVE = TRACK_RING+4, PARAMS = WAVE+4
	};
	enum InputId {
		VOCT, PFM, GFM, BAL_CV, BLEND_CV, VOWEL_CV, MASK_CV, RESET,
		FREQ_CV, RING_CV = FREQ_CV+4, CHIRP_CV = RING_CV+4, EXT = CHIRP_CV+4, GATE = EXT+4, INPUTS
	};
	enum OutputId { MAIN, FUND, RAW, AUDIO_OUTPUTS = RAW+4, PITCH_OUT = AUDIO_OUTPUTS, GATE_OUT, OUTPUTS };

	struct Voice {
		ControlPower ratio[4], damp[4];
		double phase = 0.;
		// Carrier, decay and rise advance continuously, even at zero global FM speed.
		double carrier[4]{}, decay[4]{}, age[4]{};
		uint64_t cycle[4]{};
		bool play[4]{};
		bool initialized = false, stagger = false;
		float external[4]{};
		dsp::SchmittTrigger reset;
		Voice() { reset.process(0.f); }
		int offset = 0;
		OutputHistory history[AUDIO_OUTPUTS];
	};
	Voice voices[PORT_MAX_CHANNELS];
	int activeVoices = 0;
	dsp::SchmittTrigger gateEdge;
	float heldPitch[PORT_MAX_CHANNELS]{};
	float kernel[filterLength];
	std::atomic<float> readout[5], effective[PARAMS], burst[4][3], shownVowel[PORT_MAX_CHANNELS];
	std::atomic<int> shownChannels{1};
	std::atomic<int> shownMask{1};
	unsigned displayClock = 0;

	struct VowelQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return vowelName(getValue()); }
	};

	Ripple2() {
		gateEdge.process(0.f);
		dsp::Decimator<oversample, 12> prototype;
		std::reverse_copy(prototype.kernel, prototype.kernel + filterLength, kernel);
		for (auto& value : effective) value = -1.f;
		for (auto& value : shownVowel) value = 0.f;
		for (auto& value : readout) value = 0.f;
		for (auto& element : burst)
			for (auto& value : element) value = 0.f;
		configWithMenus(PARAMS, INPUTS, OUTPUTS, 0);
		configParam(PITCH, -12, 12, 0, "Pitch", " semitones");
		configSwitch(OCTAVE, 0, 7, 3, "Octave", {"Lo", "64 ft", "32 ft", "16 ft", "8 ft", "4 ft", "2 ft", "1 ft"});
		configParam(PITCH_FM, 0, 1, 0, "Pitch FM depth", "%", 0, 100);
		configParam(GLOBAL_FM, 0, 1, 0, "Global FM depth", "%", 0, 100);
		configSwitch(PITCH_MODE, 0, 1, 1, "Pitch FM mode", {"Exponential", "Linear through-zero"});
		configSwitch(GLOBAL_MODE, 0, 1, 1, "Global FM mode", {"Exponential", "Linear through-zero"});
		configSwitch(TIMING, 0, 1, 0, "Burst starts", {"Together", "Stagger by a quarter cycle"});
		configParam(BALANCE, 0, 1, 0.5f, "Balance (A + B to C + D)", "%", 0, 100);
		configParam(BLEND, 0, 1, 0.9f, "Blend (fundamental to formants)", "%", 0, 100);
		configParam<VowelQuantity>(VOWEL, 0, 4, 0, "Vowel");
		configParam(MASK, 1, 8, 1, "Play one burst every", " cycles")->snapEnabled = true;
		configInput(GATE, "Gate or trigger");
		configInput(VOCT, "Pitch (1 V/oct)");
		configInput(PFM, "Pitch FM");
		configInput(GFM, "Global FM");
		configInput(BAL_CV, "Balance CV");
		configInput(BLEND_CV, "Blend CV");
		configInput(VOWEL_CV, "Vowel CV (adds to the knob: 2.5 V for each vowel, −10 V to +10 V)");
		configInput(MASK_CV, "Mask CV (adds to the knob: 10 V for the full range, −10 V to +10 V)");
		configInput(RESET, "Restart fundamental and mask");
		for (int i = 0; i < 4; ++i) {
			auto name = string::f("Formant %c ", 'A'+i);
			configParam(FREQ+i, 0, 1, 0.5f, name+"frequency offset", " oct", 0, 6, -3);
			configParam(RING+i, 0, 1, defaultRing, name+"ring", "%", 0, 100);
			configParam(CHIRP+i, -1, 1, 0, name+"chirp", "%", 0, 100);
			configParam(RISE+i, 0, 1, defaultRise, name+"rise", "% of cycle", 0, 50);
			configParam(LEVEL+i, 0, 1, 0.8f, name+"level", "%", 0, 100);
			configParam(FREQ_DEPTH+i, 0, 1, 0, name+"frequency CV depth", "%", 0, 100);
			configParam(RING_DEPTH+i, 0, 1, 0, name+"ring CV depth", "%", 0, 100);
			configParam(CHIRP_DEPTH+i, -1, 1, 0, name+"chirp CV depth", "%", 0, 100);
			configSwitch(TRACK_FREQ+i, 0, 1, 0, name+"frequency tracking", {"Fixed", "Track pitch"});
			configSwitch(TRACK_RING+i, 0, 1, 0, name+"ring tracking", {"Fixed", "Track pitch"});
			configSwitch(WAVE+i, 0, 1, 0, name+"wave", {"Sine", "Square"});
			configInput(FREQ_CV+i, name+"frequency CV");
			configInput(RING_CV+i, name+"ring CV");
			configInput(CHIRP_CV+i, name+"chirp CV");
			configInput(EXT+i, name+"external wave (±5 V)");
			configOutput(RAW+i, name+"wave before envelope");
		}
		configOutput(PITCH_OUT, "Assigned pitch (1 V/oct)");
		configOutput(GATE_OUT, "Assigned gate");
		configOutput(MAIN, "Main mix");
		configOutput(FUND, "Fundamental sine");
	}

	void onReset() override {
		EpVoiceModule::onReset();
		gateEdge.process(0.f);
		activeVoices = 0;
		displayClock = 0;
	}
	float voltage(int id, int channel) {
		float v = inputs[id].getNormalPolyVoltage(0.f, channel);
		return std::isfinite(v) ? v : 0.f;
	}
	float cv(int id, int channel, float range = 10.f) {
		return math::clamp(voltage(id, channel) / range, -1.f, 1.f);
	}

	void process(const ProcessArgs& args) override {
		int width = std::max(1, std::max(inputs[VOCT].getChannels(), inputs[GATE].getChannels()));
		int count = assignedCount();
		bool useAssigner = count && width == 1 && inputs[GATE].isConnected();
		if (useAssigner) width = count;
		if (useAssigner != assigning || width != activeVoices) {
			assigning = useAssigner;
			newest = -1;
			std::fill_n(heldPitch, width, 0.f);
			for (int c = activeVoices; c < width; ++c) voices[c] = Voice{};
			activeVoices = width;
			displayClock = 0;
		}
		for (auto& out : outputs) out.setChannels(width);

		// Track the gate in Direct too, so switching modes mid-gate creates no strike.
		bool edge = gateEdge.process(voltage(GATE, 0), 0.1f, 1.f);
		if (assigning && edge) newest = (newest + 1) % width;
		if (assigning && newest >= 0 && (edge || followPitch.load()))
			heldPitch[newest] = voltage(VOCT, 0);

		bool update = (displayClock++ & 255) == 0;
		for (int c = 0; c < width; ++c) {
			float pitch = assigning ? heldPitch[c] : voltage(VOCT, c);
			float gate = assigning && c != newest ? 0.f : voltage(GATE, c);
			// Control outputs bypass oscillator tuning, FM and the audio decimator.
			outputs[PITCH_OUT].setVoltage(pitch, c);
			outputs[GATE_OUT].setVoltage(gate, c);
			processVoice(args, c, update, pitch);
		}
		if (update) shownChannels.store(width);
	}

	void processVoice(const ProcessArgs& args, int channel, bool refresh, float pitchCV) {
		bool update = refresh && channel == 0;
		auto& v = voices[channel];
		int octave = int(std::round(params[OCTAVE].getValue()));
		float pitch = (octave == 0 ? -8 : octave - 4) + params[PITCH].getValue()/12.f
			+ math::clamp(pitchCV, -10.f, 10.f);
		float noteHz = referenceHz * std::exp2(pitch);
		float pfm = 10.f * cv(PFM, channel) * params[PITCH_FM].getValue();
		float gfm = 10.f * cv(GFM, channel) * params[GLOBAL_FM].getValue();
		float tracked = noteHz * (params[PITCH_MODE].getValue() > 0.5f ? 1.f + pfm : std::exp2(pfm));
		tracked = math::clamp(tracked, -12000.f, 12000.f);
		float hz = params[GLOBAL_MODE].getValue() > 0.5f ? tracked + std::fabs(tracked) * gfm : tracked * std::exp2(gfm);
		hz = math::clamp(hz, -12000.f, 12000.f);
		float dt = args.sampleTime / oversample;
		float step = hz * dt;
		bool stagger = params[TIMING].getValue() > 0.5f;
		if (v.reset.process(cv(RESET, channel), 0.01f, 0.1f) || !v.initialized || stagger != v.stagger) {
			v.initialized = true;
			v.stagger = stagger;
			v.phase = 0.;
			for (int i = 0; i < 4; ++i) {
				// Before the first staggered boundary the delayed formants are silent.
				v.play[i] = !stagger || i == 0;
				v.cycle[i] = v.play[i] ? 1 : 0;
				v.carrier[i] = v.decay[i] = v.age[i] = 0.;
			}
		}
		auto mod = [&](int param, int input, float depth, float low = 0.f) {
			float x = math::clamp(params[param].getValue() + cv(input, channel)*depth, low, 1.f);
			if (update) effective[param].store(inputs[input].isConnected() ? (x-low)/(1-low) : -1.f, std::memory_order_relaxed);
			return x;
		};
		float balance = mod(BALANCE, BAL_CV, 1);
		float blend = mod(BLEND, BLEND_CV, 1);
		float vowel = math::clamp(params[VOWEL].getValue() + 4 * cv(VOWEL_CV, channel), 0.f, 4.f);
		if (refresh) shownVowel[channel].store(vowel, std::memory_order_relaxed);
		int mask = math::clamp(int(std::round(params[MASK].getValue() + 7 * cv(MASK_CV, channel))), 1, 8);
		int k = std::min(int(vowel), 3);
		float t = vowel - k;
		RippleElement parts[4];
		for (int i = 0; i < 4; ++i) {
			auto& r = parts[i];
			float ratio = mod(FREQ+i, FREQ_CV+i, params[FREQ_DEPTH+i].getValue());
			float damp = mod(RING+i, RING_CV+i, params[RING_DEPTH+i].getValue());
			// Chirp spans -1 to +1, twice the travel of frequency and ring.
			r.chirp = mod(CHIRP+i, CHIRP_CV+i, 2.f * params[CHIRP_DEPTH+i].getValue(), -1);
			r.rise = 0.5f * params[RISE+i].getValue();
			r.square = params[WAVE+i].getValue() > 0.5f;
			r.patched = inputs[EXT+i].isConnected();
			r.previous = v.external[i];
			r.external = v.external[i] = cv(EXT+i, channel, 5);
			float center = crossfade(formants[k][i], formants[k+1][i], t);
			float amplitude = crossfade(weights[k][i], weights[k+1][i], t);
			r.level = params[LEVEL+i].getValue() * amplitude * (i < 2 ? 1.f-balance : balance);
			float fixed = center * v.ratio[i].get(64.f, ratio) / 8.f;
			bool trackFreq = params[TRACK_FREQ+i].getValue() > 0.5f;
			bool trackRing = params[TRACK_RING+i].getValue() > 0.5f;
			r.hz = fixed * (trackFreq ? tracked / referenceHz : 1.f);
			float rate = 460.f * v.damp[i].get(0.00025f, ringExponent(damp));
			r.rate = rate * (trackRing ? std::fabs(tracked) : referenceHz);
			if (update) {
				float period = 1.f / math::clamp(noteHz, 0.4f, 12000.f);
				readout[i+1] = r.patched ? -1.f : std::fabs(r.hz);
				burst[i][0] = fixed * (trackFreq ? 1.f / referenceHz : period);
				burst[i][1] = rate * (trackRing ? 1.f : referenceHz * period);
				burst[i][2] = r.chirp;
			}
		}
		float samples[AUDIO_OUTPUTS][oversample];
		for (int s = 0; s < oversample; ++s) {
			float fundamental = fourier::sin2pi(float(v.phase));
			float mix = 0.f;
			for (int i = 0; i < 4; ++i) {
				const auto& r = parts[i];
				float progress = std::min(1.f, float(v.age[i]));
				float advance = r.hz * dt * (1.f + r.chirp * (1.f - progress));
				float raw = r.patched ? crossfade(r.previous, r.external, (s+1.f)/oversample)
				                      : r.waveform(float(v.carrier[i]), std::fabs(advance));
				float env = v.play[i] ? decayEnvelope.at(float(v.decay[i])) * riseGain(progress, r.rise) : 0.f;
				samples[RAW+i][s] = 5.f * raw;
				mix += raw * env * r.level;

				double age = v.phase - (stagger ? 0.25 * i : 0.);
				age -= std::floor(age);
				double next = age + step;
				if (next >= 1. || next < 0.) {
					// Latch the pattern at each boundary. CV cannot cut a burst in half.
					v.play[i] = v.cycle[i]++ % mask == 0;
					double fraction = (next >= 1. ? next-1. : next) / step;
					v.age[i] = std::fabs(step) * fraction;
					v.carrier[i] = r.hz * dt * fraction * (1.f + r.chirp);
					v.decay[i] = r.rate * dt * fraction;
				}
				else {
					v.age[i] += std::fabs(step);
					v.carrier[i] += advance;
					v.decay[i] += r.rate * dt;
				}
				v.carrier[i] -= std::floor(v.carrier[i]);
			}
			samples[FUND][s] = 5.f * fundamental;
			samples[MAIN][s] = 5.f * crossfade(fundamental, std::tanh(2.f * mix), blend);
			v.phase += step;
			v.phase -= std::floor(v.phase);
		}
		for (int i = 0; i < AUDIO_OUTPUTS; ++i) {
			float out = v.history[i].push(samples[i], v.offset, kernel, outputs[i].isConnected() || (i == MAIN && channel == 0 && analyze));
			outputs[i].setVoltage(math::clamp(out, -5.f, 5.f), channel);
		}
		if (channel == 0) record(outputs[MAIN].getVoltage(), args.sampleRate);
		v.offset += oversample;
		if (v.offset == filterLength) v.offset = 0;
		if (update) {
			effective[VOWEL] = inputs[VOWEL_CV].isConnected() ? vowel / 4.f : -1.f;
			effective[MASK] = inputs[MASK_CV].isConnected() ? (mask-1)/7.f : -1.f;
			shownMask = mask;
			readout[0] = hz;
		}
	}
};

// Four formant strips flank the pitch and vowel controls.
constexpr float columnStep = 45.f;
constexpr float centreX = 315.f;
constexpr float groupX[5] = {4, 148, 292, 436, 580};
constexpr float groupWidth = 136.f;
constexpr int group[4] = {0, 1, 3, 4};
constexpr float lcdTop = 26.f, lcdHeight = 50.f;
constexpr float groupTop = 80.f, groupBottom = 298.f;
constexpr float knobY = 118.f;
constexpr float switchLabelY = 144.f, switchY = 151.f;
constexpr float trimY = 190.f, cvJackY = 217.f;
constexpr float mixY = 273.f;
constexpr float outLabelY = 315.f, outY = 339.f;

struct Ripple2Panel : EpPanelArtwork {
	struct Label { float x, y, size; std::string text; int align; };
	enum class Surface { Group, CvStrip, Output };
	struct Box { float x, y, w, h, radius; Surface surface; };

	std::vector<Label> labels;
	std::vector<Box> boxes;

	Ripple2* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		for (const auto& b : boxes) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, b.x, b.y, b.w, b.h, b.radius);
			NVGcolor fill = colors.group;
			if (b.surface == Surface::CvStrip) fill = colors.cvStrip;
			if (b.surface == Surface::Output) fill = colors.outputPlate;
			nvgFillColor(vg, fill);
			nvgFill(vg);
		}
		for (int i = 0; i < 5; ++i) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, groupX[i], lcdTop, groupWidth, lcdHeight, 3);
			nvgFillColor(vg, EP_LCD_BACK);
			nvgFill(vg);
			if (epDarkPanel(module))
				epStrokeLcdBorder(vg, colors);
		}
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);  // the same title size as Hosking
		nvgText(vg, box.size.x / 2.f, 14, "onde formantique", nullptr);
		for (const auto& l : labels) {
			nvgFontSize(vg, l.size);
			nvgTextAlign(vg, l.align | NVG_ALIGN_MIDDLE);
			nvgText(vg, l.x, l.y, l.text.c_str(), nullptr);
		}
	}

	static void formatHz(char* text, size_t size, float hz) {
		float magnitude = std::fabs(hz);
		if (magnitude >= 100000.f) std::snprintf(text, size, "%.0f kHz", hz / 1000.f);
		else if (magnitude >= 10000.f) std::snprintf(text, size, "%.1f kHz", hz / 1000.f);
		else if (magnitude >= 1000.f) std::snprintf(text, size, "%.0f Hz", hz);
		else std::snprintf(text, size, "%.1f Hz", hz);
	}

	// Nearest note and the distance from it, for example "C4 +12 ct".
	static void formatNote(char* text, size_t size, float hz) {
		static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
		float magnitude = std::fabs(hz);
		if (magnitude < 0.4f) {
			std::snprintf(text, size, "---");
			return;
		}
		float semitones = 12.f * std::log2(magnitude / referenceHz);
		int nearest = int(std::round(semitones));
		int cents = int(std::round((semitones - nearest) * 100.f));
		int octave = 4 + int(std::floor(nearest / 12.f));
		std::snprintf(text, size, "%s%d %+d ct", names[((nearest % 12) + 12) % 12], octave, cents);
	}

	// One burst, from its start to the start of the next burst.
	// Each column shows the lowest and the highest level in its time slice, so a
	// fast ripple shows as a solid shape and not as a false slow wave.
	static void drawBurst(NVGcontext* vg, float x, float y, float w, float h,
	                      float cycles, float decay, float chirp, float rise, bool square, bool external, NVGcolor color) {
		const int columns = math::clamp(int(w * 2.f), 2, 512);
		float low[512], high[512];
		float fastest = cycles * (1.f + std::fabs(chirp));
		int steps = math::clamp(int(std::ceil(fastest * 8.f / columns)), 1, 48);
		for (int c = 0; c < columns; ++c) {
			low[c] = 2.f;
			high[c] = -2.f;
			for (int s = 0; s <= steps; ++s) {
				float u = (c + float(s) / steps) / columns;
				float phase = cycles * u * (1.f + chirp * (1.f - u * 0.5f));
				phase -= std::floor(phase);
				float wave = square ? (phase < 0.5f ? 1.f : -1.f) : std::sin(2.f * float(M_PI) * phase);
				float level = (external ? 0.f : wave) * std::exp(-decay * u) * riseGain(u, rise);
				low[c] = std::min(low[c], level);
				high[c] = std::max(high[c], level);
			}
		}
		float middle = y + h * 0.5f;
		float scale = h * 0.5f - 1.f;
		auto columnX = [&](int c) { return x + (c + 0.5f) * w / columns; };
		// Decay envelope, above and below the centre line.
		nvgStrokeColor(vg, external ? color : nvgRGBA(128, 136, 131, 150));
		nvgStrokeWidth(vg, 0.8f);
		for (float side : {-1.f, 1.f}) {
			nvgBeginPath(vg);
			for (int c = 0; c < columns; ++c) {
				float u = (c + 0.5f) / columns;
				float edge = middle + side * scale * std::exp(-decay * u) * riseGain(u, rise);
				if (c == 0) nvgMoveTo(vg, columnX(c), edge);
				else nvgLineTo(vg, columnX(c), edge);
			}
			nvgStroke(vg);
		}
		nvgBeginPath(vg);
		for (int c = 0; c < columns; ++c) {
			float top = middle - high[c] * scale - 0.6f;
			if (c == 0) nvgMoveTo(vg, columnX(c), top);
			else nvgLineTo(vg, columnX(c), top);
		}
		for (int c = columns - 1; c >= 0; --c)
			nvgLineTo(vg, columnX(c), middle - low[c] * scale + 0.6f);
		nvgClosePath(vg);
		nvgFillColor(vg, color);
		nvgFill(vg);
	}

	void drawVowels(NVGcontext* vg, const EpDisplayInk& ink, int count) {
		const int rows = count > 8 ? 8 : std::min(count, 4);
		const bool split = count > 4;
		const bool compact = count > 8;
		const float spacing = split ? 12.f : 27.5f;
		const float step = 34.f / rows;
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int first = 0; first < count; first += rows) {
			float left = groupX[2] + (first ? 68.f : 1.f);
			float start = left + (split ? 13.f : 15.f);
			if (first) {
				nvgBeginPath(vg);
				nvgRect(vg, left-.25f, lcdTop+4, .5f, 42);
				nvgFillColor(vg, nvgRGB(67,78,72));
				nvgFill(vg);
			}
			nvgFontSize(vg, 10.5f);
			for (int i = 0; i < 5; ++i) {
				float x = start + spacing*i;
				nvgFillColor(vg, nvgRGB(195,211,200));
				nvgText(vg, x, lcdTop+7.5f, vowelNames[i], nullptr);
				nvgBeginPath(vg);
				for (float y = 13; y < 46; y += 2.5f)
					nvgRect(vg, x-.25f, lcdTop+y, .5f, 1);
				nvgFillColor(vg, nvgRGB(53,68,61));
				nvgFill(vg);
			}
			nvgFontSize(vg, compact ? 5.f : 8.f);
			for (int ch = first; ch < std::min(first+rows, count); ++ch) {
				float y = lcdTop + 13.25f + (ch-first+.5f)*step;
				nvgBeginPath(vg);
				nvgRect(vg, start, y-.5f, spacing*4, 1);
				nvgFillColor(vg, nvgRGB(52,64,58));
				nvgFill(vg);
				nvgFillColor(vg, epVoiceColor(ink, ch));
				nvgText(vg, left+5, y, string::f("%d", ch+1).c_str(), nullptr);
				float vowel = module->shownVowel[ch].load(std::memory_order_relaxed);
				nvgBeginPath(vg);
				nvgCircle(vg, start+spacing*vowel, y, compact ? 1.75f : 3.25f);
				nvgFill(vg);
			}
		}
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		const auto& ink = epDisplayInk(module);
		nvgFontFaceId(vg, font->handle);
		char text[48];
		for (int i = 0; i < 4; ++i) {
			float left = groupX[group[i]];
			float hz = module ? module->readout[i+1].load() : formants[0][i];
			float cycles = module ? module->burst[i][0].load() : hz * 2 / referenceHz;
			float decay = module ? module->burst[i][1].load() : 920.f * std::pow(0.00025f, defaultRing);
			float chirp = module ? module->burst[i][2].load() : 0.f;
			float rise = 0.5f * (module ? module->params[Ripple2::RISE+i].getValue() : defaultRise);
			bool square = module && module->params[Ripple2::WAVE+i].getValue() > 0.5f;
			nvgFontSize(vg, 9);
			nvgFillColor(vg, ink.dim);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgText(vg, left+7, lcdTop+9, string::f("FORMANT %c", 'A'+i).c_str(), nullptr);
			formatHz(text, sizeof(text), hz);
			nvgFillColor(vg, ink.bright);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgText(vg, left+groupWidth-7, lcdTop+9, hz < 0 ? "EXT" : text, nullptr);
			drawBurst(vg, left+7, lcdTop+17, groupWidth-14, lcdHeight-21,
			          cycles, decay, chirp, rise, square, hz < 0, ink.bright);
		}
		int count = module ? module->shownChannels.load() : 1;
		if (count > 1) {
			drawVowels(vg, ink, count);
			return;
		}
		float hz = module ? module->readout[0].load() : referenceHz / 2;
		float vowel = module ? module->shownVowel[0].load() : 0.f;
		int mask = module ? module->shownMask.load() : 1;
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFontSize(vg, 10);
		nvgFillColor(vg, ink.dim);
		formatNote(text, sizeof(text), hz);
		nvgText(vg, 360, lcdTop+9, string::f("%s   %.1f HZ", text, hz).c_str(), nullptr);
		nvgFontSize(vg, 14);
		nvgFillColor(vg, ink.bright);
		nvgText(vg, 360, lcdTop+25, vowelName(vowel).c_str(), nullptr);
		for (int k = 0; k < 8; ++k) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, 307+14*k, lcdTop+38, 9, 4, 1);
			nvgFillColor(vg, k % mask == 0 ? ink.bright : ink.shade(0.24f));
			nvgFill(vg);
		}
	}
};

struct Ripple2Knob : RoundBlackKnob {
	void draw(const DrawArgs& args) override {
		RoundBlackKnob::draw(args);
		if (!module) return;
		float used = static_cast<Ripple2*>(module)->effective[paramId].load(std::memory_order_relaxed);
		if (used >= 0.f)
			epDrawKnobModulation(args.vg, this, getParamQuantity()->getScaledValue(), used, 2.f);
	}
};

struct Ripple2Widget : EpModuleWidget {
	Ripple2Widget(Ripple2* m) {
		using S = Ripple2;
		using Surface = Ripple2Panel::Surface;
		setModule(m);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Ripple2.svg")));
		auto plate = new Ripple2Panel;
		plate->module = m;
		plate->box.size = box.size;
		addChild(plate);
		addChild(new EpSpectrumView(m, Vec(4, lcdTop), Vec(712, lcdHeight), "MAIN"));
		auto label = [&](float x, float y, const char* name, float size = 9.f) {
			plate->labels.push_back({x, y, size, name, NVG_ALIGN_CENTER});
		};
		auto knob = [&](float x, float y, int id, const char* name) {
			label(x, y-25, name);
			addParam(createParamCentered<Ripple2Knob>(Vec(x,y), m, id));
		};
		auto textSwitch = [&](float x, int param, const char* const* names, int shown) {
			auto button = createParam<EpTextSwitch>(Vec(x - 20, switchY), m, param);
			button->box.size.x = 40;
			button->labels = names;
			button->labelCount = 2;
			button->browserIndex = shown;
			addParam(button);
		};
		auto cvStrip = [&](float x, int depth, int input) {
			plate->boxes.push_back({x-16, trimY-14, 32, cvJackY-trimY+31, 16, Surface::CvStrip});
			if (depth >= 0) addParam(createParamCentered<Trimpot>(Vec(x, trimY), m, depth));
			else label(x, trimY, "VOWEL", 8);
			addInput(createInputCentered<EpInputJack>(Vec(x, cvJackY), m, input));
		};
		static const char* track[] = {"FIXED", "TRACK"};
		static const char* shape[] = {"SINE", "SQR"};
		static const char* fmModes[] = {"EXP", "TZ"};
		static const char* timing[] = {"ALL", "STEP"};
		for (float x : groupX)
			plate->boxes.push_back({x, groupTop, groupWidth, groupBottom-groupTop, 4, Surface::Group});
		for (int i = 0; i < 4; ++i) {
			float x0 = groupX[group[i]] + 23;
			int knobs[] = {S::FREQ+i, S::RING+i, S::CHIRP+i};
			int switches[] = {S::TRACK_FREQ+i, S::TRACK_RING+i, S::WAVE+i};
			int depths[] = {S::FREQ_DEPTH+i, S::RING_DEPTH+i, S::CHIRP_DEPTH+i};
			int cvs[] = {S::FREQ_CV+i, S::RING_CV+i, S::CHIRP_CV+i};
			const char* names[] = {"FREQ", "RING", "CHIRP"};
			for (int k = 0; k < 3; ++k) {
				float x = x0 + k * columnStep;
				knob(x, knobY, knobs[k], names[k]);
				textSwitch(x, switches[k], k == 2 ? shape : track, 0);
				cvStrip(x, depths[k], cvs[k]);
			}
			label(x0 + 0.5f * columnStep, switchLabelY, "TRACKING", 8);
			label(x0 + 2 * columnStep, switchLabelY, "WAVE", 8);
			knob(x0, mixY, S::RISE+i, "RISE");
			knob(x0+columnStep, mixY, S::LEVEL+i, "LEVEL");
			label(x0+2*columnStep, mixY-25, "EXT");
			addInput(createInputCentered<EpInputJack>(Vec(x0+2*columnStep, mixY), m, S::EXT+i));
		}

		knob(centreX, knobY, S::PITCH, "PITCH");
		knob(centreX+columnStep, knobY, S::OCTAVE, "OCTAVE");
		knob(centreX+2*columnStep, knobY, S::VOWEL, "VOWEL");
		label(centreX, switchLabelY, "PITCH FM", 8);
		textSwitch(centreX, S::PITCH_MODE, fmModes, 1);
		cvStrip(centreX, S::PITCH_FM, S::PFM);
		label(centreX+columnStep, switchLabelY, "GLOBAL FM", 8);
		textSwitch(centreX+columnStep, S::GLOBAL_MODE, fmModes, 1);
		cvStrip(centreX+columnStep, S::GLOBAL_FM, S::GFM);
		label(centreX+2*columnStep, switchLabelY, "START", 8);
		textSwitch(centreX+2*columnStep, S::TIMING, timing, 0);
		cvStrip(centreX+2*columnStep, -1, S::VOWEL_CV);
		knob(centreX, mixY, S::BALANCE, "BALANCE");
		knob(centreX+columnStep, mixY, S::BLEND, "BLEND");
		knob(centreX+2*columnStep, mixY, S::MASK, "MASK");

		auto input = [&](float x, int id, const char* name) {
			label(x, outLabelY, name);
			addInput(createInputCentered<EpInputJack>(Vec(x,outY), m, id));
		};
		auto output = [&](float x, int id, std::string name) {
			label(x, outLabelY, name.c_str());
			addOutput(createOutputCentered<EpOutputJack>(Vec(x,outY), m, id));
		};
		input(centreX, S::BAL_CV, "BAL CV");
		input(centreX+columnStep, S::BLEND_CV, "BLEND CV");
		input(centreX+2*columnStep, S::MASK_CV, "MASK CV");
		input(27, S::VOCT, "V/OCT");
		input(72, S::GATE, "GATE");
		input(117, S::RESET, "RESET");
		auto outputPlate = [&](float center, float width) {
			plate->boxes.push_back({center-width/2, outLabelY-9, width, outY-outLabelY+28, 4, Surface::Output});
		};
		outputPlate(216, 126);
		output(171, S::RAW, "A OUT");
		output(216, S::RAW+1, "B OUT");
		output(261, S::MAIN, "MAIN");
		outputPlate(504, 126);
		output(459, S::FUND, "FUND");
		output(504, S::RAW+2, "C OUT");
		output(549, S::RAW+3, "D OUT");
		outputPlate(648, 109);
		output(621, S::PITCH_OUT, "V/OCT OUT");
		output(675, S::GATE_OUT, "GATE OUT");
		epAddScrews(this);
	}
	void appendContextMenu(Menu* menu) override {
		if (auto* m = static_cast<Ripple2*>(module)) {
			menu->addChild(new MenuSeparator);
			m->addAssignmentMenu(menu);
			m->addSpectrumMenu(menu, "MAIN");
			m->addPanelThemeMenu(menu);
			m->addDisplayColorMenu(menu);
		}
	}
};
} // namespace

Model* modelRipple2 = createModel<Ripple2, Ripple2Widget>("OndeFormantique");
