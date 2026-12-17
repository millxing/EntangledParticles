#include "plugin.hpp"
#include "EpUi.hpp"
#include "ImpulseCore.hpp"

#include <array>
#include <atomic>

// Impulse: polyphonic attack-decay envelope with a VCA.
// A trigger starts a cycle: the level goes up to the velocity, then down to zero.
// ENV gives the envelope. OUT gives the IN signal multiplied by the envelope.
// The number of voices is the number of channels at TRIG.
// The engine is in ImpulseCore.hpp.

static const float IMPULSE_DEFAULT_ATTACK = 0.f;  // 1 ms
static const float IMPULSE_DEFAULT_DECAY = std::log(0.300f / impulse::DECAY_MIN_TIME) / std::log(impulse::MAX_TIME / impulse::DECAY_MIN_TIME);
static const float IMPULSE_DEFAULT_SHAPE = 0.5f;
static constexpr std::array<float, 3> IMPULSE_ENV_PEAKS = {{2.5f, 5.f, 10.f}};
static constexpr int IMPULSE_DEFAULT_ENV_RANGE = 2;

struct Impulse : EpDisplayModule {
	enum ParamId {
		ATTACK_PARAM,
		DECAY_PARAM,
		SHAPE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		ATTACK_INPUT,
		DECAY_INPUT,
		TRIG_INPUT,
		VEL_INPUT,
		IN_INPUT,
		SHAPE_INPUT,  // at the end, so the cables of older patches stay on their jacks
		INPUTS_LEN
	};
	enum OutputId {
		EOC_OUTPUT,
		ENV_OUTPUT,
		OUT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// Settings of the right-click menu.
	std::atomic<bool> loop{false};    // a new cycle starts at the end of each cycle
	std::atomic<bool> monophonic{false};
	std::atomic<bool> sumOut{false};  // OUT gives the sum of all voices on one channel
	std::atomic<int> envRange{IMPULSE_DEFAULT_ENV_RANGE};

	// Each voice has its own curves, because the SHAPE CV can be polyphonic.
	impulse::Shape shapes[impulse::MAX_VOICES];
	float shapeUsed[impulse::MAX_VOICES];  // SHAPE value (knob + CV) of the curves in `shapes`
	impulse::Voice voices[impulse::MAX_VOICES];
	impulse::Trigger triggers[impulse::MAX_VOICES];
	int voiceCount = 1;
	int monoChannel = 0;  // TRIG channel of the last trigger, in monophonic mode

	// Values for the display (voice 1, with the CV).
	float shownAttack = impulse::attackSeconds(IMPULSE_DEFAULT_ATTACK);
	float shownDecay = impulse::decaySeconds(IMPULSE_DEFAULT_DECAY);
	// For the marks around the knobs: knob + CV of voice 1 (0 to 1), and if a CV cable is connected.
	float usedAttackKnob = IMPULSE_DEFAULT_ATTACK;
	float usedDecayKnob = IMPULSE_DEFAULT_DECAY;
	float usedShapeKnob = IMPULSE_DEFAULT_SHAPE;
	std::atomic<bool> attackModulated{false};
	std::atomic<bool> decayModulated{false};
	std::atomic<bool> shapeModulated{false};

	Impulse() {
		// Preserve the original Loop switch at ID 3.
		menuToggle("Loop", loop);
		menuToggle("Monophonic", monophonic);
		menuToggle("Sum OUT to mono", sumOut);
		menuChoice("ENV output range", envRange, {"0–2.5 V", "0–5 V", "0–10 V"});
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < impulse::MAX_VOICES; ++i)
			shapeUsed[i] = IMPULSE_DEFAULT_SHAPE;
		// The time knobs show milliseconds: minimum x (maximum / minimum)^knob.
		configParam(ATTACK_PARAM, 0.f, 1.f, IMPULSE_DEFAULT_ATTACK, "Attack", " ms",
			impulse::MAX_TIME / impulse::ATTACK_MIN_TIME, 1000.f * impulse::ATTACK_MIN_TIME);
		configParam(DECAY_PARAM, 0.f, 1.f, IMPULSE_DEFAULT_DECAY, "Decay", " ms",
			impulse::MAX_TIME / impulse::DECAY_MIN_TIME, 1000.f * impulse::DECAY_MIN_TIME);
		configParam(SHAPE_PARAM, 0.f, 1.f, IMPULSE_DEFAULT_SHAPE, "Shape (0 = almost linear, 1 = exponential)");
		getParamQuantity(ATTACK_PARAM)->description = "With a high SHAPE, the stage is shorter than this time. The display shows the real time.";
		getParamQuantity(DECAY_PARAM)->description = "With a high SHAPE, the stage is shorter than this time. The display shows the real time.";

		configInput(ATTACK_INPUT, "Attack CV (adds to the knob; 10 V = full range)");
		configInput(DECAY_INPUT, "Decay CV (adds to the knob; 10 V = full range)");
		configInput(TRIG_INPUT, "Trigger (the number of channels sets the number of voices)");
		configInput(VEL_INPUT, "Velocity (0 V to 10 V sets the peak; no cable = 10 V)");
		configInput(IN_INPUT, "Audio");
		configInput(SHAPE_INPUT, "Shape CV (adds to the knob; 10 V = full range)");

		configOutput(EOC_OUTPUT, "End of cycle");
		configOutput(ENV_OUTPUT, "Envelope");
		configOutput(OUT_OUTPUT, "Audio (IN multiplied by the envelope)");

		configBypass(IN_INPUT, OUT_OUTPUT);
	}

	void onReset() override {
		EpDisplayModule::onReset();
		loop = false;
		monophonic = false;
		sumOut = false;
		envRange = IMPULSE_DEFAULT_ENV_RANGE;
		for (int i = 0; i < impulse::MAX_VOICES; ++i) {
			voices[i].reset();
			triggers[i] = impulse::Trigger();
		}
		monoChannel = 0;
	}

	// Time knob plus CV (0 to 1) to seconds. Quicker than impulse::knobToSeconds, for the audio thread.
	static float seconds(float knob, float minTime) {
		return minTime * dsp::exp2_taylor5(impulse::clampValue(knob, 0.f, 1.f) * std::log2(impulse::MAX_TIME / minTime));
	}

	// Knob plus CV of one voice, in knob units (0 to 1). 10 V moves the value through the full range.
	static float knobPlusCv(float knob, Input& input, int channel) {
		return impulse::clampValue(knob + impulse::finiteOr(input.getPolyVoltage(channel), 0.f) / 10.f, 0.f, 1.f);
	}

	void process(const ProcessArgs& args) override {
		bool loop = this->loop.load(std::memory_order_relaxed);
		bool mono = monophonic.load(std::memory_order_relaxed);
		bool sum = sumOut.load(std::memory_order_relaxed);
		float envPeak = IMPULSE_ENV_PEAKS[envRange.load(std::memory_order_relaxed)];
		float mix = 0.f;

		Input& trig = inputs[TRIG_INPUT];
		int trigChannels = trig.getChannels();
		int count = mono ? 1 : std::max(1, trigChannels);
		for (int v = count; v < voiceCount; ++v)
			voices[v].reset();
		voiceCount = count;

		// Read all 16 channels: a channel with no signal goes low, so its next pulse is a trigger.
		bool fired[impulse::MAX_VOICES];
		for (int c = 0; c < impulse::MAX_VOICES; ++c)
			fired[c] = triggers[c].process(c < trigChannels ? impulse::finiteOr(trig.getVoltage(c), 0.f) : 0.f);
		if (mono) {
			// One voice: a trigger on any channel starts it.
			bool any = false;
			for (int c = trigChannels - 1; c >= 0; --c) {
				if (fired[c]) {
					any = true;
					monoChannel = c;
				}
			}
			fired[0] = any;
		}

		Input& velocityIn = inputs[VEL_INPUT];
		Input& audioIn = inputs[IN_INPUT];
		bool velocityPatched = velocityIn.isConnected();
		bool attackPatched = inputs[ATTACK_INPUT].isConnected();
		bool decayPatched = inputs[DECAY_INPUT].isConnected();
		bool shapePatched = inputs[SHAPE_INPUT].isConnected();
		float attackKnob = params[ATTACK_PARAM].getValue();
		float decayKnob = params[DECAY_PARAM].getValue();
		float shapeKnob = impulse::clampValue(params[SHAPE_PARAM].getValue(), 0.f, 1.f);
		float attack = seconds(attackKnob, impulse::ATTACK_MIN_TIME);
		float decay = seconds(decayKnob, impulse::DECAY_MIN_TIME);
		attackModulated = attackPatched;
		decayModulated = decayPatched;
		shapeModulated = shapePatched;
		// With a cable, the loop below sets the value of voice 1 (one write, so the panel never sees a wrong value).
		if (!attackPatched)
			usedAttackKnob = attackKnob;
		if (!decayPatched)
			usedDecayKnob = decayKnob;

		for (int v = 0; v < count; ++v) {
			float velocity = 1.f;
			if (velocityPatched) {
				float volts = velocityIn.getPolyVoltage(mono ? monoChannel : v);
				velocity = impulse::clampValue(impulse::finiteOr(volts, 10.f) / 10.f, 0.f, 1.f);
			}
			if (fired[v])
				voices[v].trigger(velocity);

			if (attackPatched) {
				float used = knobPlusCv(attackKnob, inputs[ATTACK_INPUT], v);
				attack = seconds(used, impulse::ATTACK_MIN_TIME);
				if (v == 0)
					usedAttackKnob = used;
			}
			if (decayPatched) {
				float used = knobPlusCv(decayKnob, inputs[DECAY_INPUT], v);
				decay = seconds(used, impulse::DECAY_MIN_TIME);
				if (v == 0)
					usedDecayKnob = used;
			}
			if (v == 0) {
				shownAttack = attack;
				shownDecay = decay;
			}
			// The curves are calculated again only when the SHAPE value of this voice changes.
			float shape = shapePatched ? knobPlusCv(shapeKnob, inputs[SHAPE_INPUT], v) : shapeKnob;
			if (shape != shapeUsed[v]) {
				shapeUsed[v] = shape;
				shapes[v].set(shape);
			}
			if (v == 0)
				usedShapeKnob = shape;
			voices[v].process(shapes[v], attack, decay, args.sampleTime, loop, velocity);

			// With one voice, a polyphonic audio signal is mixed to one channel.
			float in = count == 1 ? audioIn.getVoltageSum() : audioIn.getPolyVoltage(v);
			float level = voices[v].level;
			outputs[EOC_OUTPUT].setVoltage(voices[v].eoc ? 10.f : 0.f, v);
			outputs[ENV_OUTPUT].setVoltage(envPeak * level, v);
			float out = impulse::finiteOr(in, 0.f) * level;
			mix += out;
			if (!sum)
				outputs[OUT_OUTPUT].setVoltage(out, v);
		}
		// With the sum on, OUT gives all the voices on one channel, with no change of level (as the VCV Sum module).
		if (sum)
			outputs[OUT_OUTPUT].setVoltage(mix, 0);
		outputs[EOC_OUTPUT].setChannels(count);
		outputs[ENV_OUTPUT].setChannels(count);
		outputs[OUT_OUTPUT].setChannels(sum ? 1 : count);
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "loop", json_boolean(loop.load()));
		json_object_set_new(rootJ, "monophonic", json_boolean(monophonic.load()));
		json_object_set_new(rootJ, "sumOut", json_boolean(sumOut.load()));
		json_object_set_new(rootJ, "envRange", json_integer(envRange.load()));
		return rootJ;
	}

	// In the first version, Loop was a switch on the panel (parameter 3). A patch from that version keeps its setting.
	void paramsFromJson(json_t* rootJ) override {
		Module::paramsFromJson(rootJ);
		loopFromOldParams(rootJ);
	}
	void loopFromOldParams(json_t* rootJ) {
		size_t i;
		json_t* paramJ;
		json_array_foreach(rootJ, i, paramJ) {
			json_t* idJ = json_object_get(paramJ, "id");
			json_t* valueJ = json_object_get(paramJ, "value");
			if (idJ && valueJ && json_integer_value(idJ) == 3)
				loop = json_number_value(valueJ) > 0.5;
		}
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		// No "loop" key: a patch from the first version. The setting from paramsFromJson stays.
		json_t* loopJ = json_object_get(rootJ, "loop");
		if (loopJ)
			loop = json_is_true(loopJ);
		json_t* monoJ = json_object_get(rootJ, "monophonic");
		monophonic = monoJ && json_is_true(monoJ);
		json_t* sumJ = json_object_get(rootJ, "sumOut");
		sumOut = sumJ && json_is_true(sumJ);
		json_t* envRangeJ = json_object_get(rootJ, "envRange");
		json_int_t range = json_integer_value(envRangeJ);
		envRange = json_is_integer(envRangeJ) && range >= 0 && range < static_cast<json_int_t>(IMPULSE_ENV_PEAKS.size())
			? static_cast<int>(range) : IMPULSE_DEFAULT_ENV_RANGE;
	}
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

static const float IMPULSE_COLUMN_X[3] = {22.f, 60.f, 98.f};
static const float IMPULSE_LABEL_Y[3] = {134.f, 196.f, 258.f};
static const float IMPULSE_CONTROL_Y[3] = {156.f, 218.f, 280.f};
static const float IMPULSE_OUT_LABEL_Y = 325.f;
static const float IMPULSE_OUT_Y = 346.f;

struct ImpulseLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;

		// Plate behind the three outputs.
		epDrawOutputPlate(vg, colors.outputPlate, IMPULSE_COLUMN_X[0], IMPULSE_COLUMN_X[2], IMPULSE_OUT_LABEL_Y);

		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, box.size.x / 2.f, 29, "impulse", nullptr);  // low: space below the screws
		nvgFontSize(vg, 10);
		static const char* const labels[3][3] = {
			{"ATTACK", "DECAY", "SHAPE"},
			{"CV", "CV", "CV"},
			{"TRIG", "VEL", "IN"},
		};
		for (int row = 0; row < 3; ++row)
			for (int column = 0; column < 3; ++column)
				nvgText(vg, IMPULSE_COLUMN_X[column], IMPULSE_LABEL_Y[row], labels[row][column], nullptr);
		static const char* const outLabels[3] = {"EOC", "ENV", "OUT"};
		for (int column = 0; column < 3; ++column)
			nvgText(vg, IMPULSE_COLUMN_X[column], IMPULSE_OUT_LABEL_Y, outLabels[column], nullptr);
	}
};

// ATTACK, DECAY, or SHAPE knob. While a cable is connected to its CV input, marks around the knob
// show the modulation, the same as on Hosking: a blue arc goes from the knob setting to the value in
// use (knob + voltage, voice 1), over a faint ring of the full travel.
struct ImpulseKnob : EpColorKnob {
	// The knobs are nearer to each other than on Hosking, so the ring is nearer to the knob.
	static constexpr float RING_GAP = 2.f;

	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		Impulse* m = dynamic_cast<Impulse*>(module);
		ParamQuantity* quantity = getParamQuantity();
		if (m && quantity) {
			bool modulated = m->attackModulated;
			float used = m->usedAttackKnob;
			if (paramId == Impulse::DECAY_PARAM) {
				modulated = m->decayModulated;
				used = m->usedDecayKnob;
			}
			else if (paramId == Impulse::SHAPE_PARAM) {
				modulated = m->shapeModulated;
				used = m->usedShapeKnob;
			}
			if (modulated)
				epDrawKnobModulation(args.vg, this, math::clamp(quantity->getValue(), 0.f, 1.f), math::clamp(used, 0.f, 1.f), RING_GAP);
		}
#ifdef IMPULSE_PREVIEW_MOD
		// Build with -DIMPULSE_PREVIEW_MOD to see the modulation marks in a Rack screenshot (no module).
		else if (!m) {
			static const float previewUsed[3] = {0.8f, 0.2f, 0.9f};
			epDrawKnobModulation(args.vg, this, 0.5f, previewUsed[math::clamp(paramId, 0, 2)], RING_GAP);
		}
#endif
	}
};

constexpr float ImpulseKnob::RING_GAP;

// Text for a time on the display: "2.0MS", "300MS", "1.50S", "10.0S".
static std::string impulseTimeText(float seconds) {
	float ms = seconds * 1000.f;
	if (ms < 9.95f)
		return string::f("%.1fMS", ms);
	if (ms < 999.5f)
		return string::f("%.0fMS", ms);
	if (seconds < 9.995f)
		return string::f("%.2fS", seconds);
	return string::f("%.1fS", seconds);
}

// LCD: the shape of one cycle, the real time of each stage, and one dot for each voice that plays.
// The width of each stage agrees with its time. The height of a dot is the level of that voice,
// so a voice with a low velocity is below the curve.
struct ImpulseDisplay : TransparentWidget {
	Impulse* module = nullptr;

	static constexpr float PAD_X = 6.f;
	static constexpr float PAD_TOP = 9.f;
	static constexpr float INFO_HEIGHT = 16.f;
	static constexpr int POINTS = 48;  // points of the line for each stage

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	static void line(NVGcontext* vg, Vec a, Vec b, NVGcolor color, float width) {
		nvgBeginPath(vg);
		nvgMoveTo(vg, a.x, a.y);
		nvgLineTo(vg, b.x, b.y);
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
		const auto& ink = epDisplayInk(module);
		float attackKnobTime = module ? module->shownAttack : impulse::attackSeconds(IMPULSE_DEFAULT_ATTACK);
		float decayKnobTime = module ? module->shownDecay : impulse::decaySeconds(IMPULSE_DEFAULT_DECAY);
		// The curve in use by voice 1 (SHAPE knob + CV).
		impulse::Shape shape(module ? module->usedShapeKnob : IMPULSE_DEFAULT_SHAPE);
		// Real time of each stage.
		float attackTime = attackKnobTime * shape.attackEnd;
		float decayTime = decayKnobTime * shape.decayEnd;

		float left = PAD_X;
		float right = box.size.x - PAD_X;
		float top = PAD_TOP;
		float bottom = box.size.y - INFO_HEIGHT - 6.f;
		float split = left + (right - left) * attackTime / (attackTime + decayTime);

		line(vg, Vec(left, top), Vec(right, top), nvgRGBA(128, 136, 131, 45), 0.6f);
		line(vg, Vec(left, bottom), Vec(right, bottom), nvgRGBA(128, 136, 131, 90), 0.6f);

		// The curve at full velocity.
		nvgBeginPath(vg);
		nvgMoveTo(vg, left, bottom);
		for (int i = 1; i <= POINTS; ++i) {
			float part = (float) i / POINTS;
			float level = i == POINTS ? 1.f : shape.attack(part * shape.attackEnd);
			nvgLineTo(vg, left + (split - left) * part, bottom - (bottom - top) * level);
		}
		for (int i = 1; i <= POINTS; ++i) {
			float part = (float) i / POINTS;
			float level = i == POINTS ? 0.f : shape.decay(part * shape.decayEnd);
			nvgLineTo(vg, split + (right - split) * part, bottom - (bottom - top) * level);
		}
		nvgLineJoin(vg, NVG_ROUND);
		nvgStrokeColor(vg, ink.bright);
		nvgStrokeWidth(vg, 1.3f);
		nvgStroke(vg);

		// One dot for each voice that plays.
		if (module) {
			int count = math::clamp(module->voiceCount, 1, impulse::MAX_VOICES);
			for (int v = 0; v < count; ++v) {
				const impulse::Voice& voice = module->voices[v];
				int stage = voice.stage;
				if (stage == impulse::IDLE)
					continue;
				// How far the voice is through its stage. With a polyphonic SHAPE CV, each voice has its own stage length.
				const impulse::Shape& own = module->shapes[v];
				float x;
				if (stage == impulse::ATTACK)
					x = left + (split - left) * math::clamp(voice.phase / own.attackEnd, 0.f, 1.f);
				else
					x = split + (right - split) * math::clamp(voice.phase / own.decayEnd, 0.f, 1.f);
				float y = bottom - (bottom - top) * math::clamp(voice.level, 0.f, 1.f);
				nvgBeginPath(vg);
				nvgCircle(vg, x, y, 2.f);
				nvgFillColor(vg, nvgRGB(240, 240, 240));
				nvgFill(vg);
			}
		}

		// Times.
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		float textY = box.size.y - INFO_HEIGHT / 2.f - 1.f;
		line(vg, Vec(5.f, box.size.y - INFO_HEIGHT - 1.f), Vec(box.size.x - 5.f, box.size.y - INFO_HEIGHT - 1.f), nvgRGB(58, 64, 60), 0.6f);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		float next = nvgText(vg, 7.f, textY, "A ", nullptr);
		nvgFillColor(vg, ink.bright);
		nvgText(vg, next, textY, impulseTimeText(attackTime).c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		std::string decayText = impulseTimeText(decayTime);
		nvgText(vg, box.size.x - 7.f, textY, decayText.c_str(), nullptr);
		float bounds[4];
		nvgTextBounds(vg, box.size.x - 7.f, textY, decayText.c_str(), nullptr, bounds);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, bounds[0], textY, "D ", nullptr);

		// Loop mark between the two times: a circle with an arrow. Only when Loop is on.
		bool loop = module && module->loop.load();
#ifdef IMPULSE_PREVIEW_MOD
		loop = loop || !module;
#endif
		if (loop) {
			float cx = box.size.x / 2.f;
			float cy = textY;
			float r = 3.4f;
			nvgBeginPath(vg);
			nvgArc(vg, cx, cy, r, 0.f, 1.5f * M_PI, NVG_CW);
			nvgStrokeColor(vg, ink.bright);
			nvgStrokeWidth(vg, 1.1f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, cx + 2.8f, cy - r);
			nvgLineTo(vg, cx - 0.2f, cy - r - 2.3f);
			nvgLineTo(vg, cx - 0.2f, cy - r + 2.3f);
			nvgClosePath(vg);
			nvgFillColor(vg, ink.bright);
			nvgFill(vg);
		}
	}
};

constexpr float ImpulseDisplay::PAD_X;
constexpr float ImpulseDisplay::PAD_TOP;
constexpr float ImpulseDisplay::INFO_HEIGHT;
constexpr int ImpulseDisplay::POINTS;

struct ImpulseWidget : EpModuleWidget {
	ImpulseWidget(Impulse* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Impulse.svg")));

		ImpulseLabels* labels = new ImpulseLabels;
		labels->box.size = box.size;
		addChild(labels);

		ImpulseDisplay* display = new ImpulseDisplay;
		display->module = module;
		display->box.pos = Vec(8, 40);
		display->box.size = Vec(104, 80);
		addChild(display);

		const float* x = IMPULSE_COLUMN_X;
		const float* y = IMPULSE_CONTROL_Y;
		addParam(createParamCentered<ImpulseKnob>(Vec(x[0], y[0]), module, Impulse::ATTACK_PARAM));
		addParam(createParamCentered<ImpulseKnob>(Vec(x[1], y[0]), module, Impulse::DECAY_PARAM));
		addParam(createParamCentered<ImpulseKnob>(Vec(x[2], y[0]), module, Impulse::SHAPE_PARAM));

		addInput(createInputCentered<EpInputJack>(Vec(x[0], y[1]), module, Impulse::ATTACK_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[1], y[1]), module, Impulse::DECAY_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[2], y[1]), module, Impulse::SHAPE_INPUT));

		addInput(createInputCentered<EpInputJack>(Vec(x[0], y[2]), module, Impulse::TRIG_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[1], y[2]), module, Impulse::VEL_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(x[2], y[2]), module, Impulse::IN_INPUT));

		addOutput(createOutputCentered<EpOutputJack>(Vec(x[0], IMPULSE_OUT_Y), module, Impulse::EOC_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(x[1], IMPULSE_OUT_Y), module, Impulse::ENV_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(x[2], IMPULSE_OUT_Y), module, Impulse::OUT_OUTPUT));
		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		Impulse* m = dynamic_cast<Impulse*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Loop", "",
			[=]() { return m->loop.load(); },
			[=](bool on) { m->loop = on; }));
		menu->addChild(createBoolMenuItem("Monophonic", "",
			[=]() { return m->monophonic.load(); },
			[=](bool on) { m->monophonic = on; }));
		menu->addChild(createBoolMenuItem("Sum OUT to mono", "",
			[=]() { return m->sumOut.load(); },
			[=](bool on) { m->sumOut = on; }));
		menu->addChild(createIndexSubmenuItem("ENV output range", {"0–2.5 V", "0–5 V", "0–10 V"},
			[=]() { return m->envRange.load(); },
			[=](int range) { m->envRange = range; }));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelImpulse = createModel<Impulse, ImpulseWidget>("Impulse");
