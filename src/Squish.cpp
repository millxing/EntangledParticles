#include "plugin.hpp"
#include "EpUi.hpp"
#include "SquishCore.hpp"

#include <atomic>

// Squish: polyphonic feed-forward RMS compressor.
// Clean-room MIT engine in SquishCore.hpp: squared-signal pseudo-RMS detector with ripple
// smoothing, C1-continuous quadratic soft knee, makeup gain before parallel wet/dry mix,
// clickless 10 ms bypass crossfade, external sidechain, and automatic 1-16 channel polyphony.

struct Squish : EpDisplayModule {
	enum ParamId {
		THRESH_PARAM,
		MAKEUP_PARAM,
		MIX_PARAM,
		SC_PARAM,
		BYPASS_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_INPUT,
		SC_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		OUT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	squish::Engine engine;

	// Right-click menu settings (saved in patch JSON).
	std::atomic<int> ratioId;
	std::atomic<int> kneeId;
	std::atomic<int> attackId;
	std::atomic<int> releaseId;
	std::atomic<int> linkId;
	std::atomic<bool> scHpf;
	std::atomic<int> outputLimitId;

	// Display telemetry updated on the audio thread and read by the UI thread.
	std::atomic<int> detectedChannels;  // 0 when IN is unpatched, else 1..16
	std::atomic<bool> scConnected;
	std::atomic<float> peakGrDb;
	std::atomic<float> peakEnvDb;
	std::atomic<float> meterGrDb[squish::MAX_CHANNELS];

	float sampleRate = 48000.f;

	Squish() {
		ratioId = squish::RATIO_4;
		kneeId = squish::KNEE_SOFT;
		attackId = squish::ATTACK_QUICK;
		releaseId = squish::RELEASE_QUICK;
		linkId = squish::LINK_AUTO;
		scHpf = false;
		outputLimitId = squish::OUTPUT_LIMIT_SOFT;

		menuChoice("Ratio", ratioId, Labels(squish::RATIO_MENU_NAMES, squish::RATIO_MENU_NAMES + squish::RATIO_COUNT));
		menuChoice("Knee", kneeId, Labels(squish::KNEE_MENU_NAMES, squish::KNEE_MENU_NAMES + squish::KNEE_COUNT));
		menuChoice("Attack", attackId, Labels(squish::ATTACK_MENU_NAMES, squish::ATTACK_MENU_NAMES + squish::ATTACK_COUNT));
		menuChoice("Release", releaseId, Labels(squish::RELEASE_MENU_NAMES, squish::RELEASE_MENU_NAMES + squish::RELEASE_COUNT));
		menuChoice("Polyphony link", linkId, Labels(squish::LINK_MENU_NAMES, squish::LINK_MENU_NAMES + squish::LINK_COUNT));
		menuToggle("Sidechain HPF (80 Hz)", scHpf);
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(THRESH_PARAM, squish::THRESH_MIN_DB, squish::THRESH_MAX_DB, squish::THRESH_DEFAULT_DB,
			"Threshold", " dB");
		getParamQuantity(THRESH_PARAM)->description =
			"Level above which compression begins (0 dB = 10 V full scale, -6 dB = 5 V). Lower values compress more.";

		configParam(MAKEUP_PARAM, squish::MAKEUP_MIN_DB, squish::MAKEUP_MAX_DB, squish::MAKEUP_DEFAULT_DB,
			"Makeup gain", " dB");
		getParamQuantity(MAKEUP_PARAM)->description =
			"Boost applied to the compressed signal before the dry/wet mix.";

		configParam(MIX_PARAM, 0.f, 1.f, squish::MIX_DEFAULT, "Mix", "%", 0.f, 100.f);
		getParamQuantity(MIX_PARAM)->description =
			"Blends the dry input (0 %) with the compressed + makeup signal (100 %) for parallel compression.";

		configSwitch(SC_PARAM, 0.f, 1.f, 0.f, "Sidechain", {"Off", "On"});
		getParamQuantity(SC_PARAM)->description =
			"On: detector listens to the SC jack (falls back to IN if SC is unpatched).";
		getParamQuantity(SC_PARAM)->randomizeEnabled = false;

		configSwitch(BYPASS_PARAM, 0.f, 1.f, 0.f, "Bypass", {"Active", "Bypass"});
		getParamQuantity(BYPASS_PARAM)->description =
			"Bypass: clean dry passthrough with a clickless 10 ms fade (also bypasses makeup gain).";
		getParamQuantity(BYPASS_PARAM)->randomizeEnabled = false;

		configInput(IN_INPUT, "Audio (mono or up to 16 polyphonic channels)");
		configInput(SC_INPUT, "Sidechain detector (mono broadcasts to all channels, or polyphonic)");
		configOutput(OUT_OUTPUT, "Audio");
		configBypass(IN_INPUT, OUT_OUTPUT);

		detectedChannels = 0;
		scConnected = false;
		peakGrDb = 0.f;
		peakEnvDb = -96.f;
		for (int c = 0; c < squish::MAX_CHANNELS; ++c)
			meterGrDb[c] = 0.f;

		engine.setSampleRate(sampleRate);
	}

	// Registered after the parent items so the IDs of the existing menu parameters stay the same.
	void commonMenuSettings() override {
		EpDisplayModule::commonMenuSettings();
		menuChoice("Output limit", outputLimitId, Labels(squish::OUTPUT_LIMIT_MENU_NAMES, squish::OUTPUT_LIMIT_MENU_NAMES + squish::OUTPUT_LIMIT_COUNT));
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		sampleRate = e.sampleRate;
		engine.setSampleRate(sampleRate);
	}

	void onReset() override {
		EpDisplayModule::onReset();
		ratioId = squish::RATIO_4;
		kneeId = squish::KNEE_SOFT;
		attackId = squish::ATTACK_QUICK;
		releaseId = squish::RELEASE_QUICK;
		linkId = squish::LINK_AUTO;
		scHpf = false;
		outputLimitId = squish::OUTPUT_LIMIT_SOFT;
		engine.reset();
		peakGrDb = 0.f;
		peakEnvDb = -96.f;
		for (int c = 0; c < squish::MAX_CHANNELS; ++c)
			meterGrDb[c] = 0.f;
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "ratio", json_integer(ratioId.load()));
		json_object_set_new(rootJ, "knee", json_integer(kneeId.load()));
		json_object_set_new(rootJ, "attack", json_integer(attackId.load()));
		json_object_set_new(rootJ, "release", json_integer(releaseId.load()));
		json_object_set_new(rootJ, "link", json_integer(linkId.load()));
		json_object_set_new(rootJ, "scHpf", json_boolean(scHpf.load()));
		json_object_set_new(rootJ, "outputLimit", json_integer(outputLimitId.load()));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		json_t* j = nullptr;
		if ((j = json_object_get(rootJ, "ratio")) && json_is_integer(j))
			ratioId = squish::clampi((int) json_integer_value(j), 0, squish::RATIO_COUNT - 1);
		if ((j = json_object_get(rootJ, "knee")) && json_is_integer(j))
			kneeId = squish::clampi((int) json_integer_value(j), 0, squish::KNEE_COUNT - 1);
		if ((j = json_object_get(rootJ, "attack")) && json_is_integer(j))
			attackId = squish::clampi((int) json_integer_value(j), 0, squish::ATTACK_COUNT - 1);
		if ((j = json_object_get(rootJ, "release")) && json_is_integer(j))
			releaseId = squish::clampi((int) json_integer_value(j), 0, squish::RELEASE_COUNT - 1);
		if ((j = json_object_get(rootJ, "link")) && json_is_integer(j))
			linkId = squish::clampi((int) json_integer_value(j), 0, squish::LINK_COUNT - 1);
		if ((j = json_object_get(rootJ, "scHpf")) && json_is_boolean(j))
			scHpf = json_boolean_value(j);
		outputLimitId = squish::OUTPUT_LIMIT_SOFT;
		if ((j = json_object_get(rootJ, "outputLimit")) && json_is_integer(j))
			outputLimitId = squish::clampi((int) json_integer_value(j), 0, squish::OUTPUT_LIMIT_COUNT - 1);
	}

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != sampleRate) {
			sampleRate = args.sampleRate;
			engine.setSampleRate(sampleRate);
		}

		Input& inPort = inputs[IN_INPUT];
		Input& scPort = inputs[SC_INPUT];
		int inCh = inPort.isConnected() ? squish::clampi(inPort.getChannels(), 1, squish::MAX_CHANNELS) : 0;
		int channels = inCh > 0 ? inCh : 1;
		bool scPatched = scPort.isConnected();

		detectedChannels.store(inCh, std::memory_order_relaxed);
		scConnected.store(scPatched, std::memory_order_relaxed);

		squish::Settings s;
		s.threshDb = params[THRESH_PARAM].getValue();
		s.makeupDb = params[MAKEUP_PARAM].getValue();
		s.mix = params[MIX_PARAM].getValue();
		s.useSidechain = (params[SC_PARAM].getValue() > 0.5f) && scPatched;
		s.bypassed = params[BYPASS_PARAM].getValue() > 0.5f;
		s.scHpf = scHpf.load(std::memory_order_relaxed);
		s.ratioId = ratioId.load(std::memory_order_relaxed);
		s.kneeId = kneeId.load(std::memory_order_relaxed);
		s.attackId = attackId.load(std::memory_order_relaxed);
		s.releaseId = releaseId.load(std::memory_order_relaxed);
		s.linkId = linkId.load(std::memory_order_relaxed);
		s.outputLimitId = outputLimitId.load(std::memory_order_relaxed);

		float inBuf[squish::MAX_CHANNELS];
		float detBuf[squish::MAX_CHANNELS];
		float outBuf[squish::MAX_CHANNELS];
		for (int c = 0; c < channels; ++c) {
			float x = inCh > 0 ? inPort.getVoltage(c) : 0.f;
			inBuf[c] = x;
			detBuf[c] = s.useSidechain ? scPort.getPolyVoltage(c) : x;
		}

		engine.processFrame(inBuf, detBuf, outBuf, channels, s);

		float worstGr = 0.f;
		float loudestEnv = -96.f;
		for (int c = 0; c < channels; ++c) {
			outputs[OUT_OUTPUT].setVoltage(outBuf[c], c);
			float g = engine.grDb[c];
			float e = engine.envDb[c];
			meterGrDb[c].store(g, std::memory_order_relaxed);
			if (g < worstGr)
				worstGr = g;
			if (e > loudestEnv)
				loudestEnv = e;
		}
		for (int c = channels; c < squish::MAX_CHANNELS; ++c)
			meterGrDb[c].store(0.f, std::memory_order_relaxed);
		peakGrDb.store(worstGr, std::memory_order_relaxed);
		peakEnvDb.store(loudestEnv, std::memory_order_relaxed);
		outputs[OUT_OUTPUT].setChannels(channels);
	}
};

// ---------------------------------------------------------------------------
// Panel (8 HP = 120 x 380 px, matching Growl)
// ---------------------------------------------------------------------------

static const float SQUISH_CENTER_X = 60.f;
static const float SQUISH_KNOB_X[2] = {32.f, 88.f};
static const float SQUISH_JACK_X[3] = {22.f, 60.f, 98.f};

static const float SQUISH_THRESH_LABEL_Y = 132.f;
static const float SQUISH_THRESH_KNOB_Y = 159.f;
static const float SQUISH_ROW2_LABEL_Y = 205.f;
static const float SQUISH_ROW2_KNOB_Y = 229.f;
static const float SQUISH_SWITCH_Y = 278.f;
static const float SQUISH_JACK_LABEL_Y = 318.f;
static const float SQUISH_JACK_Y = 339.f;

struct SquishLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		NVGcontext* vg = args.vg;
		// Plugin rule: only outputs sit on the darker grey plate.
		epDrawOutputPlate(vg, colors.outputPlate, SQUISH_JACK_X[2], SQUISH_JACK_X[2], SQUISH_JACK_LABEL_Y);

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);

		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 28.f, "squish", nullptr);

		nvgFontSize(vg, 10);
		nvgText(vg, SQUISH_CENTER_X, SQUISH_THRESH_LABEL_Y, "THRESH", nullptr);
		nvgText(vg, SQUISH_KNOB_X[0], SQUISH_ROW2_LABEL_Y, "MAKEUP", nullptr);
		nvgText(vg, SQUISH_KNOB_X[1], SQUISH_ROW2_LABEL_Y, "MIX", nullptr);
		nvgText(vg, SQUISH_JACK_X[0], SQUISH_JACK_LABEL_Y, "IN", nullptr);
		nvgText(vg, SQUISH_JACK_X[1], SQUISH_JACK_LABEL_Y, "SC", nullptr);
		nvgText(vg, SQUISH_JACK_X[2], SQUISH_JACK_LABEL_Y, "OUT", nullptr);
	}
};

// Green LCD: live transfer curve on left, hanging polyphonic GR meter on right,
// bottom status bar with poly channel count, ratio/knee, and mix level.
struct SquishDisplay : TransparentWidget {
	Squish* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	static void line(NVGcontext* vg, float x0, float y0, float x1, float y1, NVGcolor color, float width) {
		nvgBeginPath(vg);
		nvgMoveTo(vg, x0, y0);
		nvgLineTo(vg, x1, y1);
		nvgStrokeColor(vg, color);
		nvgStrokeWidth(vg, width);
		nvgStroke(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawContents(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawContents(NVGcontext* vg) {
		Squish* m = module;
		const auto& ink = epDisplayInk(m);
		bool bypassed = m && m->params[Squish::BYPASS_PARAM].getValue() > 0.5f;
		float threshDb = m ? m->params[Squish::THRESH_PARAM].getValue() : squish::THRESH_DEFAULT_DB;
		float mix = m ? m->params[Squish::MIX_PARAM].getValue() : squish::MIX_DEFAULT;
		int ratioId = m ? m->ratioId.load(std::memory_order_relaxed) : squish::RATIO_4;
		int kneeId = m ? m->kneeId.load(std::memory_order_relaxed) : squish::KNEE_SOFT;
		int detCh = m ? m->detectedChannels.load(std::memory_order_relaxed) : 0;
		float grPeak = m ? m->peakGrDb.load(std::memory_order_relaxed) : 0.f;
		float envPeak = m ? m->peakEnvDb.load(std::memory_order_relaxed) : -96.f;

		const NVGcolor activeInk = bypassed ? ink.shade(0.4f) : ink.bright;
		const NVGcolor faint = nvgRGBA(128, 136, 131, 65);
		const NVGcolor divColor = nvgRGB(58, 64, 60);

		// --- Left pane: static transfer curve (-42 dB to 0 dB, ref 10 V) ---
		const float plotLeft = 6.f;
		const float plotRight = 48.f;
		const float plotTop = 7.f;
		const float plotBottom = 49.f;
		const float dbMin = -42.f;
		const float dbMax = 0.f;
		auto dbToX = [&](float db) {
			return plotLeft + (plotRight - plotLeft) * squish::clampf((db - dbMin) / (dbMax - dbMin), 0.f, 1.f);
		};
		auto dbToY = [&](float db) {
			return plotBottom - (plotBottom - plotTop) * squish::clampf((db - dbMin) / (dbMax - dbMin), 0.f, 1.f);
		};

		// Unity 1:1 reference line.
		line(vg, plotLeft, plotBottom, plotRight, plotTop, faint, 0.7f);

		// Transfer curve.
		nvgBeginPath(vg);
		const int steps = 42;
		for (int i = 0; i <= steps; ++i) {
			float t = (float) i / steps;
			float inDb = dbMin + t * (dbMax - dbMin);
			float outDb = squish::transferOutDb(inDb, threshDb, ratioId, kneeId);
			float px = dbToX(inDb);
			float py = dbToY(outDb);
			if (i == 0)
				nvgMoveTo(vg, px, py);
			else
				nvgLineTo(vg, px, py);
		}
		nvgLineJoin(vg, NVG_ROUND);
		nvgStrokeColor(vg, activeInk);
		nvgStrokeWidth(vg, 1.3f);
		nvgStroke(vg);

		// Threshold marker dot on the curve.
		float tx = dbToX(threshDb);
		float ty = dbToY(squish::transferOutDb(threshDb, threshDb, ratioId, kneeId));
		nvgBeginPath(vg);
		nvgCircle(vg, tx, ty, 1.9f);
		nvgFillColor(vg, bypassed ? ink.dim : nvgRGB(240, 240, 240));
		nvgFill(vg);

		// Live signal level dot riding the curve when audio is present.
		if (m && detCh > 0 && envPeak > dbMin + 0.5f && !bypassed) {
			float clampedEnv = squish::clampf(envPeak, dbMin, dbMax);
			float ex = dbToX(clampedEnv);
			float ey = dbToY(squish::transferOutDb(clampedEnv, threshDb, ratioId, kneeId));
			nvgBeginPath(vg);
			nvgCircle(vg, ex, ey, 2.2f);
			nvgFillColor(vg, ink.bright);
			nvgFill(vg);
		}

		// Vertical divider between curve and GR meter.
		line(vg, 53.f, 6.f, 53.f, 51.f, divColor, 0.6f);

		// --- Right pane: hanging polyphonic GR bar meter (0 to -18 dB) ---
		const float meterLeft = 58.f;
		const float meterWidth = 40.f;
		const float meterTop = 8.f;
		const float meterHeight = 31.f;
		const float meterMaxDb = 18.f;

		// Faint 0, -6, -12 dB reference lines.
		line(vg, meterLeft - 1.f, meterTop, meterLeft + meterWidth + 1.f, meterTop, faint, 0.5f);
		line(vg, meterLeft - 1.f, meterTop + meterHeight * (6.f / meterMaxDb),
			meterLeft + meterWidth + 1.f, meterTop + meterHeight * (6.f / meterMaxDb), faint, 0.5f);
		line(vg, meterLeft - 1.f, meterTop + meterHeight * (12.f / meterMaxDb),
			meterLeft + meterWidth + 1.f, meterTop + meterHeight * (12.f / meterMaxDb), faint, 0.5f);

		int barCount = m ? (detCh > 0 ? detCh : 1) : 4;
		for (int c = 0; c < barCount; ++c) {
			float gr = 0.f;
			if (m) {
				gr = -m->meterGrDb[c].load(std::memory_order_relaxed);
			} else {
				// Module browser preview bars.
				static const float previewGr[4] = {6.0f, 4.2f, 9.5f, 5.4f};
				gr = previewGr[c];
			}
			float frac = squish::clampf(gr / meterMaxDb, 0.f, 1.f);
			float barH = frac * meterHeight;
			float bx = 0.f;
			float bw = 0.f;
			if (barCount == 1) {
				bw = 16.f;
				bx = meterLeft + (meterWidth - bw) * 0.5f;
			} else {
				float gap = barCount <= 4 ? 2.f : (barCount <= 8 ? 1.f : 0.5f);
				bw = std::max(1.2f, (meterWidth - gap * (barCount - 1)) / barCount);
				bx = meterLeft + c * (bw + gap);
			}
			if (barH > 0.3f) {
				nvgBeginPath(vg);
				nvgRoundedRect(vg, bx, meterTop, bw, barH, 0.8f);
				nvgFillColor(vg, activeInk);
				nvgFill(vg);
			}
		}

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);

		// Numeric peak GR readout (or BYPASS indicator) under bars.
		nvgFontSize(vg, 8.f);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		if (bypassed) {
			nvgFillColor(vg, ink.dim);
			nvgText(vg, 99.f, 47.f, "BYPASS", nullptr);
		} else {
			float shownGr = m ? grPeak : -7.2f;
			if (shownGr > -0.05f)
				shownGr = 0.f;
			std::string grText = string::f("%.1fdB", shownGr);
			nvgFillColor(vg, shownGr < -0.05f ? ink.bright : ink.dim);
			nvgText(vg, 99.f, 47.f, grText.c_str(), nullptr);
		}

		// --- Bottom status bar: poly channels | ratio/knee | mix ---
		line(vg, 5.f, 55.f, box.size.x - 5.f, 55.f, divColor, 0.6f);
		nvgFontSize(vg, 8.5f);

		// Polyphony detected.
		std::string chText = !m ? "4CH" : (detCh > 0 ? string::f("%dCH", detCh) : "--");
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, (!m || detCh > 0) ? activeInk : ink.dim);
		nvgText(vg, 6.f, 64.f, chText.c_str(), nullptr);

		// Ratio + Knee.
		std::string modeText = std::string(squish::RATIO_LABELS[squish::clampi(ratioId, 0, squish::RATIO_COUNT - 1)])
			+ " " + squish::KNEE_LABELS[squish::clampi(kneeId, 0, squish::KNEE_COUNT - 1)];
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, 50.f, 64.f, modeText.c_str(), nullptr);

		// Mix level.
		int mixPct = (int) std::round(squish::clampf(mix, 0.f, 1.f) * 100.f);
		std::string mixText = string::f("M%d%%", mixPct);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, activeInk);
		nvgText(vg, 98.f, 64.f, mixText.c_str(), nullptr);
	}
};

// Sidechain switch: shows SC OFF / SC ON. If SC ON is selected with no SC cable patched,
// text dims to indicate fallback to internal detection.
static const char* const SQUISH_SC_LABELS[2] = {"SC OFF", "SC ON"};
struct SquishSidechainSwitch : EpTextSwitch {
	Squish* squishModule = nullptr;

	SquishSidechainSwitch() {
		labels = SQUISH_SC_LABELS;
		labelCount = 2;
		box.size.x = 52.f;
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && labels) {
			const auto& ink = epDisplayInk(squishModule);
			int current = index();
			bool unpatched = squishModule && current == 1 && !squishModule->scConnected.load(std::memory_order_relaxed);
			if (!unpatched) {
				epDrawTextSwitchText(args.vg, box.size, labels[current], labelCount, current, ink.bright);
			} else {
				std::shared_ptr<window::Font> font = epFont();
				if (font) {
					NVGcontext* vg = args.vg;
					nvgFontFaceId(vg, font->handle);
					nvgFontSize(vg, 10);
					nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
					nvgFillColor(vg, ink.dim);
					nvgText(vg, box.size.x / 2.f, 8.f, "NO SC", nullptr);
					float markWidth = 7.f;
					float left = box.size.x / 2.f - (labelCount * markWidth + (labelCount - 1) * 3.f) / 2.f;
					for (int i = 0; i < labelCount; ++i) {
						nvgBeginPath(vg);
						nvgRect(vg, left + i * (markWidth + 3.f), 15.f, markWidth, 1.6f);
						nvgFillColor(vg, i == current ? ink.dim : nvgRGB(52, 66, 58));
						nvgFill(vg);
					}
				}
			}
		}
		Widget::drawLayer(args, layer);
	}
};

static const char* const SQUISH_BYPASS_LABELS[2] = {"ACTIVE", "BYPASS"};
struct SquishBypassSwitch : EpTextSwitch {
	SquishBypassSwitch() {
		labels = SQUISH_BYPASS_LABELS;
		labelCount = 2;
		box.size.x = 52.f;
	}
};

struct SquishWidget : EpModuleWidget {
	SquishWidget(Squish* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Squish.svg")));

		SquishLabels* labels = new SquishLabels;
		labels->box.size = box.size;
		addChild(labels);

		SquishDisplay* display = new SquishDisplay;
		display->module = module;
		display->box.pos = Vec(8.f, 40.f);
		display->box.size = Vec(104.f, 72.f);
		addChild(display);

		addParam(createParamCentered<RoundLargeBlackKnob>(Vec(SQUISH_CENTER_X, SQUISH_THRESH_KNOB_Y), module, Squish::THRESH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(SQUISH_KNOB_X[0], SQUISH_ROW2_KNOB_Y), module, Squish::MAKEUP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(SQUISH_KNOB_X[1], SQUISH_ROW2_KNOB_Y), module, Squish::MIX_PARAM));

		SquishSidechainSwitch* scSwitch = createParamCentered<SquishSidechainSwitch>(Vec(SQUISH_KNOB_X[0], SQUISH_SWITCH_Y), module, Squish::SC_PARAM);
		scSwitch->squishModule = module;
		addParam(scSwitch);
		addParam(createParamCentered<SquishBypassSwitch>(Vec(SQUISH_KNOB_X[1], SQUISH_SWITCH_Y), module, Squish::BYPASS_PARAM));

		addInput(createInputCentered<EpInputJack>(Vec(SQUISH_JACK_X[0], SQUISH_JACK_Y), module, Squish::IN_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(SQUISH_JACK_X[1], SQUISH_JACK_Y), module, Squish::SC_INPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(SQUISH_JACK_X[2], SQUISH_JACK_Y), module, Squish::OUT_OUTPUT));

		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		Squish* m = dynamic_cast<Squish*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);

		menu->addChild(createSubmenuItem("Ratio",
			squish::RATIO_LABELS[squish::clampi(m->ratioId.load(), 0, squish::RATIO_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::RATIO_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::RATIO_MENU_NAMES[i], "",
						[=]() { return m->ratioId.load() == i; },
						[=]() { m->ratioId = i; }));
				}
			}));

		menu->addChild(createSubmenuItem("Knee",
			squish::KNEE_LABELS[squish::clampi(m->kneeId.load(), 0, squish::KNEE_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::KNEE_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::KNEE_MENU_NAMES[i], "",
						[=]() { return m->kneeId.load() == i; },
						[=]() { m->kneeId = i; }));
				}
			}));

		menu->addChild(createSubmenuItem("Attack",
			squish::ATTACK_MENU_NAMES[squish::clampi(m->attackId.load(), 0, squish::ATTACK_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::ATTACK_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::ATTACK_MENU_NAMES[i], "",
						[=]() { return m->attackId.load() == i; },
						[=]() { m->attackId = i; }));
				}
			}));

		menu->addChild(createSubmenuItem("Release",
			squish::RELEASE_MENU_NAMES[squish::clampi(m->releaseId.load(), 0, squish::RELEASE_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::RELEASE_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::RELEASE_MENU_NAMES[i], "",
						[=]() { return m->releaseId.load() == i; },
						[=]() { m->releaseId = i; }));
				}
			}));

		menu->addChild(createSubmenuItem("Polyphony link",
			squish::LINK_MENU_NAMES[squish::clampi(m->linkId.load(), 0, squish::LINK_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::LINK_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::LINK_MENU_NAMES[i], "",
						[=]() { return m->linkId.load() == i; },
						[=]() { m->linkId = i; }));
				}
			}));

		menu->addChild(createCheckMenuItem("Sidechain HPF (80 Hz)", "",
			[=]() { return m->scHpf.load(); },
			[=]() { m->scHpf = !m->scHpf.load(); }));
		menu->addChild(createSubmenuItem("Output limit",
			squish::OUTPUT_LIMIT_LABELS[squish::clampi(m->outputLimitId.load(), 0, squish::OUTPUT_LIMIT_COUNT - 1)],
			[=](Menu* sub) {
				for (int i = 0; i < squish::OUTPUT_LIMIT_COUNT; ++i) {
					sub->addChild(createCheckMenuItem(squish::OUTPUT_LIMIT_MENU_NAMES[i], "",
						[=]() { return m->outputLimitId.load() == i; },
						[=]() { m->outputLimitId = i; }));
				}
			}));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelSquish = createModel<Squish, SquishWidget>("Squish");
