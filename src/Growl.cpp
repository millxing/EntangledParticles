#include "plugin.hpp"
#include "EpUi.hpp"
#include "GrowlCore.hpp"

#include <atomic>

// Growl: distortion with one waveshaper.
// IN -> DRIVE -> TONE -> shaper (AMOUNT, BIAS) -> MIX with IN -> OUT.
// Twelve shaper curves. Click the display to select one.
// Two switches below the knobs: tone compensation (a mirror of the TONE filter after the shaper), and bypass.
// Each knob has a CV input below it. Each channel of a polyphonic cable at IN is one voice.
// The engine is in GrowlCore.hpp. It runs at four times the sample rate of Rack, to decrease aliasing.

static const int GROWL_OVERSAMPLE = 4;
// 16 keeps the highs: the loss is 0.4 dB at 15 kHz (with 8 it is 3 dB). The delay of the module is 16 samples.
static const int GROWL_QUALITY = 16;
static const int GROWL_VOICES = 16;
static const int GROWL_KNOBS = 6;
// TONE frequency of 180 Hz, as a knob position: log(180 / 80) / log(2000 / 80).
static const float GROWL_DEFAULT_FREQ = 0.251930f;
static const float GROWL_DEFAULT_AMOUNT = 0.f;
// The BYPASS switch moves the mix to the clean signal in this time (seconds), so it makes no click.
static const float GROWL_BYPASS_TIME = 0.01f;

// Knob positions (0 to 1, with the CV included) to the settings of the engine.
static growl::Settings growlSettings(int type, const float* used, bool compensate, float compress = 0.f) {
	growl::Settings s;
	s.type = type;
	s.driveDb = growl::DRIVE_MIN_DB + (growl::DRIVE_MAX_DB - growl::DRIVE_MIN_DB) * used[0];
	s.tone = 2.f * used[1] - 1.f;
	s.toneHz = growl::TONE_MIN_HZ * std::pow(growl::TONE_MAX_HZ / growl::TONE_MIN_HZ, used[2]);
	s.amount = used[3];
	s.bias = 2.f * used[4] - 1.f;
	s.mix = used[5];
	s.compensate = compensate;
	s.compress = compress;
	return s;
}

struct Growl : EpDisplayModule {
	enum ParamId {
		// The first six are the knobs. Each one has the CV input with the same number.
		DRIVE_PARAM,
		TONE_PARAM,
		FREQ_PARAM,
		AMOUNT_PARAM,
		BIAS_PARAM,
		MIX_PARAM,
		SHAPER_PARAM,
		BYPASS_PARAM,
		COMP_PARAM,
		COMPRESS_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		DRIVE_INPUT,
		TONE_INPUT,
		FREQ_INPUT,
		AMOUNT_INPUT,
		BIAS_INPUT,
		MIX_INPUT,
		IN_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		OUT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	growl::Voice voices[GROWL_VOICES];
	growl::Frame frames[GROWL_VOICES];
	dsp::Upsampler<GROWL_OVERSAMPLE, GROWL_QUALITY> upsamplers[GROWL_VOICES];
	dsp::Decimator<GROWL_OVERSAMPLE, GROWL_QUALITY> decimators[GROWL_VOICES];
	int voiceCount = 1;
	float wetLevel = 1.f;  // 1 = effect on, 0 = bypass. The BYPASS switch moves it slowly.

	// The values that made `frames`. A frame is calculated again only when one of them changes.
	float frameKnobs[GROWL_VOICES][GROWL_KNOBS];
	int frameType[GROWL_VOICES];
	bool frameCompensate[GROWL_VOICES];
	float frameCompress[GROWL_VOICES];
	float frameRate[GROWL_VOICES];

	// For the display and the marks around the knobs: knob + CV of voice 1 (0 to 1), and if a CV cable is connected.
	float usedKnob[GROWL_KNOBS];
	std::atomic<bool> modulated[GROWL_KNOBS];
	std::atomic<float> compGrDb;

	Growl() {
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(DRIVE_PARAM, growl::DRIVE_MIN_DB, growl::DRIVE_MAX_DB, 0.f, "Drive", " dB");
		configParam(TONE_PARAM, -1.f, 1.f, 0.f, "Tone", "%", 0.f, 100.f);
		configParam(FREQ_PARAM, 0.f, 1.f, GROWL_DEFAULT_FREQ, "Tone frequency", " Hz",
			growl::TONE_MAX_HZ / growl::TONE_MIN_HZ, growl::TONE_MIN_HZ);
		configParam(AMOUNT_PARAM, 0.f, 1.f, GROWL_DEFAULT_AMOUNT, "Amount", "%", 0.f, 100.f);
		configParam(BIAS_PARAM, -1.f, 1.f, 0.f, "Bias", "%", 0.f, 100.f);
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "Dry/wet", "%", 0.f, 100.f);
		std::vector<std::string> names;
		for (int i = 0; i < growl::SHAPER_COUNT; ++i)
			names.push_back(growl::SHAPER_NAMES[i]);
		configSwitch(SHAPER_PARAM, 0.f, growl::SHAPER_COUNT - 1, 0.f, "Shaper", names);
		configSwitch(BYPASS_PARAM, 0.f, 1.f, 0.f, "Bypass", {"Off", "On"});
		getParamQuantity(BYPASS_PARAM)->description = "On: OUT gives the clean signal, the same as MIX at 0 %.";
		// The first version had this setting in the right-click menu, with off as the default. That saved setting is not read.
		configSwitch(COMP_PARAM, 0.f, 1.f, 1.f, "Tone compensation", {"Off", "On"});
		getParamQuantity(COMP_PARAM)->description = "On: a mirror of the TONE filter comes after the curve. TONE and HZ then set which part of the sound gets the distortion. Off: TONE is only an equalizer before the curve.";
		configParam(COMPRESS_PARAM, 0.f, 1.f, 0.f, "Compressor", "%", 0.f, 100.f);
		getParamQuantity(COMPRESS_PARAM)->description = "Post-shaper punch compressor with auto-makeup. 0 % is off.";
		getParamQuantity(DRIVE_PARAM)->description = "Level before the tone filter and the shaper.";
		getParamQuantity(TONE_PARAM)->description = "Above 0 %: more highs and less lows go into the shaper. Below 0 %: the opposite.";
		getParamQuantity(AMOUNT_PARAM)->description = "How much the shaper changes the signal. The effect is different for each curve.";
		getParamQuantity(BIAS_PARAM)->description = "Moves the signal up or down on the curve, so the two halves of the wave get a different shape.";

		static const char* const cvNames[GROWL_KNOBS] = {"Drive", "Tone", "Tone frequency", "Amount", "Bias", "Dry/wet"};
		for (int i = 0; i < GROWL_KNOBS; ++i)
			configInput(i, std::string(cvNames[i]) + " CV (adds to the knob; 10 V = full range)");
		configInput(IN_INPUT, "Audio (5 V is the level where most curves start to clip)");
		configOutput(OUT_OUTPUT, "Audio");
		configBypass(IN_INPUT, OUT_OUTPUT);

		for (int i = 0; i < GROWL_KNOBS; ++i) {
			usedKnob[i] = 0.5f;
			modulated[i] = false;
		}
		usedKnob[FREQ_PARAM] = GROWL_DEFAULT_FREQ;
		usedKnob[AMOUNT_PARAM] = GROWL_DEFAULT_AMOUNT;
		usedKnob[MIX_PARAM] = 1.f;
		compGrDb = 0.f;
		for (int c = 0; c < GROWL_VOICES; ++c)
			resetVoice(c);
	}

	void resetVoice(int c) {
		voices[c].reset(c);
		upsamplers[c].reset();
		decimators[c].reset();
		frameCompress[c] = -1.f;
		frameRate[c] = 0.f;  // the frame is calculated again at the next sample
	}

	void onReset() override {
		EpDisplayModule::onReset();
		wetLevel = 1.f;
		compGrDb = 0.f;
		for (int c = 0; c < GROWL_VOICES; ++c)
			resetVoice(c);
	}

	// Knob position, 0 to 1.
	float knobPosition(int id) {
		ParamQuantity* quantity = paramQuantities[id];
		float low = quantity->getMinValue();
		float high = quantity->getMaxValue();
		return growl::clampValue((params[id].getValue() - low) / (high - low), 0.f, 1.f);
	}

	void process(const ProcessArgs& args) override {
		Input& in = inputs[IN_INPUT];
		int channels = std::max(1, std::min(in.getChannels(), GROWL_VOICES));
		for (int c = channels; c < voiceCount; ++c)
			resetVoice(c);
		voiceCount = channels;

		bool comp = params[COMP_PARAM].getValue() > 0.5f;
		float compress = growl::clampValue(params[COMPRESS_PARAM].getValue(), 0.f, 1.f);
		int type = growl::clampValue((int) std::round(params[SHAPER_PARAM].getValue()), 0, growl::SHAPER_COUNT - 1);
		float rate = args.sampleRate * GROWL_OVERSAMPLE;
		// Bypass: a ramp of 10 ms between the effect and the clean signal.
		float wetTarget = params[BYPASS_PARAM].getValue() > 0.5f ? 0.f : 1.f;
		float wetStep = args.sampleTime / GROWL_BYPASS_TIME;
		wetLevel += growl::clampValue(wetTarget - wetLevel, -wetStep, wetStep);

		float knob[GROWL_KNOBS];
		bool patched[GROWL_KNOBS];
		for (int i = 0; i < GROWL_KNOBS; ++i) {
			knob[i] = knobPosition(i);
			patched[i] = inputs[i].isConnected();
			modulated[i] = patched[i];
		}

		float worstGr = 0.f;
		for (int c = 0; c < channels; ++c) {
			// Knob + CV. 10 V moves the value through the full range of the knob.
			float used[GROWL_KNOBS];
			bool changed = type != frameType[c] || comp != frameCompensate[c] || compress != frameCompress[c] || rate != frameRate[c];
			for (int i = 0; i < GROWL_KNOBS; ++i) {
				used[i] = knob[i];
				if (patched[i])
					used[i] = growl::clampValue(knob[i] + growl::finiteOr(inputs[i].getPolyVoltage(c), 0.f) / 10.f, 0.f, 1.f);
				// The display and the marks around the knob show the MIX value without the bypass.
				if (c == 0)
					usedKnob[i] = used[i];
				if (i == MIX_PARAM)
					used[i] *= wetLevel;
				if (used[i] != frameKnobs[c][i])
					changed = true;
			}
			if (changed) {
				for (int i = 0; i < GROWL_KNOBS; ++i)
					frameKnobs[c][i] = used[i];
				frameType[c] = type;
				frameCompensate[c] = comp;
				frameCompress[c] = compress;
				frameRate[c] = rate;
				frames[c] = growl::Frame(growlSettings(type, used, comp, compress), rate);
			}

			// The dry signal goes through the same oversampling, so the mix has no phase error.
			float buffer[GROWL_OVERSAMPLE];
			upsamplers[c].process(growl::finiteOr(in.getVoltage(c), 0.f) / 5.f, buffer);
			for (int i = 0; i < GROWL_OVERSAMPLE; ++i)
				buffer[i] = voices[c].process(buffer[i], frames[c]);
			outputs[OUT_OUTPUT].setVoltage(5.f * decimators[c].process(buffer), c);
			if (voices[c].compGrDb < worstGr)
				worstGr = voices[c].compGrDb;
		}
		compGrDb.store(worstGr, std::memory_order_relaxed);
		outputs[OUT_OUTPUT].setChannels(channels);
	}

};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

static const float GROWL_COLUMN_X[3] = {22.f, 60.f, 98.f};
static const float GROWL_LABEL_Y[2] = {124.f, 210.f};
static const float GROWL_KNOB_Y[2] = {146.f, 232.f};
static const float GROWL_CV_Y[2] = {180.f, 266.f};
static const float GROWL_BYPASS_Y = 297.f;  // in the middle between the CV jacks and the plate of the audio jacks
static const float GROWL_OUT_LABEL_Y = 325.f;
static const float GROWL_OUT_Y = 346.f;

struct GrowlLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;

		// Plate behind the output. The input is not on the plate (plugin rule: only outputs are).
		epDrawOutputPlate(vg, colors.outputPlate, GROWL_COLUMN_X[2], GROWL_COLUMN_X[2], GROWL_OUT_LABEL_Y);

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "growl", nullptr);  // low: space below the screws
		nvgFontSize(vg, 10);
		static const char* const labels[2][3] = {
			{"DRIVE", "TONE", "HZ"},
			{"AMOUNT", "BIAS", "MIX"},
		};
		for (int row = 0; row < 2; ++row)
			for (int column = 0; column < 3; ++column)
				nvgText(vg, GROWL_COLUMN_X[column], GROWL_LABEL_Y[row], labels[row][column], nullptr);
		nvgText(vg, GROWL_COLUMN_X[0], GROWL_OUT_LABEL_Y, "IN", nullptr);
		nvgText(vg, GROWL_COLUMN_X[1], GROWL_OUT_LABEL_Y, "COMP", nullptr);
		nvgText(vg, GROWL_COLUMN_X[2], GROWL_OUT_LABEL_Y, "OUT", nullptr);
	}
};

// Knob with the modulation marks of the other Entangled Particles modules: while a cable is connected
// to its CV input, a blue arc goes from the knob setting to the value in use (knob + voltage, voice 1).
struct GrowlKnob : EpColorKnob {
	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		Growl* m = dynamic_cast<Growl*>(module);
		ParamQuantity* quantity = getParamQuantity();
		if (m && quantity && paramId >= 0 && paramId < GROWL_KNOBS && m->modulated[paramId])
			epDrawKnobModulation(args.vg, this, m->knobPosition(paramId), math::clamp(m->usedKnob[paramId], 0.f, 1.f), 2.f);
	}
};

// LCD: the curve of the shaper (input from left to right, output from bottom to top) and its name.
// The curve is that of voice 1, with the CV voltages included. Click the display to select a curve.
struct GrowlDisplay : app::ParamWidget {
	static constexpr float INFO_HEIGHT = 16.f;
	static constexpr float INPUT_RANGE = 1.5f;   // the width of the plot is -7.5 V to +7.5 V
	static constexpr float OUTPUT_RANGE = 1.4f;  // the height of the plot is -7 V to +7 V
	static constexpr float TALL_RANGE = 1.75f;   // Diode and Tube go higher than 5 V

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	static void line(NVGcontext* vg, Vec a, Vec b, NVGcolor color, float width) {
		nvgBeginPath(vg);
		nvgMoveTo(vg, a.x, a.y);
		nvgLineTo(vg, b.x, b.y);
		nvgStrokeColor(vg, color);
		nvgStrokeWidth(vg, width);
		nvgStroke(vg);
	}

	void drawContents(NVGcontext* vg) {
		Growl* m = dynamic_cast<Growl*>(module);
		const auto& ink = epDisplayInk(m);
		ParamQuantity* quantity = getParamQuantity();
		int type = quantity ? math::clamp((int) std::round(quantity->getValue()), 0, growl::SHAPER_COUNT - 1) : 0;
		float used[GROWL_KNOBS] = {0.5f, 0.5f, GROWL_DEFAULT_FREQ, GROWL_DEFAULT_AMOUNT, 0.5f, 1.f};
		if (m)
			for (int i = 0; i < GROWL_KNOBS; ++i)
				used[i] = m->usedKnob[i];
		growl::Frame frame(growlSettings(type, used, false), 48000.f);
		bool bypassed = m && m->params[Growl::BYPASS_PARAM].getValue() > 0.5f;
		const growl::Shards* shards = m ? &m->voices[0].shards : nullptr;
		// Noise: the display shows the noise for a 5 V signal.
		float noiseLevel = 1.f;
#ifdef GROWL_PREVIEW_TYPE
		// Build with -DGROWL_PREVIEW_TYPE=8 -DGROWL_PREVIEW_AMOUNT=0.8f to see a curve in a Rack screenshot (no module).
		static growl::Shards previewShards;
		if (!m) {
			type = GROWL_PREVIEW_TYPE;
			used[Growl::AMOUNT_PARAM] = GROWL_PREVIEW_AMOUNT;
			frame = growl::Frame(growlSettings(type, used, false), 48000.f);
			previewShards.seed(1);
			previewShards.advance(0.37f, GROWL_PREVIEW_AMOUNT);
			shards = &previewShards;
			noiseLevel = 1.f;
		}
#endif
		float range = (type == growl::DIODE || type == growl::TUBE) ? TALL_RANGE : OUTPUT_RANGE;
		float noiseDepth = type == growl::NOISE ? frame.gain * growl::NOISE_LEVEL * frame.amount * noiseLevel : 0.f;

		float left = 5.f;
		float right = box.size.x - 5.f;
		float top = 5.f;
		float bottom = box.size.y - INFO_HEIGHT - 5.f;
		float centerX = (left + right) / 2.f;
		float centerY = (top + bottom) / 2.f;
		NVGcolor faint = nvgRGBA(128, 136, 131, 70);
		line(vg, Vec(left, centerY), Vec(right, centerY), faint, 0.6f);
		line(vg, Vec(centerX, top), Vec(centerX, bottom), faint, 0.6f);

		// The curve does not move up or down with BIAS: BIAS moves it left or right. The center line is
		// the input with no signal, and the dot on it is the output with no signal.
		// Two points for each pixel, so the folds of Tri fold and Fractal stay sharp.
		int points = (int) (2.f * (right - left));
		nvgSave(vg);
		nvgIntersectScissor(vg, left - 1.f, top - 1.f, right - left + 2.f, bottom - top + 2.f);
		nvgBeginPath(vg);
		for (int i = 0; i <= points; ++i) {
			float part = (float) i / points;
			float x = INPUT_RANGE * (2.f * part - 1.f);
			float y = growl::curveAt(frame, x, shards);
			// Noise: each point gets its own random offset before the soft clip, as each sample of the sound does.
			if (noiseDepth > 0.f)
				y = growl::softClip(frame.gain * x + frame.offset + noiseDepth * (2.f * random::uniform() - 1.f))
					* (1.f + growl::NOISE_FLUTTER * frame.amount * (2.f * random::uniform() - 1.f));
			float px = left + (right - left) * part;
			float py = centerY - (bottom - top) / 2.f * math::clamp(y / range, -1.2f, 1.2f);
			if (i == 0)
				nvgMoveTo(vg, px, py);
			else
				nvgLineTo(vg, px, py);
		}
		nvgLineJoin(vg, NVG_ROUND);
		// In bypass, the curve is dim.
		nvgStrokeColor(vg, bypassed ? ink.shade(0.4f) : ink.bright);
		nvgStrokeWidth(vg, 1.3f);
		nvgStroke(vg);
		float restY = centerY - (bottom - top) / 2.f * math::clamp(growl::curveAt(frame, 0.f, shards) / range, -1.f, 1.f);
		nvgBeginPath(vg);
		nvgCircle(vg, centerX, restY, 1.8f);
		nvgFillColor(vg, bypassed ? ink.dim : nvgRGB(240, 240, 240));
		nvgFill(vg);
		nvgRestore(vg);

		// Compact hanging GR bar on the right edge of the plot when the compressor is active.
		if (m && m->params[Growl::COMPRESS_PARAM].getValue() > 0.f) {
			float gr = -m->compGrDb.load(std::memory_order_relaxed);
			float barX = box.size.x - 8.5f;
			float barTop = top + 1.f;
			float barMaxH = (bottom - top) - 2.f;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, barX, barTop, 3.5f, barMaxH, 0.8f);
			nvgFillColor(vg, nvgRGBA(128, 136, 131, 45));
			nvgFill(vg);
			float barH = math::clamp(gr / 18.f, 0.f, 1.f) * barMaxH;
			if (barH > 0.3f) {
				nvgBeginPath(vg);
				nvgRoundedRect(vg, barX, barTop, 3.5f, barH, 0.8f);
				nvgFillColor(vg, bypassed ? ink.shade(0.4f) : ink.bright);
				nvgFill(vg);
			}
		}

		// Name of the curve, and a mark that shows that a click opens a list.
		float textY = box.size.y - INFO_HEIGHT / 2.f - 1.f;
		line(vg, Vec(5.f, box.size.y - INFO_HEIGHT - 1.f), Vec(box.size.x - 5.f, box.size.y - INFO_HEIGHT - 1.f), nvgRGB(58, 64, 60), 0.6f);
		nvgBeginPath(vg);
		nvgMoveTo(vg, box.size.x - 14.f, textY - 2.f);
		nvgLineTo(vg, box.size.x - 7.f, textY - 2.f);
		nvgLineTo(vg, box.size.x - 10.5f, textY + 2.5f);
		nvgClosePath(vg);
		nvgFillColor(vg, ink.dim);
		nvgFill(vg);
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		std::string name = string::uppercase(growl::SHAPER_NAMES[type]);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 10);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, bypassed ? ink.dim : ink.bright);
		nvgText(vg, 7.f, textY, name.c_str(), nullptr);
	}

	void selectShaper(int type) {
		ParamQuantity* quantity = getParamQuantity();
		if (!quantity || !module)
			return;
		float oldValue = quantity->getValue();
		quantity->setValue((float) type);
		float newValue = quantity->getValue();
		if (oldValue == newValue)
			return;
		// For Rack's undo.
		history::ParamChange* h = new history::ParamChange;
		h->name = "change shaper";
		h->moduleId = module->id;
		h->paramId = paramId;
		h->oldValue = oldValue;
		h->newValue = newValue;
		APP->history->push(h);
	}

	void onButton(const ButtonEvent& e) override {
		ParamWidget::onButton(e);
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && (e.mods & RACK_MOD_MASK) == 0 && getParamQuantity()) {
			ui::Menu* menu = createMenu();
			menu->addChild(createMenuLabel("Shaper"));
			for (int i = 0; i < growl::SHAPER_COUNT; ++i) {
				menu->addChild(createCheckMenuItem(growl::SHAPER_NAMES[i], "",
					[=]() {
						ParamQuantity* quantity = getParamQuantity();
						return quantity && (int) std::round(quantity->getValue()) == i;
					},
					[=]() { selectShaper(i); }));
			}
		}
	}

	// A double-click must not set the curve back to the first one.
	void onDoubleClick(const DoubleClickEvent& e) override {
		(void) e;
	}
};

// Bypass switch: a small LCD that shows ACTIVE or BYPASS. Click it to change.
static const char* const GROWL_BYPASS_LABELS[2] = {"ACTIVE", "BYPASS"};
struct GrowlBypassSwitch : EpTextSwitch {
	GrowlBypassSwitch() {
		labels = GROWL_BYPASS_LABELS;
		labelCount = 2;
		box.size.x = 52.f;
	}
};

// Tone compensation switch: a small LCD that shows EQ ON or EQ OFF. Click it to change.
static const char* const GROWL_COMP_LABELS[2] = {"EQ OFF", "EQ ON"};
struct GrowlCompSwitch : EpTextSwitch {
	GrowlCompSwitch() {
		labels = GROWL_COMP_LABELS;
		labelCount = 2;
		browserIndex = 1;
		box.size.x = 52.f;
	}
};

constexpr float GrowlDisplay::INFO_HEIGHT;
constexpr float GrowlDisplay::INPUT_RANGE;
constexpr float GrowlDisplay::OUTPUT_RANGE;
constexpr float GrowlDisplay::TALL_RANGE;

struct GrowlWidget : EpModuleWidget {
	GrowlWidget(Growl* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Growl.svg")));

		GrowlLabels* labels = new GrowlLabels;
		labels->box.size = box.size;
		addChild(labels);

		GrowlDisplay* display = createParam<GrowlDisplay>(Vec(8, 40), module, Growl::SHAPER_PARAM);
		display->box.size = Vec(104, 72);
		addParam(display);

		const float* x = GROWL_COLUMN_X;
		for (int row = 0; row < 2; ++row) {
			for (int column = 0; column < 3; ++column) {
				int id = 3 * row + column;
				addParam(createParamCentered<GrowlKnob>(Vec(x[column], GROWL_KNOB_Y[row]), module, id));
				addInput(createInputCentered<EpInputJack>(Vec(x[column], GROWL_CV_Y[row]), module, id));
			}
		}
		// Two small switches: tone compensation on the left (the TONE knobs are above it), bypass on the right.
		addParam(createParamCentered<GrowlCompSwitch>(Vec(31.f, GROWL_BYPASS_Y), module, Growl::COMP_PARAM));
		addParam(createParamCentered<GrowlBypassSwitch>(Vec(box.size.x - 31.f, GROWL_BYPASS_Y), module, Growl::BYPASS_PARAM));
		addInput(createInputCentered<EpInputJack>(Vec(x[0], GROWL_OUT_Y), module, Growl::IN_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x[1], GROWL_OUT_Y), module, Growl::COMPRESS_PARAM));
		addOutput(createOutputCentered<EpOutputJack>(Vec(x[2], GROWL_OUT_Y), module, Growl::OUT_OUTPUT));
		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		if (auto* m = dynamic_cast<Growl*>(module)) {
			menu->addChild(new MenuSeparator);
			m->addPanelThemeMenu(menu);
			m->addDisplayColorMenu(menu);
		}
	}
};

Model* modelGrowl = createModel<Growl, GrowlWidget>("Growl");
