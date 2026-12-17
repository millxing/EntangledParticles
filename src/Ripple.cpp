#include "EpUi.hpp"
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

// Default positions of the FREQ and RING knobs of both formants.
static const float RIPPLE_DEFAULT_FREQ = 0.5f;
static const float RIPPLE_DEFAULT_RING = 0.5f;

struct RippleElement {
	float cycles, decay, warp;
	bool square;

	float sample(float age, float step, float& impulse) const {
		// Integrate a linear sweep. Its final frequency is the ratio setting.
		float phase = cycles * age * (1.f + warp * (1.f - age * 0.5f));
		float delta = cycles * step * (1.f + warp * (1.f - age));
		impulse = decayEnvelope.at(decay * age);
		// Fade out ultrasonic carriers before they can fold into the audible band.
		return waveform(phase, delta);
	}

	float waveform(float phase, float delta) const {
		float gain = math::clamp((0.125f - delta) * 64.f, 0.f, 1.f);
		if (gain == 0.f)
			return 0.f;
		phase -= std::floor(phase);
		float wave = square ? fourier::squareWave(phase, delta) : fourier::sin2pi(phase);
		return wave * gain;
	}
};

// Ripple: polyphonic formant oscillator. A sine fundamental and two formants (A and B). A formant
// is a burst of ripples that starts again in each cycle of the fundamental and decays.
//
// The names in the code are older than the names on the panel:
//   panel FORMANT A / B = element    panel FREQ = RATIO      panel RING = DAMP
//   panel CHIRP = WARP               panel WAVE = SHAPE      panel BALANCE = MIX_AB (input BALANCE)
//   panel BLEND = MIX_FUND (input BLEND)                     panel ENV A / B = IMP_A / IMP_B
struct Ripple : EpDisplayModule {
	enum ParamId {
		PITCH, OCTAVE, PITCH_FM, GLOBAL_FM, MIX_AB, MIX_FUND,
		RATIO_A, RATIO_B, DAMP_A, DAMP_B, WARP_A, WARP_B,
		DEPTH_A, DEPTH_B, TRACK_R_A, TRACK_R_B, TRACK_D_A, TRACK_D_B,
		SHAPE_A, SHAPE_B, PITCH_MODE, GLOBAL_MODE,
		// Add new parameters at the end. Rack saves a parameter by its position in this list.
		DAMP_DEPTH_A, DAMP_DEPTH_B, WARP_DEPTH_A, WARP_DEPTH_B, PARAMS
	};
	enum InputId { VOCT, PFM, GFM, BALANCE, BLEND, RATIO_CV, DAMP_CV = RATIO_CV + 2,
	               WARP_CV = DAMP_CV + 2, INPUTS = WARP_CV + 2 };
	enum OutputId { MAIN, FUND, RAW_A, RAW_B, IMP_A, IMP_B, OUTPUTS };

	struct RippleVoice {
		ControlPower ratio[2], damp[2];
		double phase = 0.;
		// Accumulated ripple phase and decay since the last burst boundary.
		double carrier[2]{}, elapsedDecay[2]{};
		bool runningBursts = false;
		int offset = 0;
		OutputHistory history[OUTPUTS];
	};

	RippleVoice voices[PORT_MAX_CHANNELS];
	int activeVoices = 1;
	float kernel[filterLength];
	std::atomic<float> readout[3]{};
	std::atomic<float> effective[PARAMS];
	// Shape of each burst for the display: waves per cycle, decay per cycle, warp.
	std::atomic<float> burst[2][3];
	unsigned displayClock = 0;

	Ripple() {
		dsp::Decimator<oversample, 12> prototype;
		std::reverse_copy(prototype.kernel, prototype.kernel + filterLength, kernel);
		for (auto& value : effective) value.store(-1.f);
		for (auto& value : readout) value.store(0.f);
		for (auto& element : burst)
			for (auto& value : element) value.store(0.f);
		configWithMenus(PARAMS, INPUTS, OUTPUTS, 0);
		configParam(PITCH, -12, 12, 0, "Pitch", " semitones");
		configSwitch(OCTAVE, 0, 7, 4, "Octave", {"Lo", "64 ft", "32 ft", "16 ft", "8 ft", "4 ft", "2 ft", "1 ft"});
		configParam(PITCH_FM, 0, 1, 0, "Pitch FM depth", "%", 0, 100);
		configParam(GLOBAL_FM, 0, 1, 0, "Global FM depth", "%", 0, 100);
		configSwitch(PITCH_MODE, 0, 1, 1, "Pitch FM mode", {"Exponential", "Linear through-zero"});
		configSwitch(GLOBAL_MODE, 0, 1, 1, "Global FM mode", {"Exponential", "Linear through-zero"});
		configParam(MIX_AB, 0, 1, 0.5f, "Balance (formant A to formant B)", "%", 0, 100);
		configParam(MIX_FUND, 0, 1, 0.5f, "Blend (fundamental to formants)", "%", 0, 100);
		configInput(VOCT, "Pitch (1 V/oct)");
		configInput(PFM, "Pitch FM");
		configInput(GFM, "Global FM");
		configInput(BALANCE, "Balance CV");
		configInput(BLEND, "Blend CV");
		for (int i = 0; i < 2; ++i) {
			std::string name = i ? "Formant B " : "Formant A ";
			// Defaults in the middle of the knob (Rob, 2026-12-09). A and B start with the same frequency.
			configParam(RATIO_A+i, 0, 1, RIPPLE_DEFAULT_FREQ, name+"frequency");
			configParam(DAMP_A+i, 0, 1, RIPPLE_DEFAULT_RING, name+"ring (decay length)");
			configParam(WARP_A+i, -1, 1, 0, name+"chirp");
			// Plugin rule: a CV depth knob has the same polarity as its knob, and its default is 0 %.
			// FREQ and RING are unipolar (depth 0 to 100 %). CHIRP is bipolar with 0 in the centre (depth -100 to +100 %).
			configParam(DEPTH_A+i, 0, 1, 0, name+"frequency CV depth", "%", 0, 100);
			configParam(DAMP_DEPTH_A+i, 0, 1, 0, name+"ring CV depth", "%", 0, 100);
			configParam(WARP_DEPTH_A+i, -1, 1, 0, name+"chirp CV depth", "%", 0, 100);
			getParamQuantity(WARP_DEPTH_A+i)->description = "Below 0 %, the CV moves CHIRP in the opposite direction.";
			configSwitch(TRACK_R_A+i, 0, 1, 1, name+"frequency tracking", {"Fixed", "Track pitch"});
			configSwitch(TRACK_D_A+i, 0, 1, 1, name+"ring tracking", {"Fixed", "Track pitch"});
			configSwitch(SHAPE_A+i, 0, 1, 0, name+"wave", {"Sine", "Square"});
			configInput(RATIO_CV+i, name+"frequency CV");
			configInput(DAMP_CV+i, name+"ring CV");
			configInput(WARP_CV+i, name+"chirp CV");
			configOutput(RAW_A+i, name+"output (before the envelope)");
			configOutput(IMP_A+i, name+"envelope");
		}
		configOutput(MAIN, "Main mix");
		configOutput(FUND, "Fundamental sine");
	}

	// Values for params that older patches do not have. Rack then restores the saved values over these.
	void paramsFromJson(json_t* paramsJ) override {
		// Older patches have neither switch.
		params[PITCH_MODE].setValue(0.f);
		params[GLOBAL_MODE].setValue(0.f);
		// Patches made before the ring and chirp depth knobs used full depth, so they sound the same.
		for (int i = 0; i < 2; ++i) {
			params[DAMP_DEPTH_A+i].setValue(1.f);
			params[WARP_DEPTH_A+i].setValue(1.f);
		}
		Module::paramsFromJson(paramsJ);
	}

	float cv(int id, int channel, float range = 10.f) {
		return math::clamp(inputs[id].getPolyVoltage(channel), -range, range) / range;
	}

	void process(const ProcessArgs& args) override {
		int channels = std::max(1, inputs[VOCT].getChannels());
		for (int c = activeVoices; c < channels; ++c)
			voices[c] = RippleVoice{};
		activeVoices = channels;
		for (auto& out : outputs) out.setChannels(channels);
		bool updateDisplay = (displayClock++ & 255) == 0;
		for (int c = 0; c < channels; ++c)
			processVoice(args, c, updateDisplay && c == 0);
	}

	void processVoice(const ProcessArgs& args, int channel, bool updateDisplay) {
		auto& voice = voices[channel];
		double& phase = voice.phase;
		int octave = int(std::round(params[OCTAVE].getValue()));
		float pitch = (octave == 0 ? -8 : octave - 4) + params[PITCH].getValue()/12.f;
		bool pitchTZ = params[PITCH_MODE].getValue() > 0.5f;
		bool globalTZ = params[GLOBAL_MODE].getValue() > 0.5f;
		float pfm = 10.f * cv(PFM, channel) * params[PITCH_FM].getValue();
		float gfm = 10.f * cv(GFM, channel) * params[GLOBAL_FM].getValue();
		pitch += 10.f * cv(VOCT, channel) + (pitchTZ ? 0.f : pfm);
		float base = referenceHz * std::exp2(math::clamp(pitch, -16.f, 16.f));
		float trackedHz = pitchTZ ? base * (1.f + pfm) : base;
		float hz = globalTZ ? trackedHz + std::fabs(trackedHz) * gfm : trackedHz * std::exp2(gfm);
		bool running = (pitchTZ && inputs[PFM].isConnected() && params[PITCH_FM].getValue() > 0.f)
		            || (globalTZ && inputs[GFM].isConnected() && params[GLOBAL_FM].getValue() > 0.f);
		hz = math::clamp(hz, running ? -12000.f : 0.4f, 12000.f);
		float step = hz * args.sampleTime / oversample;
		float noteHz = referenceHz;
		if (updateDisplay) {
			float note = pitch - (pitchTZ ? 0.f : pfm);
			noteHz = math::clamp(referenceHz * std::exp2(math::clamp(note, -16.f, 16.f)), 0.4f, 12000.f);
		}
		auto showCV = [&](int param, int input, float fraction) {
			effective[param].store(inputs[input].isConnected() ? fraction : -1.f, std::memory_order_relaxed);
		};
		RippleElement ripple[2];
		float carrierHz[2], decayRate[2];
		for (int i = 0; i < 2; ++i) {
			float ratio = math::clamp(params[RATIO_A+i].getValue() + cv(RATIO_CV+i, channel)*params[DEPTH_A+i].getValue(), 0.f, 1.f);
			float damp = math::clamp(params[DAMP_A+i].getValue() + cv(DAMP_CV+i, channel)*params[DAMP_DEPTH_A+i].getValue(), 0.f, 1.f);
			bool trackRatio = params[TRACK_R_A+i].getValue() > 0.5f;
			bool trackDecay = params[TRACK_D_A+i].getValue() > 0.5f;
			float ratioHz = trackRatio ? trackedHz : referenceHz;
			float decayHz = trackDecay ? trackedHz : referenceHz;
			float ratioPower = voice.ratio[i].get(480.f, ratio);
			float dampPower = voice.damp[i].get(0.00025f, damp);
			carrierHz[i] = 0.5f * ratioPower * ratioHz;
			decayRate[i] = 460.f * dampPower * std::fabs(decayHz);
			ripple[i].warp = math::clamp(params[WARP_A+i].getValue() + cv(WARP_CV+i, channel)*params[WARP_DEPTH_A+i].getValue(), -1.f, 1.f);
			if (!running || !voice.runningBursts) {
				// Seed a newly engaged FM path from the current cycle. A stopped
				// fundamental still has a finite initial burst age.
				float periodHz = running ? math::clamp(base, 0.4f, 12000.f) : hz;
				ripple[i].cycles = carrierHz[i] / periodHz;
				ripple[i].decay = decayRate[i] / periodHz;
				if (running) {
					double age = phase + 0.5*i;
					age -= std::floor(age);
					double start = ripple[i].cycles * age * (1. + ripple[i].warp * (1. - age*0.5));
					voice.carrier[i] = start - std::floor(start);
					voice.elapsedDecay[i] = ripple[i].decay * age;
				}
			}
			if (updateDisplay) {
				showCV(RATIO_A+i, RATIO_CV+i, ratio);
				showCV(DAMP_A+i, DAMP_CV+i, damp);
				showCV(WARP_A+i, WARP_CV+i, (ripple[i].warp+1.f)*0.5f);
				// The picture uses the note without FM. FM at audio rate would make it a blur.
				float fixed = referenceHz / noteHz;
				burst[i][0].store(0.5f * ratioPower * (trackRatio ? 1.f : fixed), std::memory_order_relaxed);
				burst[i][1].store(460.f * dampPower * (trackDecay ? 1.f : fixed), std::memory_order_relaxed);
				burst[i][2].store(ripple[i].warp, std::memory_order_relaxed);
			}
			ripple[i].square = params[SHAPE_A+i].getValue() > 0.5f;
		}
		voice.runningBursts = running;
		float balance = math::clamp(params[MIX_AB].getValue() + cv(BALANCE, channel, 5), 0.f, 1.f);
		float blend = math::clamp(params[MIX_FUND].getValue() + cv(BLEND, channel, 5), 0.f, 1.f);
		float samples[OUTPUTS][oversample];
		for (int s = 0; s < oversample; ++s) {
			float p = phase;
			float fundamental = fourier::sin2pi(p);
			float elements[2];
			for (int i = 0; i < 2; ++i) {
				float age = p + 0.5f * i;
				age -= std::floor(age);
				float env;
				float raw;
				if (running) {
					// Integrate in time so global FM can stop the fundamental
					// without freezing the current burst or dividing by zero.
					float dt = args.sampleTime / oversample;
					float advance = carrierHz[i] * dt * (1.f + ripple[i].warp * (1.f - age));
					raw = ripple[i].waveform(voice.carrier[i], std::fabs(advance));
					env = decayEnvelope.at(voice.elapsedDecay[i]);
					double nextAge = phase + 0.5*i;
					nextAge -= std::floor(nextAge);
					nextAge += step;
					bool crossed = nextAge >= 1. || nextAge < 0.;
					if (crossed) {
						double remainder = step > 0.f ? nextAge - 1. : nextAge;
						double fraction = remainder / step;
						voice.carrier[i] = carrierHz[i] * dt * fraction * (step > 0.f ? 1.f + ripple[i].warp : 1.f);
						voice.elapsedDecay[i] = decayRate[i] * dt * fraction;
					}
					else {
						voice.carrier[i] += advance;
						voice.elapsedDecay[i] += decayRate[i] * dt;
					}
					voice.carrier[i] -= std::floor(voice.carrier[i]);
				}
				else {
					raw = ripple[i].sample(age, step, env);
				}
				samples[RAW_A+i][s] = 5.f * raw;
				samples[IMP_A+i][s] = 8.f * env;
				elements[i] = raw * env;
			}
			float saturated = fundamental * (1.15f - 0.15f * fundamental * fundamental);
			samples[FUND][s] = 5.f * fundamental;
			samples[MAIN][s] = 5.f * crossfade(saturated, crossfade(elements[0], elements[1], balance), blend);
			phase += step;
			phase -= std::floor(phase);
		}
		for (int i = 0; i < OUTPUTS; ++i) {
			float v = voice.history[i].push(samples[i], voice.offset, kernel, outputs[i].isConnected());
			outputs[i].setVoltage(math::clamp(v, i >= IMP_A ? 0.f : -5.f, i >= IMP_A ? 8.f : 5.f), channel);
		}
		voice.offset += oversample;
		if (voice.offset == filterLength) voice.offset = 0;
		if (updateDisplay) {
			showCV(MIX_AB, BALANCE, balance);
			showCV(MIX_FUND, BLEND, blend);
			readout[0].store(hz, std::memory_order_relaxed);
			for (int i = 0; i < 2; ++i)
				readout[i+1].store(std::fabs(carrierHz[i]), std::memory_order_relaxed);
		}
	}
};

// Panel layout in pixels. The panel is 26 HP (390 px) wide.
// Each element has three columns. The centre has two.
constexpr float columnStep = 44.f;
constexpr float elementX[2] = {27.f, 275.f};   // first column of A, first column of B
constexpr float centreX = 173.f;               // first column of the centre
constexpr float groupX[3] = {5.f, 145.f, 253.f};
constexpr float groupWidth[3] = {132.f, 100.f, 132.f};
// The displays start 4 px lower and are 2 px shorter than in the first version, to give space to the title.
constexpr float lcdTop = 26.f, lcdHeight = 50.f;
constexpr float groupTop = 80.f, groupBottom = 247.f;
constexpr float headerY = 89.f, knobLabelY = 100.f, knobY = 127.f;
constexpr float switchLabelY = 154.f, switchY = 161.f;
constexpr float trimY = 199.f, cvJackY = 224.f;
// The mix labels are at the sides of the mix row, so the mix row and the bottom row are higher.
// This keeps the bottom row out of the screw area.
constexpr float mixY = 274.f;
constexpr float outLabelY = 315.f, outY = 339.f;

struct RipplePanel : EpPanelArtwork {
	struct Label { float x, y, size; std::string text; int align; };
	enum class Surface { Group, CvStrip, Output };
	struct Box { float x, y, w, h, radius; Surface surface; };
	struct Line { float x0, x1, y; };
	std::vector<Label> labels;
	std::vector<Box> boxes;
	std::vector<Line> lines;
	Ripple* module = nullptr;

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
		for (int i = 0; i < 3; ++i) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, groupX[i], lcdTop, groupWidth[i], lcdHeight, 3);
			nvgFillColor(vg, EP_LCD_BACK);
			nvgFill(vg);
			if (epDarkPanel(module))
				epStrokeLcdBorder(vg, colors);
		}
		nvgStrokeColor(vg, nvgRGB(120, 120, 120));
		nvgStrokeWidth(vg, 1.f);
		for (const auto& l : lines) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, l.x0, l.y);
			nvgLineTo(vg, l.x1, l.y);
			nvgStroke(vg);
		}
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);  // the same title size as Hosking
		nvgText(vg, box.size.x / 2.f, 14, "ripple", nullptr);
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
	                      float cycles, float decay, float warp, bool square, NVGcolor color) {
		const int columns = math::clamp(int(w * 2.f), 2, 512);
		float low[512], high[512];
		float fastest = cycles * (1.f + std::fabs(warp));
		int steps = math::clamp(int(std::ceil(fastest * 8.f / columns)), 1, 48);
		for (int c = 0; c < columns; ++c) {
			low[c] = 2.f;
			high[c] = -2.f;
			for (int s = 0; s <= steps; ++s) {
				float u = (c + float(s) / steps) / columns;
				float phase = cycles * u * (1.f + warp * (1.f - u * 0.5f));
				phase -= std::floor(phase);
				float wave = square ? (phase < 0.5f ? 1.f : -1.f) : std::sin(2.f * float(M_PI) * phase);
				float level = wave * std::exp(-decay * u);
				low[c] = std::min(low[c], level);
				high[c] = std::max(high[c], level);
			}
		}
		float middle = y + h * 0.5f;
		float scale = h * 0.5f - 1.f;
		auto columnX = [&](int c) { return x + (c + 0.5f) * w / columns; };
		// Decay envelope, above and below the centre line.
		nvgStrokeColor(vg, nvgRGBA(128, 136, 131, 150));
		nvgStrokeWidth(vg, 0.8f);
		for (float side : {-1.f, 1.f}) {
			nvgBeginPath(vg);
			for (int c = 0; c < columns; ++c) {
				float edge = middle + side * scale * std::exp(-decay * (c + 0.5f) / columns);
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

	void drawLayer(const DrawArgs& args, int layer) override {
		auto font = epFont();
		if (layer != 1 || !font) return;
		auto vg = args.vg;
		const auto& ink = epDisplayInk(module);
		// In the module browser there is no module: show the default settings.
		float hz[3] = {referenceHz, 0.f, 0.f};
		float shape[2][3];
		bool square[2] = {false, false};
		for (int i = 0; i < 2; ++i) {
			if (module) {
				hz[i+1] = module->readout[i+1].load(std::memory_order_relaxed);
				for (int k = 0; k < 3; ++k)
					shape[i][k] = module->burst[i][k].load(std::memory_order_relaxed);
				square[i] = module->params[Ripple::SHAPE_A+i].getValue() > 0.5f;
			}
			else {
				shape[i][0] = 0.5f * std::pow(480.f, RIPPLE_DEFAULT_FREQ);
				shape[i][1] = 460.f * std::pow(0.00025f, RIPPLE_DEFAULT_RING);
				shape[i][2] = 0.f;
				hz[i+1] = shape[i][0] * referenceHz;
			}
		}
		if (module) hz[0] = module->readout[0].load(std::memory_order_relaxed);
		nvgFontFaceId(vg, font->handle);
		char text[32];
		// Formant displays: ripple frequency and the shape of one burst.
		for (int i = 0; i < 2; ++i) {
			float left = groupX[i ? 2 : 0], width = groupWidth[i ? 2 : 0];
			nvgFontSize(vg, 8);
			nvgFillColor(vg, ink.dim);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgText(vg, left + 7, lcdTop + 9, i ? "FORMANT B" : "FORMANT A", nullptr);
			formatHz(text, sizeof(text), hz[i+1]);
			nvgFontSize(vg, 9);
			nvgFillColor(vg, ink.bright);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgText(vg, left + width - 7, lcdTop + 9, text, nullptr);
			drawBurst(vg, left + 7, lcdTop + 17, width - 14, lcdHeight - 21,
			          shape[i][0], shape[i][1], shape[i][2], square[i], ink.bright);
		}
		// Centre display: fundamental frequency and nearest note.
		float centre = groupX[1] + groupWidth[1] * 0.5f;
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFontSize(vg, 8);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, centre, lcdTop + 9, "FUNDAMENTAL", nullptr);
		formatHz(text, sizeof(text), hz[0]);
		nvgFontSize(vg, 13);
		nvgFillColor(vg, ink.bright);
		nvgText(vg, centre, lcdTop + 25, text, nullptr);
		formatNote(text, sizeof(text), hz[0]);
		nvgFontSize(vg, 10);
		nvgText(vg, centre, lcdTop + 40, text, nullptr);
	}
};

struct RippleModKnob : RoundBlackKnob {
	void draw(const DrawArgs& args) override {
		RoundBlackKnob::draw(args);
		auto* oscillator = static_cast<Ripple*>(module);
		if (!oscillator) return;
		float used = oscillator->effective[paramId].load(std::memory_order_relaxed);
		if (used >= 0.f)
			epDrawKnobModulation(args.vg, this, getParamQuantity()->getScaledValue(), used, 2.f);
	}
};

struct RippleWidget : EpModuleWidget {
	RippleWidget(Ripple* m) {
		using S = Ripple;
		setModule(m);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Ripple.svg")));
		auto plate = new RipplePanel;
		plate->module = m;
		plate->box.size = box.size;
		addChild(plate);
		auto label = [&](float x, float y, const char* name, float size = 9.f, int align = NVG_ALIGN_CENTER) {
			plate->labels.push_back({x, y, size, name, align});
		};
		auto shade = [&](float x, float y, float w, float h, float radius, RipplePanel::Surface surface) {
			plate->boxes.push_back({x, y, w, h, radius, surface});
		};
		auto textSwitch = [&](float x, int param, const char* const* names, int shown) {
			auto button = createParam<EpTextSwitch>(Vec(x - 20, switchY), m, param);
			button->box.size.x = 40;
			button->labels = names;
			button->labelCount = 2;
			button->browserIndex = shown;
			addParam(button);
		};
		// A trimmer and the CV jack that it scales, together in one light shape.
		// It is light, not dark: the dark shade is only for the plates of the outputs (plugin rule).
		auto cvStrip = [&](float x, int depth, int input) {
			shade(x - 16, trimY - 14, 32, cvJackY - trimY + 31, 16, RipplePanel::Surface::CvStrip);
			addParam(createParamCentered<Trimpot>(Vec(x, trimY), m, depth));
			addInput(createInputCentered<EpInputJack>(Vec(x, cvJackY), m, input));
		};
		static const char* track[] = {"FIXED", "TRACK"};
		static const char* shape[] = {"SINE", "SQR"};
		static const char* fmModes[] = {"EXP", "TZ"};
		for (int i = 0; i < 3; ++i)
			shade(groupX[i], groupTop, groupWidth[i], groupBottom - groupTop, 4, RipplePanel::Surface::Group);

		for (int i = 0; i < 2; ++i) {
			float x0 = elementX[i];
			label(x0 + columnStep, headerY, i ? "FORMANT B" : "FORMANT A");
			int knobs[] = {S::RATIO_A+i, S::DAMP_A+i, S::WARP_A+i};
			int switches[] = {S::TRACK_R_A+i, S::TRACK_D_A+i, S::SHAPE_A+i};
			int depths[] = {S::DEPTH_A+i, S::DAMP_DEPTH_A+i, S::WARP_DEPTH_A+i};
			int cvs[] = {S::RATIO_CV+i, S::DAMP_CV+i, S::WARP_CV+i};
			const char* names[] = {"FREQ", "RING", "CHIRP"};
			for (int k = 0; k < 3; ++k) {
				float x = x0 + k * columnStep;
				label(x, knobLabelY, names[k]);
				addParam(createParamCentered<RippleModKnob>(Vec(x, knobY), m, knobs[k]));
				textSwitch(x, switches[k], k == 2 ? shape : track, k == 2 ? 0 : 1);
				cvStrip(x, depths[k], cvs[k]);
			}
			label(x0 + 0.5f * columnStep, switchLabelY, "TRACKING", 8);
			label(x0 + 2 * columnStep, switchLabelY, "WAVE", 8);
		}

		label(centreX + 0.5f * columnStep, headerY, "FUNDAMENTAL");
		label(centreX, knobLabelY, "PITCH");
		addParam(createParamCentered<RoundLargeBlackKnob>(Vec(centreX, knobY), m, S::PITCH));
		label(centreX + columnStep, knobLabelY, "OCTAVE");
		addParam(createParamCentered<RoundBlackKnob>(Vec(centreX + columnStep, knobY), m, S::OCTAVE));
		label(centreX, switchLabelY, "PITCH FM", 8);
		textSwitch(centreX, S::PITCH_MODE, fmModes, 1);
		cvStrip(centreX, S::PITCH_FM, S::PFM);
		label(centreX + columnStep, switchLabelY, "GLOBAL FM", 8);
		textSwitch(centreX + columnStep, S::GLOBAL_MODE, fmModes, 1);
		cvStrip(centreX + columnStep, S::GLOBAL_FM, S::GFM);

		// Mix row. A line connects each CV jack to the knob that it moves.
		float mixKnobX[] = {centreX, centreX + columnStep};
		float mixJackX[] = {elementX[0] + 2 * columnStep, elementX[1]};
		// Each label is at the outer side of its CV jack: name, and "CV" below it.
		const float labelGap = 10.f;
		label(mixJackX[0] - 13 - labelGap, mixY - 5, "BALANCE", 9, NVG_ALIGN_RIGHT);
		label(mixJackX[0] - 13 - labelGap, mixY + 7, "CV", 8, NVG_ALIGN_RIGHT);
		label(mixJackX[1] + 13 + labelGap, mixY - 5, "BLEND", 9, NVG_ALIGN_LEFT);
		label(mixJackX[1] + 13 + labelGap, mixY + 7, "CV", 8, NVG_ALIGN_LEFT);
		addParam(createParamCentered<RippleModKnob>(Vec(mixKnobX[0], mixY), m, S::MIX_AB));
		addParam(createParamCentered<RippleModKnob>(Vec(mixKnobX[1], mixY), m, S::MIX_FUND));
		for (int i = 0; i < 2; ++i) {
			addInput(createInputCentered<EpInputJack>(Vec(mixJackX[i], mixY), m, i ? S::BLEND : S::BALANCE));
		}
		plate->lines.push_back({mixJackX[0] + 15, mixKnobX[0] - 19, mixY});
		plate->lines.push_back({mixKnobX[1] + 19, mixJackX[1] - 15, mixY});

		// Bottom row: pitch input at the left, then the outputs on dark boxes.
		// The A outputs are below formant A and the B outputs are below formant B.
		label(elementX[0], outLabelY, "V/OCT");
		addInput(createInputCentered<EpInputJack>(Vec(elementX[0], outY), m, S::VOCT));
		struct Out { int id; float x; const char* name; };
		const Out outs[] = {
			{S::RAW_A, elementX[0] + columnStep, "A OUT"}, {S::IMP_A, elementX[0] + 2 * columnStep, "ENV A"},
			{S::MAIN, centreX + 0.5f * columnStep, "MAIN"},
			{S::RAW_B, elementX[1], "B OUT"}, {S::IMP_B, elementX[1] + columnStep, "ENV B"},
			{S::FUND, elementX[1] + 2 * columnStep, "FUND"},
		};
		float boxTop = outLabelY - 9, boxHeight = outY + 19 - boxTop;
		shade(outs[0].x - 18, boxTop, columnStep + 36, boxHeight, 4, RipplePanel::Surface::Output);
		shade(outs[2].x - 18, boxTop, 36, boxHeight, 4, RipplePanel::Surface::Output);
		shade(outs[3].x - 18, boxTop, columnStep + 36, boxHeight, 4, RipplePanel::Surface::Output);
		shade(outs[5].x - 18, boxTop, 36, boxHeight, 4, RipplePanel::Surface::Output);
		for (const auto& out : outs) {
			label(out.x, outLabelY, out.name);
			addOutput(createOutputCentered<EpOutputJack>(Vec(out.x, outY), m, out.id));
		}

		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		if (auto* m = dynamic_cast<Ripple*>(module)) {
			menu->addChild(new MenuSeparator);
			m->addPanelThemeMenu(menu);
			m->addDisplayColorMenu(menu);
		}
	}
};
} // namespace

Model* modelRipple = createModel<Ripple, RippleWidget>("Ripple");
