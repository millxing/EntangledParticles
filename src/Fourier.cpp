#include "plugin.hpp"
#include "EpUi.hpp"
#include "FourierCore.hpp"

#include <atomic>

// Fourier: additive oscillator. Up to 512 sine partials in each of 1 to 5 voices.
// PARTIALS, TILT, and STRETCH set the spectrum, NOTCHES, SKEW, and RES put a comb on it,
// and SPLIT and MULT divide the partials between the outputs OUT A and OUT B.
//
// The names in the code are older than the names on the panel:
//   panel STRETCH = TENSION    panel NOTCHES = DENSITY    panel SKEW = WARP      panel RES = PEAKING
//   panel SPLIT = BANK         panel MULT = FACTOR        panel DETUNE = SPREAD  panel UNISON = VOICES
//   panel OUT A = ODD          panel OUT B = EVEN
// The engine is in FourierCore.hpp.

struct Fourier : EpDisplayModule {
	enum ParamId {
		COARSE_PARAM,
		FINE_PARAM,
		SPREAD_PARAM,
		PARTIALS_PARAM,
		TILT_PARAM,
		TENSION_PARAM,
		DENSITY_PARAM,
		WARP_PARAM,
		PEAKING_PARAM,
		BANK_PARAM,
		FACTOR_PARAM,
		EXP_FM_PARAM,
		LIN_FM_PARAM,
		DENSITY_CV_PARAM,
		WARP_CV_PARAM,
		VOICES_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		PITCH_INPUT,
		EXP_FM_INPUT,
		LIN_FM_INPUT,
		CHORD_INPUT,
		SYNC_INPUT,
		SPREAD_INPUT,
		PARTIALS_INPUT,
		TILT_INPUT,
		TENSION_INPUT,
		BANK_INPUT,
		FACTOR_INPUT,
		DENSITY_INPUT,
		WARP_INPUT,
		PEAKING_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		ODD_OUTPUT,
		EVEN_OUTPUT,
		FUND_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// Settings of the right-click menu (and of the UNISON switch).
	std::atomic<int> voiceMode{0};          // 0, 1, 2 = 1, 3, 5 voices (when CHORD has no cable)
	std::atomic<bool> fundSquare{false};    // FUND output: square wave (true) or sine (false)
	std::atomic<bool> resyncRequest{false}; // set by the menu, done by the audio thread

	fourier::Engine engine;
	fourier::HighPass linHighPass;
	dsp::SchmittTrigger syncTrigger;
	dsp::BooleanTrigger buttonTrigger;
	int counter = 0;

	// Values of the block in use.
	int voices = 1;
	float voiceRatio[fourier::MAX_VOICES] = {1.f, 1.f, 1.f, 1.f, 1.f};
	float basePitch = 0.f;  // COARSE + FINE, in octaves from C4
	float expDepth = 0.f;
	float linDepth = 0.f;

	// For the display and the marks around the knobs (written by the audio thread, read by the panel).
	float shownHz = fourier::C4;
	float shownPartials = 512.f;
	int shownVoices = 1;
	int shownBank = 0;
	int shownFactor = 0;
	float shownTension = 0.f;
	float used[PARAMS_LEN] = {};             // knob + CV, as a fraction of the knob travel
	std::atomic<bool> modulated[PARAMS_LEN];

	// MULT as 1:8 .. 1:2, x1, x2 .. x8.
	struct FactorQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int step = module ? (int) std::round(module->params[paramId].getValue()) : 0;
			if (step < 0)
				return string::f("1:%d", 1 - step);
			return string::f("x%d", step + 1);
		}
	};
	// SPLIT with a sign: -3, 0, +3.
	struct BankQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int length = module ? (int) std::round(module->params[paramId].getValue()) : 0;
			return length > 0 ? string::f("+%d", length) : string::f("%d", length);
		}
	};
	// Number of partials (shown with one decimal below 10, so the fade of the last partial can be seen).
	struct PartialsQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float n = fourier::partialsFromKnob(module ? module->params[paramId].getValue() : 1.f);
			return n < 10.f ? string::f("%.1f", n) : string::f("%.0f", n);
		}
	};

	Fourier() {
		menuChoice("Unison voices (when CHORD has no cable)", voiceMode, {"1", "3", "5"});
		menuChoice("FUND output", fundSquare, {"Sine", "Square"});
		menuCommand("Resync phases", {"Resync"}, [this](ModuleWidget*, int) { resyncRequest = true; });
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < PARAMS_LEN; ++i)
			modulated[i] = false;

		configParam(COARSE_PARAM, -5.f, 5.f, 0.f, "Coarse frequency", " Hz", 2.f, fourier::C4);
		configParam(FINE_PARAM, -1.f, 1.f, 0.f, "Fine frequency", " cents", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.f, "Detune of the unison voices", "%", 0.f, 100.f);
		configParam<PartialsQuantity>(PARTIALS_PARAM, 0.f, 1.f, 1.f, "Partials");
		configParam(TILT_PARAM, 0.f, 1.f, 0.5f, "Tilt of the spectrum", "%", 0.f, 200.f, -100.f);
		configParam(TENSION_PARAM, -1.f, 1.f, 0.f, "Stretch", "%", 0.f, 100.f);
		configParam(DENSITY_PARAM, 0.f, 1.f, 0.f, "Comb notches", " notches", 0.f, 256.f);
		configParam(WARP_PARAM, 0.f, 1.f, 0.f, "Comb skew", "%", 0.f, 100.f);
		configParam(PEAKING_PARAM, 0.f, 1.f, 0.5f, "Comb resonance", "%", 0.f, 100.f);
		configParam<BankQuantity>(BANK_PARAM, -8.f, 8.f, 0.f, "Split");
		configParam<FactorQuantity>(FACTOR_PARAM, -7.f, 7.f, 0.f, "Multiplier");
		configParam(EXP_FM_PARAM, 0.f, 1.f, 0.f, "Exponential FM depth", "%", 0.f, 100.f);
		configParam(LIN_FM_PARAM, 0.f, 1.f, 0.f, "Linear (through-zero) FM depth", "%", 0.f, 100.f);
		// Plugin rule: each CV depth knob is 0 to 100 %, default 0 %.
		configParam(DENSITY_CV_PARAM, 0.f, 1.f, 0.f, "Notches CV depth", "%", 0.f, 100.f);
		configParam(WARP_CV_PARAM, 0.f, 1.f, 0.f, "Skew CV depth", "%", 0.f, 100.f);
		configButton(VOICES_PARAM, "Unison voices (1, 3, 5) and phase resync");
		getParamQuantity(BANK_PARAM)->snapEnabled = true;
		getParamQuantity(FACTOR_PARAM)->snapEnabled = true;
		getParamQuantity(TILT_PARAM)->description = "-100% = dull (nearly a sine), 0% = sawtooth, +100% = flat spectrum.";
		getParamQuantity(TENSION_PARAM)->description = "0% = harmonic. Above: partials spread apart (metallic). Below: partials crowd together (noisy cluster).";
		getParamQuantity(BANK_PARAM)->description = "0 = both outputs have all partials. Else: groups of this many partials go to OUT B and OUT A in turn. The sign selects the output that MULT changes (+ = OUT B, - = OUT A).";
		getParamQuantity(FACTOR_PARAM)->description = "Multiplies the frequencies of the partials (not the fundamental) of one output. The sign of SPLIT selects the output.";

		configInput(PITCH_INPUT, "Pitch (1 V/oct)");
		configInput(EXP_FM_INPUT, "Exponential FM");
		configInput(LIN_FM_INPUT, "Linear through-zero FM (AC-coupled)");
		configInput(CHORD_INPUT, "Chord (polyphonic, 1 to 5 channels: semitone offset of each voice, 1 V/oct)");
		configInput(SYNC_INPUT, "Phase resync trigger");
		configInput(SPREAD_INPUT, "Detune CV");
		configInput(PARTIALS_INPUT, "Partials CV");
		configInput(TILT_INPUT, "Tilt CV");
		configInput(TENSION_INPUT, "Stretch CV");
		configInput(BANK_INPUT, "Split CV");
		configInput(FACTOR_INPUT, "Multiplier CV");
		configInput(DENSITY_INPUT, "Notches CV");
		configInput(WARP_INPUT, "Skew CV");
		configInput(PEAKING_INPUT, "Resonance CV");
		configOutput(ODD_OUTPUT, "Output A");
		configOutput(EVEN_OUTPUT, "Output B");
		configOutput(FUND_OUTPUT, "Fundamental");
	}

	void onReset() override {
		EpDisplayModule::onReset();
		voiceMode = 0;
		fundSquare = false;
		engine.reset();
		counter = 0;
	}

	// Knob plus CV. The CV is in volts; `perVolt` is the change of the knob value for 1 V.
	// Also keeps the value for the marks around the knob.
	float knobPlusCv(int param, int input, float perVolt, float lo, float hi) {
		float knob = params[param].getValue();
		bool patched = inputs[input].isConnected();
		float value = knob;
		if (patched) {
			float volts = inputs[input].getVoltage();
			if (std::isfinite(volts))
				value += volts * perVolt;
		}
		value = math::clamp(value, lo, hi);
		modulated[param] = patched;
		used[param] = (value - lo) / (hi - lo);
		return value;
	}

	// Called every BLOCK samples: reads the knobs and the CVs, and gives the spectrum to the engine.
	void updateBlock(float sampleRate) {
		fourier::Controls c;
		c.partials = fourier::partialsFromKnob(knobPlusCv(PARTIALS_PARAM, PARTIALS_INPUT, 0.1f, 0.f, 1.f));
		c.tilt = fourier::tiltFromKnob(knobPlusCv(TILT_PARAM, TILT_INPUT, 0.1f, 0.f, 1.f));
		c.tension = fourier::tensionFromKnob(knobPlusCv(TENSION_PARAM, TENSION_INPUT, 0.2f, -1.f, 1.f));
		c.density = 256.f * knobPlusCv(DENSITY_PARAM, DENSITY_INPUT, 0.1f * params[DENSITY_CV_PARAM].getValue(), 0.f, 1.f);
		c.warp = knobPlusCv(WARP_PARAM, WARP_INPUT, 0.1f * params[WARP_CV_PARAM].getValue(), 0.f, 1.f);
		c.peaking = knobPlusCv(PEAKING_PARAM, PEAKING_INPUT, 0.1f, 0.f, 1.f);
		c.bankLength = (int) std::round(knobPlusCv(BANK_PARAM, BANK_INPUT, 1.6f, -8.f, 8.f));
		c.factor = (int) std::round(knobPlusCv(FACTOR_PARAM, FACTOR_INPUT, 1.4f, -7.f, 7.f));
		float detune = fourier::detuneFromSpread(knobPlusCv(SPREAD_PARAM, SPREAD_INPUT, 0.1f, 0.f, 1.f));

		// Voices: the channels of CHORD, else the UNISON switch. Each CHORD channel sets one voice,
		// in semitones (1 V/oct, rounded to the nearest semitone).
		Input& chord = inputs[CHORD_INPUT];
		static const int MODE_VOICES[3] = {1, 3, 5};
		voices = chord.isConnected() ? math::clamp(chord.getChannels(), 1, fourier::MAX_VOICES)
		                             : MODE_VOICES[math::clamp(voiceMode.load(), 0, 2)];
		bool chordDifferent = false;
		float rootSemis = 0.f;
		for (int v = 0; v < voices; ++v) {
			float semis = 0.f;
			if (chord.isConnected()) {
				float volts = chord.getVoltage(v);
				semis = std::round(12.f * math::clamp(std::isfinite(volts) ? volts : 0.f, -5.f, 10.f));
				if (v == 0)
					rootSemis = semis;
				else if (semis != rootSemis)
					chordDifferent = true;
			}
			voiceRatio[v] = std::exp2((semis + fourier::voiceDetune(v, voices, detune)) / 12.f);
		}
		// Voices with the same frequency add in phase; detuned voices add as noise does (sqrt).
		float spreadWeight = chordDifferent ? 1.f : math::clamp(detune / 0.05f, 0.f, 1.f);
		float voiceNorm = std::pow((float) voices, -(1.f - 0.5f * spreadWeight));

		basePitch = params[COARSE_PARAM].getValue() + params[FINE_PARAM].getValue() / 12.f;
		expDepth = inputs[EXP_FM_INPUT].isConnected() ? params[EXP_FM_PARAM].getValue() : 0.f;
		linDepth = inputs[LIN_FM_INPUT].isConnected() ? params[LIN_FM_PARAM].getValue() : 0.f;

		float hz = rootHz();
		float rootInc = hz * voiceRatio[0] / sampleRate;
		// Partials above 21 kHz are not calculated. With FM, the frequency can change much in a block,
		// so then all partials are calculated (the engine removes the ones that are too high each sample).
		float lowInc = 0.f;
		if (expDepth <= 0.f && linDepth <= 0.f) {
			float lowest = voiceRatio[0];
			for (int v = 1; v < voices; ++v)
				lowest = std::min(lowest, voiceRatio[v]);
			lowInc = 0.5f * hz * lowest / sampleRate;
		}
		engine.beginBlock(c, sampleRate, rootInc, lowInc, voiceNorm);

		shownHz = hz * voiceRatio[0];
		shownPartials = c.partials;
		shownVoices = voices;
		shownBank = c.bankLength;
		shownFactor = c.factor;
		shownTension = c.tension;
	}

	// Frequency of the root voice, without the chord offset (V/OCT, COARSE, FINE, and EXP FM).
	float rootHz() {
		float pitch = basePitch;
		if (inputs[PITCH_INPUT].isConnected()) {
			float volts = inputs[PITCH_INPUT].getVoltage();
			if (std::isfinite(volts))
				pitch += math::clamp(volts, -5.f, 10.f);
		}
		if (expDepth > 0.f) {
			float volts = inputs[EXP_FM_INPUT].getVoltage();
			if (std::isfinite(volts))
				pitch += expDepth * math::clamp(volts, -10.f, 10.f);
		}
		return math::clamp(fourier::C4 * std::exp2(pitch), fourier::MIN_HZ, fourier::MAX_HZ);
	}

	void process(const ProcessArgs& args) override {
		if (buttonTrigger.process(params[VOICES_PARAM].getValue() > 0.f)) {
			voiceMode = (voiceMode.load() + 1) % 3;
			engine.resync();
			counter = 0;  // the new voices start now
		}
		if (syncTrigger.process(inputs[SYNC_INPUT].getVoltage(), 0.1f, 1.f) || resyncRequest.exchange(false))
			engine.resync();
		if (counter <= 0) {
			updateBlock(args.sampleRate);
			counter = fourier::BLOCK;
		}
		--counter;

		float hz = rootHz();
		// Through-zero FM: 1 V at full depth changes the frequency by 100% of the fundamental.
		float lin = 1.f;
		if (linDepth > 0.f) {
			float volts = inputs[LIN_FM_INPUT].getVoltage();
			if (!std::isfinite(volts))
				volts = 0.f;
			lin = 1.f + linDepth * linHighPass.process(math::clamp(volts, -12.f, 12.f), 20.f, args.sampleRate);
		}
		float inc[fourier::MAX_VOICES];
		for (int v = 0; v < voices; ++v)
			inc[v] = math::clamp(hz * voiceRatio[v], fourier::MIN_HZ, fourier::MAX_HZ) * lin * args.sampleTime;

		float odd, even;
		engine.step(inc, voices, odd, even);
		outputs[ODD_OUTPUT].setVoltage(fourier::softLimit(odd));
		outputs[EVEN_OUTPUT].setVoltage(fourier::softLimit(even));
		if (outputs[FUND_OUTPUT].isConnected()) {
			float p = engine.rootPhase();
			float wave = fundSquare ? fourier::squareWave(p, inc[0]) : fourier::sin2pi(p);
			outputs[FUND_OUTPUT].setVoltage(3.f * wave);
		}
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "voiceMode", json_integer(voiceMode.load()));
		json_object_set_new(rootJ, "fundSquare", json_boolean(fundSquare.load()));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		json_t* modeJ = json_object_get(rootJ, "voiceMode");
		if (json_is_integer(modeJ))
			voiceMode = math::clamp((int) json_integer_value(modeJ), 0, 2);
		json_t* squareJ = json_object_get(rootJ, "fundSquare");
		fundSquare = squareJ && json_is_true(squareJ);
		counter = 0;
	}
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

static const float FOURIER_WIDTH = 360.f;
// Knob rows: label y, control y.
// Rows 2 and 3 and the jacks are 8 px higher than before, to keep the bottom jacks out of the screw area.
static const float FOURIER_ROW_LABEL[3] = {118.f, 176.f, 228.f};
static const float FOURIER_ROW_Y[3] = {140.f, 197.f, 249.f};
// Jack rows: 9 columns, 40 px apart.
static const float FOURIER_JACK_LABEL[2] = {280.f, 327.f};
static const float FOURIER_JACK_Y[2] = {299.f, 346.f};
static inline float fourierJackX(int column) {
	return 20.f + 40.f * column;
}
static const Vec FOURIER_PARTIALS_POS = Vec(180.f, 140.f);

struct FourierLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;

		// Plate behind the three outputs.
		// The jacks of this module are 19 px below their labels (21 px on the other modules), so the
		// plate is 2 px lower in height. The space below the jacks is the same.
		epDrawOutputPlate(vg, colors.outputPlate, fourierJackX(6), fourierJackX(8), FOURIER_JACK_LABEL[0], EP_PLATE_HEIGHT - 2.f);

		// Lines between the three groups of knobs: pitch, spectrum, comb.
		for (float x : {120.f, 240.f}) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, x, 106.f);
			nvgLineTo(vg, x, 262.f);
			nvgStrokeColor(vg, nvgRGB(185, 185, 185));
			nvgStrokeWidth(vg, 1.f);
			nvgStroke(vg);
		}

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);  // the same title size as Hosking
		nvgText(vg, FOURIER_WIDTH / 2.f, 13.f, "fourier", nullptr);

		nvgFontSize(vg, 10);
		struct Label { float x; int row; const char* text; };
		static const Label knobLabels[] = {
			{30, 0, "COARSE"}, {90, 0, "FINE"}, {270, 0, "NOTCHES"}, {330, 0, "SKEW"},
			{30, 1, "DETUNE"}, {90, 1, "UNISON"}, {150, 1, "TILT"}, {210, 1, "STRETCH"}, {300, 1, "RES"},
			{30, 2, "EXP FM"}, {90, 2, "LIN FM"}, {150, 2, "SPLIT"}, {210, 2, "MULT"}, {270, 2, "NOTCH CV"}, {330, 2, "SKEW CV"},
		};
		for (const Label& l : knobLabels)
			nvgText(vg, l.x, FOURIER_ROW_LABEL[l.row], l.text, nullptr);
		nvgText(vg, FOURIER_PARTIALS_POS.x, 105.f, "PARTIALS", nullptr);

		static const char* const jackLabels[2][9] = {
			{"V/OCT", "EXP", "LIN", "CHORD", "SYNC", "DETUNE", "OUT A", "OUT B", "FUND"},
			{"PART", "TILT", "STRETCH", "SPLIT", "MULT", "NOTCHES", "SKEW", "RES", ""},
		};
		for (int row = 0; row < 2; ++row)
			for (int column = 0; column < 9; ++column)
				nvgText(vg, fourierJackX(column), FOURIER_JACK_LABEL[row], jackLabels[row][column], nullptr);
	}
};

// Knob that shows the value in use (knob + CV) with a blue arc while a cable is at its CV input.
template <class TBase>
struct FourierKnob : TBase {
	float ringGap = 2.f;
	void draw(const typename TBase::DrawArgs& args) override {
		TBase::draw(args);
		Fourier* m = dynamic_cast<Fourier*>(this->module);
		ParamQuantity* q = this->getParamQuantity();
		if (m && q && m->modulated[this->paramId]) {
			float setting = math::rescale(q->getValue(), q->getMinValue(), q->getMaxValue(), 0.f, 1.f);
			epDrawKnobModulation(args.vg, this, math::clamp(setting, 0.f, 1.f), math::clamp(m->used[this->paramId], 0.f, 1.f), ringGap);
		}
	}
};
struct FourierBigKnob : FourierKnob<RoundBigBlackKnob> {
	FourierBigKnob() {
		ringGap = 3.f;
	}
};

// UNISON switch: a text switch that shows the number of voices in use. A click goes to the next
// setting (1, 3, 5) and restarts the phases. While a cable is at CHORD, the number of voices comes
// from the cable (1 to 5), and no mark is bright.
// The parameter is a button (not a setting with three positions), so that a MIDI mapping steps
// through the settings, and patches made with the earlier round button load with no change.
struct FourierUnisonSwitch : app::Switch {
	FourierUnisonSwitch() {
		momentary = true;
		box.size = Vec(40.f, 20.f);
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			Fourier* m = dynamic_cast<Fourier*>(module);
			int voices = m ? m->shownVoices : 1;
			bool chord = m && m->inputs[Fourier::CHORD_INPUT].isConnected();
			int mode = m ? math::clamp(m->voiceMode.load(), 0, 2) : 0;
			epDrawTextSwitchText(args.vg, box.size, string::f("%d", voices).c_str(), 3, chord ? -1 : mode, epDisplayInk(m).bright);
		}
		Widget::drawLayer(args, layer);
	}
};

// LCD: frequency and settings, and the spectrum in 12 bands (about 0.8 octave each), as LED bars.
struct FourierDisplay : TransparentWidget {
	Fourier* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	// Colour of a band: blue (quiet) to green, yellow, orange, red (loud).
	static NVGcolor bandColor(float db) {
		if (db > -4.f)
			return nvgRGB(255, 70, 50);
		if (db > -10.f)
			return nvgRGB(255, 150, 40);
		if (db > -18.f)
			return nvgRGB(235, 225, 70);
		if (db > -28.f)
			return EP_LCD_GREEN;
		return nvgRGB(70, 140, 235);
	}

	static std::string hzText(float hz) {
		if (hz < 10.f)
			return string::f("%.2f HZ", hz);
		if (hz < 1000.f)
			return string::f("%.1f HZ", hz);
		return string::f("%.2f KHZ", hz / 1000.f);
	}

	// Text with a dim name and a bright value. Returns the x after the text.
	static float field(const EpDisplayInk& ink, NVGcontext* vg, float x, float y, const char* name, const std::string& value) {
		nvgFillColor(vg, ink.dim);
		x = nvgText(vg, x, y, name, nullptr);
		nvgFillColor(vg, ink.bright);
		return nvgText(vg, x, y, value.c_str(), nullptr);
	}

	void drawContents(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		const auto& ink = epDisplayInk(module);
		float hz = module ? module->shownHz : fourier::C4;
		float partials = module ? module->shownPartials : 512.f;
		int voices = module ? module->shownVoices : 1;
		int bank = module ? module->shownBank : 0;
		int factor = module ? module->shownFactor : 0;
		float tension = module ? module->shownTension : 0.f;

		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 10);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		float y = 10.f;
		float x = 8.f;
		x = field(ink, vg, x, y, "", hzText(hz)) + 14.f;
		x = field(ink, vg, x, y, "P ", partials < 10.f ? string::f("%.1f", partials) : string::f("%.0f", partials)) + 14.f;
		x = field(ink, vg, x, y, "U ", string::f("%d", voices)) + 14.f;
		x = field(ink, vg, x, y, "STR ", string::f("%+.0f%%", 100.f * tension)) + 14.f;
		x = field(ink, vg, x, y, "SPLIT ", bank > 0 ? string::f("+%d", bank) : string::f("%d", bank)) + 14.f;
		field(ink, vg, x, y, "MULT ", factor < 0 ? string::f("1:%d", 1 - factor) : string::f("x%d", factor + 1));

		// Spectrum bars.
		static const char* const bandNames[fourier::BANDS] = {"25", "47", "84", "150", "270", "490", "890", "1.6K", "2.9K", "5.2K", "9.3K", "17K"};
		const float left = 8.f, right = box.size.x - 8.f;
		const float top = 22.f, bottom = box.size.y - 13.f;
		const float slot = (right - left) / fourier::BANDS;
		const float barWidth = slot - 6.f;
		const int SEGMENTS = 8;
		const float segment = (bottom - top) / SEGMENTS;
		nvgFontSize(vg, 8);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int b = 0; b < fourier::BANDS; ++b) {
			float db = module ? module->engine.bandDb[b] : (b < 9 ? -6.f - 4.5f * b : -120.f);
			// 8 segments of 6 dB: the top segment is 0 dB (a 5 V sine), nothing below -48 dB.
			int lit = (int) std::floor((db + 48.f) / 6.f + 0.5f);
			lit = math::clamp(lit, 0, SEGMENTS);
			float bx = left + slot * b + 3.f;
			for (int s = 0; s < SEGMENTS; ++s) {
				float sy = bottom - (s + 1) * segment + 0.8f;
				nvgBeginPath(vg);
				nvgRect(vg, bx, sy, barWidth, segment - 1.6f);
				nvgFillColor(vg, s < lit ? bandColor(db) : nvgRGB(30, 38, 34));
				nvgFill(vg);
			}
			nvgFillColor(vg, ink.dim);
			nvgText(vg, bx + barWidth / 2.f, box.size.y - 6.f, bandNames[b], nullptr);
		}
	}
};

struct FourierWidget : EpModuleWidget {
	FourierWidget(Fourier* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Fourier.svg")));

		FourierLabels* labels = new FourierLabels;
		labels->box.size = box.size;
		addChild(labels);

		FourierDisplay* display = new FourierDisplay;
		display->module = module;
		display->box.pos = Vec(10, 24);
		display->box.size = Vec(FOURIER_WIDTH - 20.f, 72);
		addChild(display);

		typedef FourierKnob<RoundBlackKnob> Knob;
		const float* y = FOURIER_ROW_Y;
		addParam(createParamCentered<Knob>(Vec(30, y[0]), module, Fourier::COARSE_PARAM));
		addParam(createParamCentered<Knob>(Vec(90, y[0]), module, Fourier::FINE_PARAM));
		addParam(createParamCentered<FourierBigKnob>(FOURIER_PARTIALS_POS, module, Fourier::PARTIALS_PARAM));
		addParam(createParamCentered<Knob>(Vec(270, y[0]), module, Fourier::DENSITY_PARAM));
		addParam(createParamCentered<Knob>(Vec(330, y[0]), module, Fourier::WARP_PARAM));

		addParam(createParamCentered<Knob>(Vec(30, y[1]), module, Fourier::SPREAD_PARAM));
		addParam(createParamCentered<FourierUnisonSwitch>(Vec(90, y[1]), module, Fourier::VOICES_PARAM));
		addParam(createParamCentered<Knob>(Vec(150, y[1]), module, Fourier::TILT_PARAM));
		addParam(createParamCentered<Knob>(Vec(210, y[1]), module, Fourier::TENSION_PARAM));
		addParam(createParamCentered<Knob>(Vec(300, y[1]), module, Fourier::PEAKING_PARAM));

		addParam(createParamCentered<Trimpot>(Vec(30, y[2]), module, Fourier::EXP_FM_PARAM));
		addParam(createParamCentered<Trimpot>(Vec(90, y[2]), module, Fourier::LIN_FM_PARAM));
		addParam(createParamCentered<Knob>(Vec(150, y[2]), module, Fourier::BANK_PARAM));
		addParam(createParamCentered<Knob>(Vec(210, y[2]), module, Fourier::FACTOR_PARAM));
		addParam(createParamCentered<Trimpot>(Vec(270, y[2]), module, Fourier::DENSITY_CV_PARAM));
		addParam(createParamCentered<Trimpot>(Vec(330, y[2]), module, Fourier::WARP_CV_PARAM));

		static const int row0[6] = {Fourier::PITCH_INPUT, Fourier::EXP_FM_INPUT, Fourier::LIN_FM_INPUT,
		                            Fourier::CHORD_INPUT, Fourier::SYNC_INPUT, Fourier::SPREAD_INPUT};
		for (int i = 0; i < 6; ++i)
			addInput(createInputCentered<EpInputJack>(Vec(fourierJackX(i), FOURIER_JACK_Y[0]), module, row0[i]));
		addOutput(createOutputCentered<EpOutputJack>(Vec(fourierJackX(6), FOURIER_JACK_Y[0]), module, Fourier::ODD_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(fourierJackX(7), FOURIER_JACK_Y[0]), module, Fourier::EVEN_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(fourierJackX(8), FOURIER_JACK_Y[0]), module, Fourier::FUND_OUTPUT));
		static const int row1[8] = {Fourier::PARTIALS_INPUT, Fourier::TILT_INPUT, Fourier::TENSION_INPUT, Fourier::BANK_INPUT,
		                            Fourier::FACTOR_INPUT, Fourier::DENSITY_INPUT, Fourier::WARP_INPUT, Fourier::PEAKING_INPUT};
		for (int i = 0; i < 8; ++i)
			addInput(createInputCentered<EpInputJack>(Vec(fourierJackX(i), FOURIER_JACK_Y[1]), module, row1[i]));

		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		Fourier* m = dynamic_cast<Fourier*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Unison voices (when CHORD has no cable)", {"1", "3", "5"},
			[=]() { return m->voiceMode.load(); },
			[=](int mode) { m->voiceMode = mode; }));
		menu->addChild(createIndexSubmenuItem("FUND output", {"Sine", "Square"},
			[=]() { return m->fundSquare.load() ? 1 : 0; },
			[=](int shape) { m->fundSquare = shape == 1; }));
		menu->addChild(createMenuItem("Resync phases", "", [=]() { m->resyncRequest = true; }));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelFourier = createModel<Fourier, FourierWidget>("Fourier");
