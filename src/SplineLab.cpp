#include "plugin.hpp"
#include "EpUi.hpp"
#include "SplineCore.hpp"

#include <array>
#include <atomic>
#include <mutex>

// SplineLab: a curve that you draw with 2 to 16 nodes. It plays as an LFO, an oscillator,
// an envelope, or a step sequencer. The display is the editor:
//   drag a node             move it
//   double-click the curve  add a node
//   double-click a node     delete it
//   right-click a node      gate setting of the node
// The engine is in SplineCore.hpp.

static const char* const SPLINELAB_RANGE_LABELS[2] = {"LFO", "VCO"};
static const char* const SPLINELAB_PLAY_LABELS[2] = {"ONCE", "LOOP"};
static const char* const SPLINELAB_CURVE_LABELS[3] = {"SPLINE", "LINEAR", "STEP"};
static const float SPLINELAB_VCO_BASE = 261.6256f;  // C4, with the FREQ knob at the centre

static const NVGcolor SPLINELAB_DIM = nvgRGB(128, 136, 131);
static const NVGcolor SPLINELAB_LCD = nvgRGB(15, 19, 17);

struct SplineLab : EpDisplayModule {
	enum ParamId {
		FREQ_PARAM,
		TENSION_PARAM,
		CONTINUITY_PARAM,
		BIAS_PARAM,
		LEVEL_PARAM,
		RANGE_PARAM,
		LOOP_PARAM,
		CURVE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT,
		TENSION_INPUT,
		CONTINUITY_INPUT,
		BIAS_INPUT,
		LEVEL_INPUT,
		SYNC_INPUT,
		CLOCK_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		GATE_OUTPUT,
		STEP_OUTPUT,
		EOC_OUTPUT,
		SPLINE_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// FREQ knob: Hz in the LFO and VCO ranges, a clock ratio when a clock is connected.
	struct FreqQuantity : ParamQuantity {
		SplineLab* lab() {
			return static_cast<SplineLab*>(module);
		}
		bool clocked() {
			return module && lab()->shownClocked;
		}
		float base() {
			return module && module->params[RANGE_PARAM].getValue() > 0.5f ? SPLINELAB_VCO_BASE : 1.f;
		}
		float knob() {
			return module ? module->params[paramId].getValue() : 0.f;
		}
		float getDisplayValue() override {
			if (clocked())
				return std::round(knob());
			return base() * std::pow(2.f, knob());
		}
		void setDisplayValue(float displayValue) override {
			if (clocked())
				setValue(displayValue);
			else if (displayValue > 0.f)
				setValue(std::log2(displayValue / base()));
		}
		std::string getDisplayValueString() override {
			if (clocked())
				return splinelab::ratio(ratioIndex(knob())).label;
			return ParamQuantity::getDisplayValueString();
		}
		std::string getUnit() override {
			return clocked() ? " of the clock" : " Hz";
		}
	};

	static int ratioIndex(float knob) {
		return splinelab::clampValue((int) std::round(knob) + splinelab::RATIO_UNITY, 0, splinelab::RATIO_COUNT - 1);
	}

	// The curve. The editor changes `curveUi`. The audio thread plays `curveDsp`, and takes
	// a copy of the editor curve when the editor has changed it.
	std::mutex curveMutex;
	splinelab::Curve curveUi;
	splinelab::Curve curveDsp;
	std::atomic<bool> curveDirty{false};

	// Settings of the right-click menu.
	std::atomic<int> clipMode{splinelab::CLIP_HARD};
	std::atomic<int> scale{0};
	std::atomic<int> root{0};
	std::atomic<int> stepRange{0};
	std::atomic<bool> snap{false};
	std::atomic<int> grid{16};
	// How the LEVEL CV input works. ADD: the voltage adds to the knob (5 V = 100 %).
	// VCA: the voltage multiplies the knob level (0 V = silent, 10 V = the knob level).
	enum LevelCvMode { LEVEL_CV_ADD, LEVEL_CV_VCA, LEVEL_CV_MODES };
	std::atomic<int> levelCvMode{LEVEL_CV_ADD};

	// One of each for each voice (polyphony channel).
	splinelab::Player players[PORT_MAX_CHANNELS];
	splinelab::ClockFollower clocks[PORT_MAX_CHANNELS];
	splinelab::Decimator4 decimators[PORT_MAX_CHANNELS];
	dsp::SchmittTrigger syncTriggers[PORT_MAX_CHANNELS];
	dsp::SchmittTrigger clockTrigger;
	int voices = 1;
	int syncChannels = 0;

	// Values for the display.
	float shownPhase = -1.f;      // -1 = the playhead is stopped
	float shownTension = 0.f;
	float shownContinuity = 0.f;
	float shownBias = 0.f;
	float shownLevel = 1.f;       // LEVEL knob with the LEVEL CV
	float shownPitch = 0.f;       // FREQ knob with the V/OCT voltage, in octaves
	float shownFrequency = 1.f;
	int shownNode = -1;
	bool shownGate = false;
	bool shownClocked = false;
	int shownVoices = 1;

	static const std::array<int, 6>& gridChoices() {
		static const std::array<int, 6> grids = {{4, 8, 12, 16, 24, 32}};
		return grids;
	}

	void configureCurveCommands();

	SplineLab() {
		Labels clips, scales, roots, grids, gates;
		for (int i = 0; i < splinelab::CLIP_MODES; ++i) clips.emplace_back(splinelab::clipModeName(i));
		for (int i = 0; i < splinelab::SCALE_COUNT; ++i) scales.emplace_back(splinelab::scaleDefinition(i).name);
		for (int i = 0; i < 12; ++i) roots.emplace_back(splinelab::noteName(i));
		for (int n : gridChoices()) grids.push_back(std::to_string(n));
		for (int i = 0; i < splinelab::GATE_MODES; ++i) gates.emplace_back(splinelab::gateModeName(i));
		menuChoice("Clipping (above 5 V)", clipMode, clips);
		menuSetting("LEVEL CV input", 0, 1, [this]() { return levelCvMode.load(); },
			[this](int v) { setLevelCvMode(v); }, {"Adds to the knob", "VCA"});
		menuChoice("STEP output range", stepRange, {"±1 V", "±2 V", "±5 V"});
		menuChoice("STEP quantizer scale", scale, scales);
		menuChoice("STEP quantizer root note", root, roots);
		menuToggle("Snap nodes to grid", snap);
		// A legacy patch can contain a division count outside the menu list.
		grids.push_back("Custom");
		menuSetting("Grid divisions", 0, gridChoices().size(), [this]() {
			int n = grid.load();
			const auto& list = gridChoices();
			return int(std::find(list.begin(), list.end(), n) - list.begin());
		}, [this](int v) { if (v < int(gridChoices().size())) grid = gridChoices()[v]; }, grids);
		for (int i = 0; i < splinelab::MAX_NODES; ++i) {
			menuSetting(string::f("Node %d gate", i + 1), 0, splinelab::GATE_MODES - 1,
				[this, i]() { return getCurve().nodes[i].gate; },
				[this, i](int v) { changeGate(i, v); }, gates);
		}
		configureCurveCommands();
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<FreqQuantity>(FREQ_PARAM, -6.f, 6.f, 0.f, "Frequency");
		configParam(TENSION_PARAM, -1.f, 1.f, 0.f, "Tension");
		configParam(CONTINUITY_PARAM, -1.f, 1.f, 0.f, "Continuity");
		configParam(BIAS_PARAM, -1.f, 1.f, 0.f, "Bias");
		configParam(LEVEL_PARAM, 0.f, 2.f, 1.f, "Level", "%", 0.f, 100.f);
		configSwitch(RANGE_PARAM, 0.f, 1.f, 0.f, "Range", {SPLINELAB_RANGE_LABELS[0], SPLINELAB_RANGE_LABELS[1]});
		configSwitch(LOOP_PARAM, 0.f, 1.f, 1.f, "Play", {"Once (SYNC starts a cycle)", "Loop"});
		configSwitch(CURVE_PARAM, 0.f, 2.f, 0.f, "Curve", {"Spline", "Linear", "Step"});

		configInput(VOCT_INPUT, "Pitch (1 V/oct, adds to FREQ; polyphonic)");
		configInput(TENSION_INPUT, "Tension CV (5 V = the full knob range)");
		configInput(CONTINUITY_INPUT, "Continuity CV (5 V = the full knob range)");
		configInput(BIAS_INPUT, "Bias CV (5 V = the full knob range)");
		configInput(LEVEL_INPUT, "Level CV (adds to the knob: 5 V = 100 %)");
		configInput(SYNC_INPUT, "Sync (a pulse starts the cycle from the beginning; polyphonic)");
		configInput(CLOCK_INPUT, "Clock (LFO range only: FREQ then sets the ratio)");

		configOutput(GATE_OUTPUT, "Gate (from the gate setting of each node)");
		configOutput(STEP_OUTPUT, "Step (voltage of the last node)");
		configOutput(EOC_OUTPUT, "End of cycle");
		configOutput(SPLINE_OUTPUT, "Curve");

		// Rack's Randomize does not change these: a random setting can make the module silent.
		getParamQuantity(RANGE_PARAM)->randomizeEnabled = false;
		getParamQuantity(LOOP_PARAM)->randomizeEnabled = false;
		getParamQuantity(LEVEL_PARAM)->randomizeEnabled = false;
	}

	splinelab::Curve getCurve() {
		std::lock_guard<std::mutex> lock(curveMutex);
		return curveUi;
	}

	void setCurve(splinelab::Curve curve) {
		curve.sanitize();
		std::lock_guard<std::mutex> lock(curveMutex);
		curveUi = curve;
		curveDirty = true;
	}

	void changeGate(int index, int mode) {
		auto curve = getCurve();
		if (index >= curve.count) return;
		curve.nodes[index].gate = mode;
		setCurve(curve);
	}

	void setLevelCvMode(int mode) {
		mode = splinelab::clampValue(mode, 0, LEVEL_CV_MODES - 1);
		levelCvMode = mode;
		// The tooltip of the jack tells which mode is in use.
		if (inputInfos[LEVEL_INPUT])
			inputInfos[LEVEL_INPUT]->name = mode == LEVEL_CV_VCA
				? "Level CV (VCA: 0 V = silent, 10 V = the knob level)"
				: "Level CV (adds to the knob: 5 V = 100 %)";
	}

	void onReset() override {
		EpDisplayModule::onReset();
		setCurve(splinelab::Curve());
		setLevelCvMode(LEVEL_CV_ADD);
		clipMode = splinelab::CLIP_HARD;
		scale = 0;
		root = 0;
		stepRange = 0;
		snap = false;
		grid = 16;
		for (int c = 0; c < PORT_MAX_CHANNELS; ++c) {
			players[c] = splinelab::Player();
			clocks[c] = splinelab::ClockFollower();
			decimators[c].reset();
		}
	}

	void onRandomize() override {
		splinelab::Curve curve;
		unsigned int state = random::u32();
		curve.randomize(state);
		setCurve(curve);
	}

	// Voltage of an input for one voice. A mono cable gives the same voltage to all voices.
	static float voiceVoltage(Input& input, int channel) {
		if (!input.isConnected())
			return 0.f;
		return splinelab::finiteOr(input.getPolyVoltage(channel), 0.f);
	}

	static float knobPlusCv(Param& param, Input& input, int channel) {
		return splinelab::clampValue(param.getValue() + voiceVoltage(input, channel) / 5.f, -2.f, 2.f);
	}

	// Number of voices: the largest number of channels of the inputs that can be different
	// for each voice. The clock input is not one of them.
	int voiceCount() {
		static const int ids[6] = {VOCT_INPUT, SYNC_INPUT, TENSION_INPUT, CONTINUITY_INPUT, BIAS_INPUT, LEVEL_INPUT};
		int count = 1;
		for (int i = 0; i < 6; ++i)
			count = std::max(count, inputs[ids[i]].getChannels());
		return std::min(count, (int) PORT_MAX_CHANNELS);
	}

	void process(const ProcessArgs& args) override {
		if (curveDirty.load(std::memory_order_relaxed) && curveMutex.try_lock()) {
			curveDsp = curveUi;
			curveDirty = false;
			curveMutex.unlock();
		}

		int voicesNow = voiceCount();
		if (voicesNow != voices) {
			// A voice that starts gets a clean playhead and the clock data of voice 1.
			for (int c = std::min(voicesNow, voices); c < PORT_MAX_CHANNELS; ++c) {
				players[c] = splinelab::Player();
				clocks[c] = clocks[0];
				decimators[c].reset();
			}
			voices = voicesNow;
		}
		int syncNow = inputs[SYNC_INPUT].getChannels();
		if (syncNow != syncChannels) {
			for (int c = std::max(syncNow, 1); c < PORT_MAX_CHANNELS; ++c)
				syncTriggers[c].reset();
			syncChannels = syncNow;
		}

		bool loop = params[LOOP_PARAM].getValue() > 0.5f;
		bool vco = params[RANGE_PARAM].getValue() > 0.5f;
		// The clock sets the speed in LFO range only. In VCO range, FREQ and V/OCT set the pitch.
		bool clockPatched = inputs[CLOCK_INPUT].isConnected();
		bool clocked = clockPatched && !vco;
		int curveType = (int) std::round(params[CURVE_PARAM].getValue());
		float freqKnob = params[FREQ_PARAM].getValue();
		const splinelab::Ratio& r = splinelab::ratio(ratioIndex(freqKnob));
		float levelKnob = params[LEVEL_PARAM].getValue();
		bool levelVca = levelCvMode.load(std::memory_order_relaxed) == LEVEL_CV_VCA && inputs[LEVEL_INPUT].isConnected();
		int clipNow = clipMode.load(std::memory_order_relaxed);
		float stepVolts = splinelab::stepRangeVolts(stepRange.load(std::memory_order_relaxed));
		int scaleNow = scale.load(std::memory_order_relaxed);
		int rootNow = root.load(std::memory_order_relaxed);
		double maxFrequency = std::min(20000.0, 0.45 * args.sampleRate);

		// A mono SYNC cable starts all voices. A polyphonic cable starts each voice separately.
		bool syncAll = syncChannels <= 1 && syncTriggers[0].process(inputs[SYNC_INPUT].getVoltage(), 0.1f, 1.f);
		// Count the clock pulses in VCO range also, so the cycle is in step when RANGE goes back to LFO.
		bool clockPulse = clockPatched && clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f);

		for (int c = 0; c < voices; ++c) {
			splinelab::Player& player = players[c];
			splinelab::ClockFollower& clock = clocks[c];

			clock.tick(args.sampleTime);
			bool sync = syncAll;
			if (syncChannels > 1)
				sync = c < syncChannels && syncTriggers[c].process(inputs[SYNC_INPUT].getVoltage(c), 0.1f, 1.f);
			if (sync) {
				clock.restart();
				player.restart();
			}
			if (clockPulse)
				clock.pulse();

			double frequency = 0.0;
			float pitch = freqKnob;
			if (clocked) {
				if (clockPulse && player.running) {
					// Keep the cycle in step with the clock.
					double error = clock.expectedPhase(r) - player.phase;
					error -= std::round(error);
					if (std::fabs(error) > 1e-4)
						player.jump(clock.expectedPhase(r));
				}
				frequency = clock.frequency(r);
			}
			else {
				pitch = splinelab::clampValue(freqKnob + voiceVoltage(inputs[VOCT_INPUT], c), -20.f, 20.f);
				frequency = (vco ? SPLINELAB_VCO_BASE : 1.f) * dsp::exp2_taylor5(pitch);
				frequency = splinelab::clampValue(frequency, 0.0005, maxFrequency);
			}

			player.process(curveDsp, frequency * args.sampleTime, loop, args.sampleTime);

			float tension = knobPlusCv(params[TENSION_PARAM], inputs[TENSION_INPUT], c);
			float continuity = knobPlusCv(params[CONTINUITY_PARAM], inputs[CONTINUITY_INPUT], c);
			float bias = knobPlusCv(params[BIAS_PARAM], inputs[BIAS_INPUT], c);
			float level;
			if (levelVca) {
				// VCA: 0 V is silent, 10 V is the level of the knob.
				level = levelKnob * splinelab::clampValue(voiceVoltage(inputs[LEVEL_INPUT], c) / 10.f, 0.f, 1.f);
			}
			else {
				// The CV adds to the knob, the same as for the three knobs before it. 5 V = 100 %.
				level = splinelab::clampValue(levelKnob + voiceVoltage(inputs[LEVEL_INPUT], c) / 5.f, 0.f, 2.f);
			}

			float out;
			if (vco) {
				// Audio rate: four points for each sample, then a filter, to decrease aliasing.
				float points[splinelab::Decimator4::OVERSAMPLE];
				for (int k = 0; k < splinelab::Decimator4::OVERSAMPLE; ++k) {
					double p = player.start + player.moved * (k + 1) / splinelab::Decimator4::OVERSAMPLE;
					points[k] = splinelab::clip(level * curveDsp.eval(splinelab::wrapPhase(p), curveType, tension, continuity, bias), clipNow);
				}
				out = decimators[c].process(points);
			}
			else {
				out = splinelab::clip(level * curveDsp.eval(splinelab::wrapPhase(player.phase), curveType, tension, continuity, bias), clipNow);
			}

			float step = splinelab::quantize(player.stepY / splinelab::Y_LIMIT * stepVolts, scaleNow, rootNow);

			outputs[SPLINE_OUTPUT].setVoltage(splinelab::clampValue(splinelab::finiteOr(out, 0.f), -10.f, 10.f), c);
			outputs[STEP_OUTPUT].setVoltage(step, c);
			outputs[GATE_OUTPUT].setVoltage(player.gate ? 10.f : 0.f, c);
			outputs[EOC_OUTPUT].setVoltage(player.eoc ? 10.f : 0.f, c);

			// The display shows voice 1.
			if (c == 0) {
				shownPhase = player.running ? splinelab::wrapPhase(player.phase) : -1.f;
				shownTension = tension;
				shownContinuity = continuity;
				shownBias = bias;
				shownLevel = level;
				shownPitch = pitch;
				shownFrequency = (float) frequency;
				shownNode = player.running ? player.node : -1;
				shownGate = player.gate;
			}
		}

		outputs[SPLINE_OUTPUT].setChannels(voices);
		outputs[STEP_OUTPUT].setChannels(voices);
		outputs[GATE_OUTPUT].setChannels(voices);
		outputs[EOC_OUTPUT].setChannels(voices);
		shownClocked = clocked;
		shownVoices = voices;
	}

	json_t* dataToJson() override {
		splinelab::Curve curve = getCurve();
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_t* nodesJ = json_array();
		for (int i = 0; i < curve.count; ++i) {
			json_t* nodeJ = json_object();
			json_object_set_new(nodeJ, "x", json_real(curve.nodes[i].x));
			json_object_set_new(nodeJ, "y", json_real(curve.nodes[i].y));
			json_object_set_new(nodeJ, "gate", json_integer(curve.nodes[i].gate));
			json_array_append_new(nodesJ, nodeJ);
		}
		json_object_set_new(rootJ, "nodes", nodesJ);
		json_object_set_new(rootJ, "clip", json_integer(clipMode.load()));
		json_object_set_new(rootJ, "scale", json_integer(scale.load()));
		json_object_set_new(rootJ, "root", json_integer(root.load()));
		json_object_set_new(rootJ, "stepRange", json_integer(stepRange.load()));
		json_object_set_new(rootJ, "snap", json_boolean(snap.load()));
		json_object_set_new(rootJ, "grid", json_integer(grid.load()));
		json_object_set_new(rootJ, "levelCv", json_integer(levelCvMode.load()));
		return rootJ;
	}

	static int jsonInt(json_t* rootJ, const char* key, int fallback, int low, int high) {
		json_t* valueJ = json_object_get(rootJ, key);
		if (!valueJ || !json_is_number(valueJ))
			return fallback;
		return splinelab::clampValue((int) json_integer_value(valueJ), low, high);
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		json_t* nodesJ = json_object_get(rootJ, "nodes");
		if (nodesJ && json_is_array(nodesJ) && json_array_size(nodesJ) >= (size_t) splinelab::MIN_NODES) {
			splinelab::Curve curve;
			curve.count = (int) std::min(json_array_size(nodesJ), (size_t) splinelab::MAX_NODES);
			for (int i = 0; i < curve.count; ++i) {
				json_t* nodeJ = json_array_get(nodesJ, i);
				curve.set(i,
					(float) json_number_value(json_object_get(nodeJ, "x")),
					(float) json_number_value(json_object_get(nodeJ, "y")),
					jsonInt(nodeJ, "gate", splinelab::GATE_OFF, 0, splinelab::GATE_MODES - 1));
			}
			setCurve(curve);
		}
		clipMode = jsonInt(rootJ, "clip", splinelab::CLIP_HARD, 0, splinelab::CLIP_MODES - 1);
		scale = jsonInt(rootJ, "scale", 0, 0, splinelab::SCALE_COUNT - 1);
		root = jsonInt(rootJ, "root", 0, 0, 11);
		stepRange = jsonInt(rootJ, "stepRange", 0, 0, splinelab::STEP_RANGE_COUNT - 1);
		json_t* snapJ = json_object_get(rootJ, "snap");
		snap = snapJ && json_is_true(snapJ);
		grid = jsonInt(rootJ, "grid", 16, 2, 64);
		setLevelCvMode(jsonInt(rootJ, "levelCv", LEVEL_CV_ADD, 0, LEVEL_CV_MODES - 1));
	}
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

static const float SPLINELAB_COLUMN_X[5] = {28.f, 74.f, 120.f, 166.f, 212.f};
static const float SPLINELAB_KNOB_LABEL_Y = 192.f;
static const float SPLINELAB_KNOB_Y = 214.f;
static const float SPLINELAB_CV_LABEL_Y = 240.f;
static const float SPLINELAB_CV_Y = 259.f;
static const float SPLINELAB_SWITCH_X[3] = {44.f, 120.f, 196.f};
static const float SPLINELAB_SWITCH_LABEL_Y = 284.f;
static const float SPLINELAB_SWITCH_Y = 300.f;
static const float SPLINELAB_JACK_X[6] = {24.f, 62.f, 101.f, 139.f, 178.f, 216.f};
static const float SPLINELAB_JACK_LABEL_Y = 325.f;
static const float SPLINELAB_JACK_Y = 346.f;

struct SplineLabLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;

		// Plate behind the four outputs.
		epDrawOutputPlate(vg, colors.outputPlate, SPLINELAB_JACK_X[2], SPLINELAB_JACK_X[5], SPLINELAB_JACK_LABEL_Y);

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);
		nvgText(vg, box.size.x / 2.f, 20, "splinelab legacy", nullptr);
		nvgFontSize(vg, 10);
		static const char* const knobLabels[5] = {"FREQ", "TENS", "CONT", "BIAS", "LEVEL"};
		static const char* const cvLabels[5] = {"V/OCT", "CV", "CV", "CV", "CV"};
		for (int i = 0; i < 5; ++i) {
			nvgText(vg, SPLINELAB_COLUMN_X[i], SPLINELAB_KNOB_LABEL_Y, knobLabels[i], nullptr);
			nvgText(vg, SPLINELAB_COLUMN_X[i], SPLINELAB_CV_LABEL_Y, cvLabels[i], nullptr);
		}
		static const char* const switchLabels[3] = {"RANGE", "PLAY", "CURVE"};
		for (int i = 0; i < 3; ++i)
			nvgText(vg, SPLINELAB_SWITCH_X[i], SPLINELAB_SWITCH_LABEL_Y, switchLabels[i], nullptr);
		static const char* const jackLabels[6] = {"SYNC", "CLK", "GATE", "STEP", "EOC", "OUT"};
		for (int i = 0; i < 6; ++i)
			nvgText(vg, SPLINELAB_JACK_X[i], SPLINELAB_JACK_LABEL_Y, jackLabels[i], nullptr);
	}
};

struct SplineLabRangeSwitch : EpTextSwitch {
	SplineLabRangeSwitch() {
		labels = SPLINELAB_RANGE_LABELS;
		labelCount = 2;
	}
};
struct SplineLabPlaySwitch : EpTextSwitch {
	SplineLabPlaySwitch() {
		labels = SPLINELAB_PLAY_LABELS;
		labelCount = 2;
		browserIndex = 1;
	}
};
struct SplineLabCurveSwitch : EpTextSwitch {
	SplineLabCurveSwitch() {
		labels = SPLINELAB_CURVE_LABELS;
		labelCount = 3;
	}
};

// Knob with modulation marks, the same as on Hosking and Impulse. While a cable is connected to
// the CV input of the knob, a blue arc goes from the knob setting to the value in use
// (knob and voltage, voice 1), over a faint ring of the full travel.
struct SplineLabKnob : EpColorKnob {
	// The label is near the top of the knob, so the ring is near the knob.
	static constexpr float RING_GAP = 2.f;

	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		SplineLab* m = dynamic_cast<SplineLab*>(module);
		ParamQuantity* quantity = getParamQuantity();
		if (m && quantity) {
			int input = -1;
			float used = 0.f;
			switch (paramId) {
				case SplineLab::FREQ_PARAM:
					// With a clock, V/OCT has no effect.
					if (!m->shownClocked)
						input = SplineLab::VOCT_INPUT;
					used = m->shownPitch;
					break;
				case SplineLab::TENSION_PARAM: input = SplineLab::TENSION_INPUT; used = m->shownTension; break;
				case SplineLab::CONTINUITY_PARAM: input = SplineLab::CONTINUITY_INPUT; used = m->shownContinuity; break;
				case SplineLab::BIAS_PARAM: input = SplineLab::BIAS_INPUT; used = m->shownBias; break;
				case SplineLab::LEVEL_PARAM: input = SplineLab::LEVEL_INPUT; used = m->shownLevel; break;
				default: break;
			}
			if (input >= 0 && m->inputs[input].isConnected()) {
				float low = quantity->getMinValue();
				float high = quantity->getMaxValue();
				// The value in use can go past the end of the knob. The mark stops at the end.
				epDrawKnobModulation(args.vg, this,
					math::clamp((quantity->getValue() - low) / (high - low), 0.f, 1.f),
					math::clamp((used - low) / (high - low), 0.f, 1.f), RING_GAP);
			}
		}
#ifdef SPLINELAB_PREVIEW_MOD
		// Build with -DSPLINELAB_PREVIEW_MOD to see the modulation marks in a Rack screenshot (no module).
		else if (!m) {
			static const float previewUsed[5] = {0.62f, 0.85f, 0.2f, 0.5f, 1.f};
			epDrawKnobModulation(args.vg, this, 0.5f, previewUsed[math::clamp(paramId, 0, 4)], RING_GAP);
		}
#endif
	}
};

constexpr float SplineLabKnob::RING_GAP;

// Puts one Rack undo step on the history: the module before and after a change of the curve.
struct SplineLabUndo {
	ModuleWidget* widget = nullptr;
	json_t* before = nullptr;

	void begin(Widget* from, ModuleWidget* moduleWidget = nullptr) {
		cancel();
		widget = moduleWidget ? moduleWidget : from->getAncestorOfType<ModuleWidget>();
		if (widget && widget->module)
			before = widget->toJson();
	}
	void commit(const std::string& name) {
		if (!before || !widget || !widget->module) {
			cancel();
			return;
		}
		history::ModuleChange* change = new history::ModuleChange;
		change->name = name;
		change->moduleId = widget->module->id;
		change->oldModuleJ = before;
		change->newModuleJ = widget->toJson();
		before = nullptr;
		APP->history->push(change);
	}
	void cancel() {
		if (before)
			json_decref(before);
		before = nullptr;
	}
};

// The curve editor.
struct SplineLabDisplay : OpaqueWidget {
	SplineLab* module = nullptr;

	static constexpr float PAD_X = 9.f;
	static constexpr float PAD_TOP = 9.f;
	static constexpr float INFO_HEIGHT = 17.f;
	static constexpr float NODE_RADIUS = 3.6f;
	static constexpr float HIT_RADIUS = 9.f;

	int hoverNode = -1;
	int hoverButton = 0;  // -1 = the "-" button, +1 = the "+" button, 0 = none
	int dragNode = -1;
	bool dragChanged = false;
	Vec dragPos;
	Vec grabOffset;
	Vec lastPress;
	SplineLabUndo undo;

	~SplineLabDisplay() {
		undo.cancel();
	}

	float plotLeft() const { return PAD_X; }
	float plotRight() const { return box.size.x - PAD_X; }
	float plotTop() const { return PAD_TOP; }
	float plotBottom() const { return box.size.y - INFO_HEIGHT - 6.f; }

	Vec toPixel(float x, float y) const {
		return Vec(plotLeft() + x * (plotRight() - plotLeft()),
			plotTop() + (1.f - (y + splinelab::Y_LIMIT) / (2.f * splinelab::Y_LIMIT)) * (plotBottom() - plotTop()));
	}

	void fromPixel(Vec pos, float& x, float& y) const {
		x = (pos.x - plotLeft()) / (plotRight() - plotLeft());
		y = (1.f - (pos.y - plotTop()) / (plotBottom() - plotTop())) * 2.f * splinelab::Y_LIMIT - splinelab::Y_LIMIT;
	}

	// The "-" and "+" buttons in the information line. They change the number of nodes.
	static constexpr float BUTTON_WIDTH = 14.f;
	static constexpr float BUTTON_HEIGHT = 11.f;
	static constexpr float COUNT_WIDTH = 50.f;  // space for the text between the buttons

	bool inInfoLine(Vec pos) const {
		return pos.y >= box.size.y - INFO_HEIGHT - 1.f;
	}
	math::Rect buttonRect(int direction) const {
		float right = box.size.x - 6.f;
		float x = direction > 0 ? right - BUTTON_WIDTH : right - 2.f * BUTTON_WIDTH - COUNT_WIDTH;
		float y = box.size.y - INFO_HEIGHT / 2.f - 1.f - BUTTON_HEIGHT / 2.f;
		return math::Rect(Vec(x, y), Vec(BUTTON_WIDTH, BUTTON_HEIGHT));
	}
	// Gives -1 or +1 if `pos` is on a button, 0 if not. The area is larger than the drawing.
	int buttonAt(Vec pos) const {
		if (!inInfoLine(pos))
			return 0;
		for (int direction = -1; direction <= 1; direction += 2) {
			math::Rect r = buttonRect(direction).grow(Vec(3.f, 4.f));
			if (r.contains(pos))
				return direction;
		}
		return 0;
	}

	int nodeAt(const splinelab::Curve& curve, Vec pos) const {
		int best = -1;
		float bestDistance = HIT_RADIUS;
		for (int i = 0; i < curve.count; ++i) {
			float distance = toPixel(curve.nodes[i].x, curve.nodes[i].y).minus(pos).norm();
			if (distance < bestDistance) {
				bestDistance = distance;
				best = i;
			}
		}
		return best;
	}

	// ----- Mouse -----

	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS) {
			splinelab::Curve curve = module->getCurve();
			int hit = nodeAt(curve, e.pos);
			if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
				lastPress = e.pos;
				int button = hit < 0 ? buttonAt(e.pos) : 0;
				if (button != 0) {
					dragNode = -1;
					setCount(curve.count + button);
					e.consume(this);
					return;
				}
				dragNode = hit;
				dragPos = e.pos;
				if (hit >= 0)
					grabOffset = toPixel(curve.nodes[hit].x, curve.nodes[hit].y).minus(e.pos);
				e.consume(this);
				return;
			}
			if (e.button == GLFW_MOUSE_BUTTON_RIGHT && hit >= 0) {
				openNodeMenu(hit, curve);
				e.consume(this);
				return;
			}
		}
		OpaqueWidget::onButton(e);
	}

	void onDragStart(const DragStartEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || dragNode < 0 || !module)
			return;
		dragChanged = false;
		undo.begin(this);
	}

	void onDragMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || dragNode < 0 || !module)
			return;
		dragPos = dragPos.plus(e.mouseDelta.div(getAbsoluteZoom()));
		float x, y;
		fromPixel(dragPos.plus(grabOffset), x, y);
		// Cmd (Ctrl on Windows and Linux) changes the snap setting while you hold it.
		bool held = (APP->window->getMods() & RACK_MOD_MASK) & RACK_MOD_CTRL;
		if (module->snap.load() != held) {
			int divisions = module->grid.load();
			x = std::round(x * divisions) / divisions;
			int scale = module->scale.load();
			if (scale > 0) {
				// Snap to the notes that the STEP output can play.
				float range = splinelab::stepRangeVolts(module->stepRange.load());
				y = splinelab::clampValue(y, -splinelab::Y_LIMIT, splinelab::Y_LIMIT);
				y = splinelab::quantize(y / splinelab::Y_LIMIT * range, scale, module->root.load()) * splinelab::Y_LIMIT / range;
			}
			else {
				y = std::round(y * 2.f) / 2.f;
			}
		}
		splinelab::Curve curve = module->getCurve();
		if (dragNode >= curve.count)
			return;
		curve.move(dragNode, x, y);
		module->setCurve(curve);
		dragChanged = true;
	}

	void onDragEnd(const DragEndEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		if (dragNode >= 0 && dragChanged)
			undo.commit("move SplineLab node");
		else
			undo.cancel();
		dragNode = -1;
		dragChanged = false;
	}

	// Double-click a node to delete it. Double-click an empty area to add a node there.
	void onDoubleClick(const DoubleClickEvent& e) override {
		if (!module)
			return;
		splinelab::Curve curve = module->getCurve();
		int hit = nodeAt(curve, lastPress);
		if (hit < 0 && inInfoLine(lastPress)) {
			// Two fast clicks on a button. onButton did the work for each click.
			e.consume(this);
			return;
		}
		if (hit >= 0) {
			deleteNode(hit);
		}
		else {
			float x, y;
			fromPixel(lastPress, x, y);
			if (x < -0.02f || x > 1.02f || y < -splinelab::Y_LIMIT - 0.5f || y > splinelab::Y_LIMIT + 0.5f)
				return;
			undo.begin(this);
			if (curve.add(x, y, splinelab::GATE_TRIGGER) >= 0) {
				module->setCurve(curve);
				undo.commit("add SplineLab node");
			}
			else {
				undo.cancel();
			}
		}
		e.consume(this);
	}

	void onHover(const HoverEvent& e) override {
		if (module && dragNode < 0) {
			hoverNode = nodeAt(module->getCurve(), e.pos);
			hoverButton = hoverNode < 0 ? buttonAt(e.pos) : 0;
		}
		OpaqueWidget::onHover(e);
	}

	void onLeave(const LeaveEvent& e) override {
		hoverNode = -1;
		hoverButton = 0;
		OpaqueWidget::onLeave(e);
	}

	void deleteNode(int index) {
		splinelab::Curve curve = module->getCurve();
		undo.begin(this);
		if (curve.remove(index)) {
			module->setCurve(curve);
			undo.commit("delete SplineLab node");
		}
		else {
			undo.cancel();
		}
		// The node numbers changed, so stop the drag and the highlight.
		hoverNode = -1;
		dragNode = -1;
	}

	// Adds or removes nodes until there are `target` nodes. New nodes go on the curve that
	// the display shows, in the widest space. The node with the least space goes first.
	void setCount(int target) {
		if (!module)
			return;
		splinelab::Curve curve = module->getCurve();
		target = splinelab::clampValue(target, splinelab::MIN_NODES, splinelab::MAX_NODES);
		if (target == curve.count)
			return;
		undo.begin(this);
		curve.setCount(target, (int) std::round(module->params[SplineLab::CURVE_PARAM].getValue()),
			module->shownTension, module->shownContinuity, module->shownBias);
		module->setCurve(curve);
		undo.commit("change number of SplineLab nodes");
		hoverNode = -1;
		dragNode = -1;
	}

	void spaceEvenly() {
		if (!module)
			return;
		splinelab::Curve curve = module->getCurve();
		undo.begin(this);
		curve.spaceEvenly();
		module->setCurve(curve);
		undo.commit("space SplineLab nodes evenly");
		hoverNode = -1;
		dragNode = -1;
	}

	void setGate(int index, int mode) {
		splinelab::Curve curve = module->getCurve();
		if (index >= curve.count)
			return;
		undo.begin(this);
		module->changeGate(index, mode);
		undo.commit("change SplineLab node gate");
	}

	void openNodeMenu(int index, const splinelab::Curve& curve) {
		ui::Menu* menu = createMenu();
		menu->addChild(createMenuLabel(string::f("Node %d of %d", index + 1, curve.count)));
		menu->addChild(createMenuLabel(string::f("Time %.1f %%, %+.2f V", curve.nodes[index].x * 100.f, curve.nodes[index].y)));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("GATE output at this node"));
		for (int mode = 0; mode < splinelab::GATE_MODES; ++mode) {
			static const char* const hints[splinelab::GATE_MODES] = {"", "short pulse", "high until the next node"};
			menu->addChild(createCheckMenuItem(splinelab::gateModeName(mode), hints[mode],
				[=]() { return module->getCurve().nodes[index].gate == mode; },
				[=]() { setGate(index, mode); }));
		}
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Delete node", "double-click", [=]() { deleteNode(index); },
			curve.count <= splinelab::MIN_NODES));
	}

	// ----- Drawing -----

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
		Widget::draw(args);
	}

	// The curve is on the light layer, so it stays bright when the room lights are low.
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawCurve(args);
		Widget::drawLayer(args, layer);
	}

	void line(NVGcontext* vg, Vec a, Vec b, NVGcolor color, float width) {
		nvgBeginPath(vg);
		nvgMoveTo(vg, a.x, a.y);
		nvgLineTo(vg, b.x, b.y);
		nvgStrokeColor(vg, color);
		nvgStrokeWidth(vg, width);
		nvgStroke(vg);
	}

	static std::string frequencyText(float hz) {
		if (hz < 0.1f)
			return string::f("%.3f HZ", hz);
		if (hz < 10.f)
			return string::f("%.2f HZ", hz);
		if (hz < 1000.f)
			return string::f("%.1f HZ", hz);
		return string::f("%.0f HZ", hz);
	}

	void drawCurve(const DrawArgs& args) {
		NVGcontext* vg = args.vg;
		const auto& ink = epDisplayInk(module);
		// With no module (module browser), show the default settings.
		splinelab::Curve curve;
		int curveType = splinelab::CURVE_SPLINE;
		float tension = 0.f, continuity = 0.f, bias = 0.f, level = 1.f, phase = -1.f, frequency = 1.f;
		int clipMode = splinelab::CLIP_HARD, scale = 0, root = 0, stepRange = 0, playNode = -1, grid = 16;
		bool clocked = false, gate = false, snap = false;
		int voices = 1;
		int ratioIndex = splinelab::RATIO_UNITY;
		if (module) {
			curve = module->getCurve();
			curveType = (int) std::round(module->params[SplineLab::CURVE_PARAM].getValue());
			tension = module->shownTension;
			continuity = module->shownContinuity;
			bias = module->shownBias;
			level = module->shownLevel;
			phase = module->shownPhase;
			frequency = module->shownFrequency;
			clipMode = module->clipMode.load();
			scale = module->scale.load();
			root = module->root.load();
			stepRange = module->stepRange.load();
			playNode = module->shownNode;
			gate = module->shownGate;
			clocked = module->shownClocked;
			voices = module->shownVoices;
			snap = module->snap.load();
			grid = module->grid.load();
			ratioIndex = SplineLab::ratioIndex(module->params[SplineLab::FREQ_PARAM].getValue());
			// In VCO range the playhead and the gate flash move too fast to be useful, so hide them.
			if (module->params[SplineLab::RANGE_PARAM].getValue() > 0.5f) {
				phase = -1.f;
				gate = false;
			}
		}
		const float left = plotLeft(), right = plotRight(), top = plotTop(), bottom = plotBottom();

		// Grid: quarters of the cycle, and 0 V, +-2.5 V, +-5 V.
		for (int i = 0; i <= 4; ++i) {
			float x = left + (right - left) * i / 4.f;
			line(vg, Vec(x, top), Vec(x, bottom), nvgRGBA(128, 136, 131, i % 4 == 0 ? 70 : 38), 0.6f);
			float y = top + (bottom - top) * i / 4.f;
			line(vg, Vec(left, y), Vec(right, y), nvgRGBA(128, 136, 131, i == 2 ? 110 : (i % 4 == 0 ? 70 : 38)), 0.6f);
		}
		if (snap) {
			float zero = toPixel(0.f, 0.f).y;
			for (int i = 0; i <= grid; ++i) {
				float x = left + (right - left) * i / grid;
				line(vg, Vec(x, zero - 2.5f), Vec(x, zero + 2.5f), nvgRGBA(128, 136, 131, 150), 0.6f);
			}
		}

		// The curve as it comes out of OUT, with the level of the LEVEL knob and its CV.
		nvgSave(vg);
		nvgIntersectScissor(vg, left - 4.f, top - 4.f, right - left + 8.f, bottom - top + 8.f);
		const int points = 2 * (int) (right - left);
		nvgBeginPath(vg);
		for (int i = 0; i <= points; ++i) {
			float p = std::min((float) i / points, 0.99999f);
			float volts = splinelab::clip(level * curve.eval(p, curveType, tension, continuity, bias), clipMode);
			Vec pos = toPixel((float) i / points, volts);
			if (i == 0)
				nvgMoveTo(vg, pos.x, pos.y);
			else
				nvgLineTo(vg, pos.x, pos.y);
		}
		nvgLineJoin(vg, NVG_ROUND);
		nvgStrokeColor(vg, ink.bright);
		nvgStrokeWidth(vg, 1.4f);
		nvgStroke(vg);

		// Playhead.
		if (phase >= 0.f) {
			float x = left + phase * (right - left);
			line(vg, Vec(x, top), Vec(x, bottom), nvgTransRGBA(nvgLerpRGBA(ink.bright, nvgRGB(255, 255, 255), 0.6f), 150), 0.9f);
			float volts = splinelab::clip(level * curve.eval(phase, curveType, tension, continuity, bias), clipMode);
			Vec pos = toPixel(phase, volts);
			nvgBeginPath(vg);
			nvgCircle(vg, pos.x, pos.y, 2.2f);
			nvgFillColor(vg, nvgLerpRGBA(ink.bright, nvgRGB(255, 255, 255), 0.6f));
			nvgFill(vg);
		}
		nvgRestore(vg);

		// Node shape identifies the gate mode in every display colour.
		int marked = dragNode >= 0 ? dragNode : hoverNode;
		for (int i = 0; i < curve.count; ++i) {
			Vec pos = toPixel(curve.nodes[i].x, curve.nodes[i].y);
			int mode = curve.nodes[i].gate;
			if (i == marked) {
				nvgBeginPath(vg);
				nvgCircle(vg, pos.x, pos.y, NODE_RADIUS + 3.f);
				nvgStrokeColor(vg, nvgRGBA(240, 240, 240, 200));
				nvgStrokeWidth(vg, 1.f);
				nvgStroke(vg);
			}
			nvgBeginPath(vg);
			if (mode == splinelab::GATE_HOLD)
				nvgRect(vg, pos.x - NODE_RADIUS, pos.y - NODE_RADIUS, 2.f * NODE_RADIUS, 2.f * NODE_RADIUS);
			else
				nvgCircle(vg, pos.x, pos.y, NODE_RADIUS);
			nvgFillColor(vg, mode == splinelab::GATE_OFF ? SPLINELAB_LCD : ink.bright);
			nvgFill(vg);
			nvgStrokeColor(vg, i == playNode && gate ? nvgRGB(255, 255, 255) : ink.bright);
			nvgStrokeWidth(vg, 1.3f);
			nvgStroke(vg);
		}

		// Information line.
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		float textY = box.size.y - INFO_HEIGHT / 2.f - 1.f;
		line(vg, Vec(5.f, box.size.y - INFO_HEIGHT - 1.f), Vec(box.size.x - 5.f, box.size.y - INFO_HEIGHT - 1.f), nvgRGB(58, 64, 60), 0.6f);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.bright);
		std::string rate = clocked ? std::string("CLK ") + splinelab::ratio(ratioIndex).label : frequencyText(frequency);
		// With more than one voice, show the number of voices. The rate is that of voice 1.
		bool nodeInfo = marked >= 0 && marked < curve.count;
		if (voices > 1 && !nodeInfo)
			rate += string::f("  POLY %d", voices);
		nvgText(vg, 7.f, textY, rate.c_str(), nullptr);

		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		std::string info;
		if (nodeInfo) {
			static const char* const gateText[splinelab::GATE_MODES] = {"OFF", "TRIG", "GATE"};
			const splinelab::Node& node = curve.nodes[marked];
			info = string::f("%d  T %.3f  %+.2f V  %s", marked + 1, node.x, node.y, gateText[node.gate]);
			if (scale > 0) {
				float volts = node.y / splinelab::Y_LIMIT * splinelab::stepRangeVolts(stepRange);
				info += "  " + splinelab::voltsToNote(splinelab::quantize(volts, scale, root));
			}
			nvgFillColor(vg, nvgLerpRGBA(ink.bright, nvgRGB(255, 255, 255), 0.6f));
		}
		else {
			// Number of nodes, with a "-" and a "+" button.
			for (int direction = -1; direction <= 1; direction += 2) {
				math::Rect r = buttonRect(direction);
				bool possible = direction > 0 ? curve.count < splinelab::MAX_NODES : curve.count > splinelab::MIN_NODES;
				bool lit = possible && module && hoverButton == direction;
				NVGcolor color = !possible ? nvgRGB(58, 64, 60) : lit ? nvgRGB(240, 240, 240) : ink.bright;
				nvgBeginPath(vg);
				nvgRoundedRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y, 2.f);
				if (lit) {
					nvgFillColor(vg, nvgTransRGBA(ink.bright, 50));
					nvgFill(vg);
				}
				nvgStrokeColor(vg, color);
				nvgStrokeWidth(vg, 0.8f);
				nvgStroke(vg);
				// Draw the signs as lines: they are sharper than the font at this size.
				Vec c = r.getCenter();
				line(vg, Vec(c.x - 3.f, c.y), Vec(c.x + 3.f, c.y), color, 1.2f);
				if (direction > 0)
					line(vg, Vec(c.x, c.y - 3.f), Vec(c.x, c.y + 3.f), color, 1.2f);
			}
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, ink.bright);
			info = string::f("%d NODES", curve.count);
			nvgText(vg, buttonRect(1).pos.x - COUNT_WIDTH / 2.f, textY, info.c_str(), nullptr);
			return;
		}
		nvgText(vg, box.size.x - 7.f, textY, info.c_str(), nullptr);
	}
};

constexpr float SplineLabDisplay::PAD_X;
constexpr float SplineLabDisplay::PAD_TOP;
constexpr float SplineLabDisplay::INFO_HEIGHT;
constexpr float SplineLabDisplay::NODE_RADIUS;
constexpr float SplineLabDisplay::HIT_RADIUS;
constexpr float SplineLabDisplay::BUTTON_WIDTH;
constexpr float SplineLabDisplay::BUTTON_HEIGHT;
constexpr float SplineLabDisplay::COUNT_WIDTH;

struct SplineLabWidget : EpModuleWidget {
	SplineLabDisplay* display = nullptr;

	SplineLabWidget(SplineLab* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SplineLab.svg")));

		SplineLabLabels* labels = new SplineLabLabels;
		labels->box.size = box.size;
		addChild(labels);

		display = new SplineLabDisplay;
		display->module = module;
		display->box.pos = Vec(10, 34);
		display->box.size = Vec(220, 146);
		addChild(display);

		static const int knobParams[5] = {SplineLab::FREQ_PARAM, SplineLab::TENSION_PARAM, SplineLab::CONTINUITY_PARAM, SplineLab::BIAS_PARAM, SplineLab::LEVEL_PARAM};
		static const int cvInputs[5] = {SplineLab::VOCT_INPUT, SplineLab::TENSION_INPUT, SplineLab::CONTINUITY_INPUT, SplineLab::BIAS_INPUT, SplineLab::LEVEL_INPUT};
		for (int i = 0; i < 5; ++i) {
			addParam(createParamCentered<SplineLabKnob>(Vec(SPLINELAB_COLUMN_X[i], SPLINELAB_KNOB_Y), module, knobParams[i]));
			addInput(createInputCentered<EpInputJack>(Vec(SPLINELAB_COLUMN_X[i], SPLINELAB_CV_Y), module, cvInputs[i]));
		}

		addParam(createParamCentered<SplineLabRangeSwitch>(Vec(SPLINELAB_SWITCH_X[0], SPLINELAB_SWITCH_Y), module, SplineLab::RANGE_PARAM));
		addParam(createParamCentered<SplineLabPlaySwitch>(Vec(SPLINELAB_SWITCH_X[1], SPLINELAB_SWITCH_Y), module, SplineLab::LOOP_PARAM));
		addParam(createParamCentered<SplineLabCurveSwitch>(Vec(SPLINELAB_SWITCH_X[2], SPLINELAB_SWITCH_Y), module, SplineLab::CURVE_PARAM));

		addInput(createInputCentered<EpInputJack>(Vec(SPLINELAB_JACK_X[0], SPLINELAB_JACK_Y), module, SplineLab::SYNC_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(SPLINELAB_JACK_X[1], SPLINELAB_JACK_Y), module, SplineLab::CLOCK_INPUT));
		static const int outputIds[4] = {SplineLab::GATE_OUTPUT, SplineLab::STEP_OUTPUT, SplineLab::EOC_OUTPUT, SplineLab::SPLINE_OUTPUT};
		for (int i = 0; i < 4; ++i)
			addOutput(createOutputCentered<EpOutputJack>(Vec(SPLINELAB_JACK_X[i + 2], SPLINELAB_JACK_Y), module, outputIds[i]));
		epAddScrews(this);
	}

	// Loads a ready-made shape, as one Rack undo step. -1 = random nodes.
	void loadShape(SplineLab* m, int shape) {
		SplineLabUndo undo;
		undo.begin(this, this);
		splinelab::Curve curve;
		if (shape < 0) {
			unsigned int state = random::u32();
			curve.randomize(state);
		}
		else {
			curve.setShape(shape);
			m->params[SplineLab::CURVE_PARAM].setValue((float) splinelab::shapeCurveType(shape));
		}
		m->setCurve(curve);
		undo.commit("load SplineLab shape");
	}

	void appendContextMenu(Menu* menu) override {
		SplineLab* m = dynamic_cast<SplineLab*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Load shape", "", [=](Menu* submenu) {
			for (int shape = 0; shape < splinelab::SHAPE_COUNT; ++shape)
				submenu->addChild(createMenuItem(splinelab::shapeName(shape), "", [=]() { loadShape(m, shape); }));
			submenu->addChild(new MenuSeparator);
			submenu->addChild(createMenuItem("Random", "", [=]() { loadShape(m, -1); }));
		}));
		menu->addChild(createSubmenuItem("Number of nodes", string::f("%d", m->getCurve().count), [=](Menu* submenu) {
			for (int count = splinelab::MIN_NODES; count <= splinelab::MAX_NODES; ++count)
				submenu->addChild(createCheckMenuItem(string::f("%d", count), "",
					[=]() { return m->getCurve().count == count; },
					[=]() { display->setCount(count); }));
		}));
		menu->addChild(createMenuItem("Space nodes evenly in time", "", [=]() { display->spaceEvenly(); }));

		std::vector<std::string> clipLabels;
		for (int i = 0; i < splinelab::CLIP_MODES; ++i)
			clipLabels.push_back(splinelab::clipModeName(i));
		menu->addChild(createIndexSubmenuItem("Clipping (above 5 V)", clipLabels,
			[=]() { return (size_t) m->clipMode.load(); },
			[=](size_t index) { m->clipMode = (int) index; }));
		menu->addChild(createIndexSubmenuItem("LEVEL CV input",
			{"Adds to the knob (5 V = 100 %)", "VCA (0 V = silent, 10 V = knob level)"},
			[=]() { return (size_t) m->levelCvMode.load(); },
			[=](size_t index) { m->setLevelCvMode((int) index); }));

		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("STEP output range",
			{"-1 V to +1 V (2 octaves)", "-2 V to +2 V (4 octaves)", "-5 V to +5 V (10 octaves)"},
			[=]() { return (size_t) m->stepRange.load(); },
			[=](size_t index) { m->stepRange = (int) index; }));
		std::vector<std::string> scaleLabels;
		for (int i = 0; i < splinelab::SCALE_COUNT; ++i)
			scaleLabels.push_back(splinelab::scaleDefinition(i).name);
		menu->addChild(createIndexSubmenuItem("STEP quantizer scale", scaleLabels,
			[=]() { return (size_t) m->scale.load(); },
			[=](size_t index) { m->scale = (int) index; }));
		std::vector<std::string> rootLabels;
		for (int i = 0; i < 12; ++i)
			rootLabels.push_back(splinelab::noteName(i));
		menu->addChild(createIndexSubmenuItem("STEP quantizer root note", rootLabels,
			[=]() { return (size_t) m->root.load(); },
			[=](size_t index) { m->root = (int) index; }));

		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Snap nodes to grid", RACK_MOD_CTRL_NAME "+drag",
			[=]() { return m->snap.load(); },
			[=](bool on) { m->snap = on; }));
		menu->addChild(createSubmenuItem("Grid divisions", string::f("%d", m->grid.load()), [=](Menu* submenu) {
			for (int divisions : SplineLab::gridChoices()) {
				submenu->addChild(createCheckMenuItem(string::f("%d", divisions), "",
					[=]() { return m->grid.load() == divisions; },
					[=]() { m->grid = divisions; }));
			}
		}));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

void SplineLab::configureCurveCommands() {
	Labels shapes, nodes, counts = {"No change"};  // 0 idle, 1 invalid, 2–16 actual count
	for (int i = 0; i < splinelab::SHAPE_COUNT; ++i) shapes.emplace_back(splinelab::shapeName(i));
	shapes.push_back("Random");
	for (int i = 1; i <= splinelab::MAX_NODES; ++i) nodes.push_back(string::f("Node %d", i));
	for (int n = splinelab::MIN_NODES; n <= splinelab::MAX_NODES; ++n) counts.push_back(std::to_string(n));
	// Use the editor so a reduction in node count is undoable with its original positions.
	menuCommand("Load shape", shapes, [this](ModuleWidget* w, int v) {
		static_cast<SplineLabWidget*>(w)->loadShape(this, v > splinelab::SHAPE_COUNT ? -1 : v - 1);
	});
	menuCommand("Number of nodes", counts, [](ModuleWidget* w, int v) {
		if (v >= splinelab::MIN_NODES) static_cast<SplineLabWidget*>(w)->display->setCount(v);
	});
	menuCommand("Space nodes evenly in time", {"Space"}, [](ModuleWidget* w, int) {
		static_cast<SplineLabWidget*>(w)->display->spaceEvenly();
	});
	menuCommand("Delete node", nodes, [this](ModuleWidget* w, int v) {
		if (v <= getCurve().count) static_cast<SplineLabWidget*>(w)->display->deleteNode(v - 1);
	});
}

Model* modelSplineLab = createModel<SplineLab, SplineLabWidget>("SplineLab");
