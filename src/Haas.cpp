#include "plugin.hpp"
#include "EpUi.hpp"
#include "HaasCore.hpp"

#include <atomic>

// Haas: the Haas (precedence) effect. A mono input gives a wide stereo pair.
// L = IN. R = IN after a delay of 0 to 50 ms (DELAY knob + CV x depth).
// The engine is in HaasCore.hpp. Each channel of a polyphonic cable at IN is one voice with its own delay.
// Mono IN with a polyphonic CV and a depth above 0 %: each CV channel gets a copy of IN, so the outputs have the
// channels of the CV. Each copy is at 1/N of the level (N = number of copies), so a mixer that adds the channels
// gives the same level as one channel. The copies spread across both sides: channels 1, 3, 5... delay R, and
// channels 2, 4, 6... delay L (R gets the dry copy). So the sound stays in the centre and gets wide, and does not
// move to the left as the plain Haas effect does. The copies partly cancel when they are added, so a level match
// (haas::LevelMatch) raises the copies of each side until the sum of that side has the level of IN.
// At 0 % the CV has no effect at all, also not on the number of channels.

static const int HAAS_VOICES = 16;

struct Haas : EpDisplayModule {
	enum ParamId {
		DELAY_PARAM,
		DEPTH_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_INPUT,
		CV_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		LEFT_OUTPUT,
		RIGHT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	haas::DelayLine lines[HAAS_VOICES];
	float sampleRate = 0.f;
	float smoothing = 0.f;
	float levelCoef = 0.f;
	float gainCoef = 0.f;
	haas::LevelMatch levelMatch;  // only for the copies of a mono input
	int voiceCount = 1;

	// For the display and the marks around the knob: the delay in use of voice 1 (ms), and if a CV cable is connected.
	std::atomic<float> usedMs;
	std::atomic<bool> modulated;

	Haas() {
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(DELAY_PARAM, 0.f, haas::MAX_MS, haas::DEFAULT_MS, "Delay", " ms");
		getParamQuantity(DELAY_PARAM)->description = "Delay of R after L. About 1 to 35 ms gives one wide sound; longer delays start to sound like an echo.";
		// Plugin rule: each CV depth knob is 0 to 100 %, default 0 %.
		configParam(DEPTH_PARAM, 0.f, 1.f, 0.f, "Delay CV depth", "%", 0.f, 100.f);
		getParamQuantity(DEPTH_PARAM)->description = "At 0 %, the CV has no effect. At 100 %, 10 V adds 50 ms (1 V adds 5 ms), and a negative voltage makes the delay shorter.";
		configInput(IN_INPUT, "Audio (mono: with a polyphonic CV and a CV depth above 0 %, each CV channel gets a copy at 1/N of the level)");
		configInput(CV_INPUT, "Delay CV (adds to the knob; 10 V = 50 ms at 100 %)");
		configOutput(LEFT_OUTPUT, "Left (no delay; with copies of a mono input, channels 2, 4, 6... are delayed)");
		configOutput(RIGHT_OUTPUT, "Right (delayed; with copies of a mono input, only channels 1, 3, 5... are delayed)");
		configBypass(IN_INPUT, LEFT_OUTPUT);
		configBypass(IN_INPUT, RIGHT_OUTPUT);
		usedMs = haas::DEFAULT_MS;
		modulated = false;
		setRate(48000.f);
	}

	void setRate(float rate) {
		sampleRate = rate;
		smoothing = haas::smoothingFor(rate);
		levelCoef = haas::smoothingFor(rate, haas::LEVEL_SECONDS);
		gainCoef = haas::smoothingFor(rate, haas::GAIN_SECONDS);
		for (int c = 0; c < HAAS_VOICES; ++c)
			lines[c].resize(haas::MAX_MS * 0.001f * rate);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		setRate(e.sampleRate);
	}

	void onReset() override {
		EpDisplayModule::onReset();
		for (int c = 0; c < HAAS_VOICES; ++c)
			lines[c].reset();
		levelMatch.reset();
	}

	void process(const ProcessArgs& args) override {
		// Rack sends onSampleRateChange first. This is only a safety net (no allocation in a normal run).
		if (args.sampleRate != sampleRate)
			setRate(args.sampleRate);

		Input& in = inputs[IN_INPUT];
		float depth = math::clamp(params[DEPTH_PARAM].getValue(), 0.f, 1.f);
		bool patched = inputs[CV_INPUT].isConnected();
		// Mono (or no) IN with a polyphonic CV and a depth above 0 %: one copy of IN for each CV channel.
		int inChannels = in.getChannels();
		int channels = inChannels > 1 ? inChannels : 1;
		bool copies = inChannels <= 1 && patched && depth > 0.f;
		if (copies)
			channels = std::max(1, inputs[CV_INPUT].getChannels());
		channels = std::min(channels, HAAS_VOICES);
		float gain = copies ? 1.f / channels : 1.f;
		// A voice that stops gets a clear buffer, so it does not play old audio when it starts again.
		for (int c = channels; c < voiceCount; ++c)
			lines[c].reset();
		voiceCount = channels;

		float knobMs = params[DELAY_PARAM].getValue();
		modulated = patched;
		float samplesPerMs = 0.001f * args.sampleRate;

		float left[HAAS_VOICES];
		float right[HAAS_VOICES];
		float sums[2] = {0.f, 0.f};     // L, R
		float squares[2] = {0.f, 0.f};
		for (int c = 0; c < channels; ++c) {
			float ms = patched ? haas::delayMs(knobMs, inputs[CV_INPUT].getPolyVoltage(c), depth) : haas::delayMs(knobMs, 0.f, 0.f);
			if (c == 0)
				usedMs = ms;
			float x = gain * haas::finiteOr(in.getPolyVoltage(c), 0.f);
			float delayed = lines[c].process(x, ms * samplesPerMs, smoothing);
			// Copies of a mono input: channels 2, 4, 6... (c odd) have the delay on L.
			bool delayLeft = copies && (c & 1);
			left[c] = delayLeft ? delayed : x;
			right[c] = delayLeft ? x : delayed;
			sums[0] += left[c];
			sums[1] += right[c];
			squares[0] += left[c] * left[c];
			squares[1] += right[c] * right[c];
		}
		// Copies: one correction for all channels of L, and one for all channels of R, so the sum of each side has the
		// level of IN.
		if (copies)
			levelMatch.process(sums, squares, channels, levelCoef, gainCoef, std::sqrt((float) channels));
		else
			levelMatch.reset();
		for (int c = 0; c < channels; ++c) {
			outputs[LEFT_OUTPUT].setVoltage(levelMatch.gain[0] * left[c], c);
			outputs[RIGHT_OUTPUT].setVoltage(levelMatch.gain[1] * right[c], c);
		}
		outputs[LEFT_OUTPUT].setChannels(channels);
		outputs[RIGHT_OUTPUT].setChannels(channels);
	}
};

// ---------------------------------------------------------------------------
// Panel (4 HP)
// ---------------------------------------------------------------------------

static const float HAAS_CENTER_X = 30.f;
static const float HAAS_SMALL_X[2] = {16.f, 44.f};  // CV depth, CV jack
static const float HAAS_DELAY_LABEL_Y = 76.f;
static const float HAAS_KNOB_Y = 100.f;
static const float HAAS_SMALL_LABEL_Y = 136.f;
static const float HAAS_SMALL_Y = 157.f;
static const float HAAS_IN_LABEL_Y = 196.f;
static const float HAAS_IN_Y = 217.f;
// Two rows of outputs on one plate: L, then R.
static const float HAAS_OUT_LABEL_Y[2] = {266.f, 313.f};
static const float HAAS_OUT_Y[2] = {287.f, 334.f};

struct HaasLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		NVGcontext* vg = args.vg;
		// Plate behind the two outputs (plugin rule: only outputs are on the plate).
		epDrawOutputPlate(vg, colors.outputPlate, HAAS_CENTER_X, HAAS_CENTER_X, HAAS_OUT_LABEL_Y[0], 2.f * EP_PLATE_HEIGHT);

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "haas", nullptr);  // low: space below the screws
		nvgFontSize(vg, 10);
		nvgText(vg, HAAS_CENTER_X, HAAS_DELAY_LABEL_Y, "DELAY", nullptr);
		nvgText(vg, HAAS_SMALL_X[1], HAAS_SMALL_LABEL_Y, "CV", nullptr);
		nvgText(vg, HAAS_CENTER_X, HAAS_IN_LABEL_Y, "IN", nullptr);
		nvgText(vg, HAAS_CENTER_X, HAAS_OUT_LABEL_Y[0], "L", nullptr);
		nvgText(vg, HAAS_CENTER_X, HAAS_OUT_LABEL_Y[1], "R", nullptr);
	}
};

// DELAY knob with the modulation marks of the plugin: while a cable is connected to CV, a blue arc goes
// from the knob setting to the delay in use (voice 1).
struct HaasKnob : EpColorKnob {
	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		Haas* m = dynamic_cast<Haas*>(module);
		if (m && m->modulated) {
			float setting = m->params[Haas::DELAY_PARAM].getValue() / haas::MAX_MS;
			epDrawKnobModulation(args.vg, this, math::clamp(setting, 0.f, 1.f), math::clamp(m->usedMs.load() / haas::MAX_MS, 0.f, 1.f), 2.f);
		}
	}
};

// LCD: the delay in use (knob + CV, voice 1) in ms.
struct HaasDisplay : TransparentWidget {
	Haas* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			std::shared_ptr<window::Font> font = epFont();
			if (font) {
				float ms = module ? module->usedMs.load() : haas::DEFAULT_MS;
				std::string text = string::f("%.1f ms", ms);
				NVGcontext* vg = args.vg;
				nvgFontFaceId(vg, font->handle);
				nvgFontSize(vg, 11);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, epDisplayInk(module).bright);
				nvgText(vg, box.size.x / 2.f, box.size.y / 2.f + 0.5f, text.c_str(), nullptr);
			}
		}
		Widget::drawLayer(args, layer);
	}
};

struct HaasWidget : EpModuleWidget {
	HaasWidget(Haas* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Haas.svg")));

		// The labels and the plate first: else the plate covers the jacks.
		HaasLabels* labels = new HaasLabels;
		labels->box.size = box.size;
		addChild(labels);

		HaasDisplay* display = new HaasDisplay;
		display->module = module;
		display->box.pos = Vec(5.f, 42.f);
		display->box.size = Vec(box.size.x - 10.f, 20.f);
		addChild(display);

		addParam(createParamCentered<HaasKnob>(Vec(HAAS_CENTER_X, HAAS_KNOB_Y), module, Haas::DELAY_PARAM));
		addParam(createParamCentered<Trimpot>(Vec(HAAS_SMALL_X[0], HAAS_SMALL_Y), module, Haas::DEPTH_PARAM));
		addInput(createInputCentered<EpInputJack>(Vec(HAAS_SMALL_X[1], HAAS_SMALL_Y), module, Haas::CV_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(HAAS_CENTER_X, HAAS_IN_Y), module, Haas::IN_INPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(HAAS_CENTER_X, HAAS_OUT_Y[0]), module, Haas::LEFT_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(HAAS_CENTER_X, HAAS_OUT_Y[1]), module, Haas::RIGHT_OUTPUT));
		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		if (auto* m = dynamic_cast<Haas*>(module)) {
			menu->addChild(new MenuSeparator);
			m->addPanelThemeMenu(menu);
			m->addDisplayColorMenu(menu);
		}
	}
};

Model* modelHaas = createModel<Haas, HaasWidget>("Haas");
