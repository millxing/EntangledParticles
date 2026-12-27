#include "EpVoiceModule.hpp"
#include "Fourier2Core.hpp"

namespace {
struct Fourier2 : EpVoiceModule {
	enum ParamId {
		COARSE_PARAM,
		FINE_PARAM,
		SPREAD_PARAM,
		PARTIALS_PARAM,
		TILT_PARAM,
		STRETCH_PARAM,
		NOTCHES_PARAM,
		SKEW_PARAM,
		RESONANCE_PARAM,
		SPLIT_PARAM,
		MULT_PARAM,
		EXP_FM_PARAM,
		LIN_FM_PARAM,
		NOTCHES_CV_PARAM,
		SKEW_CV_PARAM,
		VOICES_PARAM,
		MODEL, DECAY, DAMPING, DRIFT, SEED, LEVEL,
		PARAMS_LEN = LEVEL + fourier2::bands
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
		STRETCH_INPUT,
		SPLIT_INPUT,
		MULT_INPUT,
		NOTCHES_INPUT,
		SKEW_INPUT,
		RESONANCE_INPUT,
		TRIG, DECAY_CV, BANDS, INPUTS_LEN
	};
	enum OutputId {
		A_OUTPUT,
		B_OUTPUT,
		FUND_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	struct Lane {
		fourier2::Bank bank;
		fourier::HighPass hp;
		dsp::SchmittTrigger strike, sync;
		float heldPitch = 0.f;
		float age = 2.f, decayStep = 0.f;
		int remaining = 0;
		bool patched = false;
		float ratios[fourier::MAX_VOICES]{}, norm = 1.f, lowest = 1.f;
		Lane() { strike.process(0.f); }
	};
	Lane lanes[PORT_MAX_CHANNELS];
	int channels = 0, voices = 1, controlClock = 0;
	float basePitch = 0.f, expDepth = 0.f, linDepth = 0.f;
	float levels[fourier2::bands]{};
	fourier2::Motion motion;
	std::atomic<bool> fundSquare{false}, resync{false};
	std::atomic<float> used[PARAMS_LEN];
	struct Meter {
		std::atomic<float> hz{fourier::C4}, partials{512.f};
		std::atomic<float> energy[fourier2::bands];
		Meter() { for (auto& e : energy) e = 0.f; }
	};
	Meter meters[PORT_MAX_CHANNELS];
	std::atomic<int> shownChannels{1}, shownVoices{1};
	std::atomic<bool> struck{false};

	// MULT as 1:8 .. 1:2, x1, x2 .. x8.
	struct MultQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int step = module ? (int) std::round(module->params[paramId].getValue()) : 0;
			if (step < 0)
				return string::f("1:%d", 1 - step);
			return string::f("x%d", step + 1);
		}
	};
	// SPLIT with a sign: -3, 0, +3.
	struct SplitQuantity : ParamQuantity {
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

	void configureMenuCommands();

	Fourier2() {
		menuChoice("FUND output", fundSquare, {"Sine", "Square"});
		menuCommand("Restart phases and drift", {"Restart"}, [this](ModuleWidget*, int) { resync = true; });
		configureMenuCommands();
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < PARAMS_LEN; ++i)
			used[i] = -1.f;

		configParam(COARSE_PARAM, -5.f, 5.f, 0.f, "Coarse frequency", " Hz", 2.f, fourier::C4);
		configParam(FINE_PARAM, -1.f, 1.f, 0.f, "Fine frequency", " cents", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.f, "Detune of the unison voices", "%", 0.f, 100.f);
		configParam<PartialsQuantity>(PARTIALS_PARAM, 0.f, 1.f, 1.f, "Partials");
		configParam(TILT_PARAM, 0.f, 1.f, 0.5f, "Tilt of the spectrum", "%", 0.f, 200.f, -100.f);
		configParam(STRETCH_PARAM, -1.f, 1.f, 0.f, "Stretch", "%", 0.f, 100.f);
		configParam(NOTCHES_PARAM, 0.f, 1.f, 0.f, "Comb notches", " notches", 0.f, 256.f);
		configParam(SKEW_PARAM, 0.f, 1.f, 0.f, "Comb skew", "%", 0.f, 100.f);
		configParam(RESONANCE_PARAM, 0.f, 1.f, 0.5f, "Comb resonance", "%", 0.f, 100.f);
		configParam<SplitQuantity>(SPLIT_PARAM, -8.f, 8.f, 0.f, "Split");
		configParam<MultQuantity>(MULT_PARAM, -7.f, 7.f, 0.f, "Multiplier");
		configParam(EXP_FM_PARAM, 0.f, 1.f, 0.f, "Exponential FM depth", "%", 0.f, 100.f);
		configParam(LIN_FM_PARAM, 0.f, 1.f, 0.f, "Linear (through-zero) FM depth", "%", 0.f, 100.f);
		// Plugin rule: each CV depth knob is 0 to 100 %, default 0 %.
		configParam(NOTCHES_CV_PARAM, 0.f, 1.f, 0.f, "Notches CV depth", "%", 0.f, 100.f);
		configParam(SKEW_CV_PARAM, 0.f, 1.f, 0.f, "Skew CV depth", "%", 0.f, 100.f);
		configSwitch(VOICES_PARAM, 0, 2, 0, "Unison voices without CHORD", {"1", "3", "5"});
		configSwitch(MODEL, 0, 2, 0, "Partial spacing", {"String", "Bar", "Skin"});
		configParam(DECAY, 0, 1, 0.6f, "Time to −60 dB", " s", 250.f, 0.04f);
		configParam(DAMPING, 0, 2, 1, "Extra damping of upper partials", "%", 0, 100);
		configParam(DRIFT, 0, 1, 0, "Spectrum drift", "%", 0, 100);
		configParam(SEED, 0, 10000, 42, "Drift seed")->snapEnabled = true;
		for (int b = 0; b < fourier2::bands; ++b)
			configParam(LEVEL+b, 0, 1, 1, string::f("Band %d level", b+1), "%", 0, 100);
		configInput(TRIG, "Strike (unpatched = drone)");
		configInput(DECAY_CV, "Decay CV");
		configInput(BANDS, "Band levels (16 channels, 0 to 10 V)");
		getParamQuantity(SPLIT_PARAM)->snapEnabled = true;
		getParamQuantity(MULT_PARAM)->snapEnabled = true;
		getParamQuantity(TILT_PARAM)->description = "-100% = dull (nearly a sine), 0% = sawtooth, +100% = flat spectrum.";
		getParamQuantity(STRETCH_PARAM)->description = "String is harmonic at 0%. Bar and skin have their own spacing at 0%.";
		getParamQuantity(SPLIT_PARAM)->description = "0 = both outputs have all partials. Else: groups of this many partials go to OUT B and OUT A in turn. The sign selects the output that MULT changes (+ = OUT B, - = OUT A).";
		getParamQuantity(MULT_PARAM)->description = "Multiplies the frequencies of the partials (not the fundamental) of one output. The sign of SPLIT selects the output.";

		configInput(PITCH_INPUT, "Pitch (1 V/oct)");
		configInput(EXP_FM_INPUT, "Exponential FM");
		configInput(LIN_FM_INPUT, "Linear through-zero FM (AC-coupled)");
		configInput(CHORD_INPUT, "Chord (polyphonic, 1 to 5 channels: semitone offset of each voice, 1 V/oct)");
		configInput(SYNC_INPUT, "Phase resync trigger");
		configInput(SPREAD_INPUT, "Detune CV");
		configInput(PARTIALS_INPUT, "Partials CV");
		configInput(TILT_INPUT, "Tilt CV");
		configInput(STRETCH_INPUT, "Stretch CV");
		configInput(SPLIT_INPUT, "Split CV");
		configInput(MULT_INPUT, "Multiplier CV");
		configInput(NOTCHES_INPUT, "Notches CV");
		configInput(SKEW_INPUT, "Skew CV");
		configInput(RESONANCE_INPUT, "Resonance CV");
		configOutput(A_OUTPUT, "Output A");
		configOutput(B_OUTPUT, "Output B");
		configOutput(FUND_OUTPUT, "Fundamental");
	}

	void onReset() override {
		EpVoiceModule::onReset();
		fundSquare = false;
		resync = false;
		channels = 0;
		motion.seed = -1;
	}

	json_t* dataToJson() override {
		auto j = EpVoiceModule::dataToJson();
		json_object_set_new(j, "fundSquare", json_boolean(fundSquare.load()));
		return j;
	}
	void dataFromJson(json_t* j) override {
		EpVoiceModule::dataFromJson(j);
		fundSquare = json_is_true(json_object_get(j, "fundSquare"));
	}

	float volts(int input, int channel) {
		float x = inputs[input].getPolyVoltage(channel);
		return std::isfinite(x) ? math::clamp(x, -12.f, 12.f) : 0.f;
	}
	float mod(int param, int input, int channel, float lo = 0.f, float hi = 1.f, float depth = 1.f) {
		float x = math::clamp(params[param].getValue() + volts(input, channel) * 0.1f * (hi-lo) * depth, lo, hi);
		if (channel == 0)
			used[param].store(inputs[input].isConnected() ? (x-lo)/(hi-lo) : -1.f, std::memory_order_relaxed);
		return x;
	}

	void controls(float dt, bool restart) {
		auto& chord = inputs[CHORD_INPUT];
		voices = chord.isConnected() ? std::min(chord.getChannels(), fourier::MAX_VOICES)
		                             : 1 + 2 * int(std::round(params[VOICES_PARAM].getValue()));
		float semisOf[fourier::MAX_VOICES];
		bool chordSpread = false;
		float root = 0.f;
		for (int v = 0; v < voices; ++v) {
			semisOf[v] = std::round(12.f * math::clamp(volts(CHORD_INPUT, v), -5.f, 10.f));
			if (v == 0) root = semisOf[v];
			if (semisOf[v] != root) chordSpread = true;
		}
		// Each note (channel) has its own DETUNE: knob + its own channel of the jack.
		for (int ch = 0; ch < std::max(1, channels); ++ch) {
			auto& lane = lanes[ch];
			float detune = fourier::detuneFromSpread(mod(SPREAD_PARAM, SPREAD_INPUT, ch));
			float spread = chordSpread ? 1.f : math::clamp(detune / 0.05f, 0.f, 1.f);
			for (int v = 0; v < voices; ++v)
				lane.ratios[v] = std::exp2((semisOf[v] + fourier::voiceDetune(v, voices, detune)) / 12.f);
			lane.lowest = *std::min_element(lane.ratios, lane.ratios + voices);
			lane.norm = std::pow(float(voices), 0.5f * spread - 1.f);
		}
		basePitch = params[COARSE_PARAM].getValue() + params[FINE_PARAM].getValue() / 12.f;
		expDepth = inputs[EXP_FM_INPUT].isConnected() ? params[EXP_FM_PARAM].getValue() : 0.f;
		linDepth = inputs[LIN_FM_INPUT].isConnected() ? params[LIN_FM_PARAM].getValue() : 0.f;
		motion.advance(int(std::round(params[SEED].getValue())), dt, restart);
		for (int b = 0; b < fourier2::bands; ++b) {
			float cv = b < inputs[BANDS].getChannels() ? math::clamp(volts(BANDS, b) * 0.1f, 0.f, 1.f) : 1.f;
			levels[b] = params[LEVEL+b].getValue() * cv * motion.gain(b, params[DRIFT].getValue());
		}
		shownVoices = voices;
		struck = inputs[TRIG].isConnected();
	}

	void prepare(int ch, float hz, const ProcessArgs& args) {
		auto& lane = lanes[ch];
		fourier::Controls c;
		c.partials = std::min(fourier::partialsFromKnob(mod(PARTIALS_PARAM, PARTIALS_INPUT, ch)),
		                      float(fourier::MAX_PARTIALS / channels));
		c.tilt = fourier::tiltFromKnob(mod(TILT_PARAM, TILT_INPUT, ch));
		c.stretch = fourier::stretchFromKnob(mod(STRETCH_PARAM, STRETCH_INPUT, ch, -1, 1));
		c.notches = 256.f * mod(NOTCHES_PARAM, NOTCHES_INPUT, ch, 0, 1, params[NOTCHES_CV_PARAM].getValue());
		c.skew = mod(SKEW_PARAM, SKEW_INPUT, ch, 0, 1, params[SKEW_CV_PARAM].getValue());
		c.resonance = mod(RESONANCE_PARAM, RESONANCE_INPUT, ch);
		c.split = int(std::round(mod(SPLIT_PARAM, SPLIT_INPUT, ch, -8, 8)));
		c.mult = int(std::round(mod(MULT_PARAM, MULT_INPUT, ch, -7, 7)));
		float decay = 0.04f * std::pow(250.f, mod(DECAY, DECAY_CV, ch));
		lane.decayStep = args.sampleTime / decay;
		float lowInc = (expDepth > 0 || linDepth > 0) ? 0.f : 0.5f * hz * lane.lowest * args.sampleTime;
		lane.bank.prepare(c, args.sampleRate, hz * lane.ratios[0] * args.sampleTime, lowInc, lane.norm,
		                  int(std::round(params[MODEL].getValue())), levels, lane.patched ? lane.age : 0.f,
		                  params[DAMPING].getValue());
		// Publish the same post-modulation values used by this channel's oscillator.
		auto& meter = meters[ch];
		meter.hz.store(hz * lane.ratios[0], std::memory_order_relaxed);
		meter.partials.store(c.partials, std::memory_order_relaxed);
		for (int b = 0; b < fourier2::bands; ++b)
			meter.energy[b].store(lane.bank.energy[b], std::memory_order_relaxed);
		lane.remaining = fourier::BLOCK;
	}

	void process(const ProcessArgs& args) override {
		int width = std::max(1, std::max(inputs[PITCH_INPUT].getChannels(), inputs[TRIG].getChannels()));
		int count = assignedCount();
		bool useAssigner = count && width == 1 && inputs[TRIG].isConnected();
		if (useAssigner) width = count;
		bool routingChanged = channels != width || assigning != useAssigner;
		if (routingChanged) {
			// A change of routing starts a new cycle, even at the same output width.
			int keep = assigning || useAssigner ? 0 : channels;
			auto trigger = lanes[0].strike;
			for (int c = keep; c < width; ++c) lanes[c] = Lane{};
			if (channels) lanes[0].strike = trigger;
			assigning = useAssigner;
			newest = -1;
			channels = width;
			controlClock = 0;
			for (int c = 0; c < width; ++c) lanes[c].remaining = 0;
		}
		for (auto& out : outputs) out.setChannels(width);
		bool restart = resync.load() && resync.exchange(false);
		bool rootSync = lanes[0].sync.process(volts(SYNC_INPUT, 0), 0.1f, 1.f);
		if (controlClock <= 0 || rootSync || restart) {
			controls((fourier::BLOCK - controlClock) * args.sampleTime, rootSync || restart);
			controlClock = fourier::BLOCK;
		}
		--controlClock;
		bool advance = assigning && lanes[0].strike.process(volts(TRIG, 0), 0.1f, 1.f);
		if (advance) newest = (newest + 1) % width;
		// Move ownership before reading V/OCT so a simultaneous pitch change
		// never bends the previous note up to the new one.
		if (assigning && newest >= 0 && (advance || followPitch.load()))
			lanes[newest].heldPitch = volts(PITCH_INPUT, 0);
		for (int ch = 0; ch < width; ++ch) {
			auto& lane = lanes[ch];
			auto& bank = lane.bank;
			bool sync = ch == 0 ? rootSync : lane.sync.process(volts(SYNC_INPUT, ch), 0.1f, 1.f);
			if (sync || restart) bank.resync();
			if (lane.patched != inputs[TRIG].isConnected()) {
				lane.patched = !lane.patched;
				lane.age = 2.f;
				lane.remaining = 0;
			}
			bool hit = assigning ? (advance && ch == newest) : lane.strike.process(volts(TRIG, ch), 0.1f, 1.f);
			bool fresh = hit && lane.age >= 1.f && bank.fundamental < 0.002f;
			if (hit) {
				lane.age = 0.f;
				lane.remaining = 0;
			}
			float note = assigning ? lane.heldPitch : volts(PITCH_INPUT, ch);
			float pitch = basePitch + math::clamp(note, -5.f, 10.f) + expDepth * volts(EXP_FM_INPUT, ch);
			float hz = math::clamp(fourier::C4 * std::exp2(pitch), fourier::MIN_HZ, fourier::MAX_HZ);
			if (lane.remaining <= 0) prepare(ch, hz, args);
			if (fresh) bank.startStrike();
			--lane.remaining;
			lane.age = std::min(2.f, lane.age + lane.decayStep);
			float lin = 1.f;
			if (linDepth > 0.f)
				lin += linDepth * lane.hp.process(volts(LIN_FM_INPUT, ch), 20.f, args.sampleRate);
			float inc[fourier::MAX_VOICES];
			for (int v = 0; v < voices; ++v)
				inc[v] = math::clamp(hz * lane.ratios[v], fourier::MIN_HZ, fourier::MAX_HZ) * lin * args.sampleTime;
			float a, b;
			bank.step(inc, voices, a, b);
			a = fourier::softLimit(a);
			outputs[A_OUTPUT].setVoltage(a, ch);
			if (ch == 0) record(a, args.sampleRate);
			outputs[B_OUTPUT].setVoltage(fourier::softLimit(b), ch);
			float p = bank.rootPhase();
			float wave = fundSquare ? fourier::squareWave(p, inc[0]) : fourier::sin2pi(p);
			outputs[FUND_OUTPUT].setVoltage(3.f * bank.fundamental * wave, ch);
			bank.fundamental += bank.fundStep;
		}
		if (routingChanged) shownChannels = width;
	}
};

struct Spectrum : OpaqueWidget {
	Fourier2* m = nullptr;
	Vec pos;
	bool drawing = false;
	int selected = -1;
	static constexpr float header = 18.f;
	static int rows(int count) { return count > 8 ? 8 : std::min(count, 4); }
	float rowHeight(int count) const { return (box.size.y - header - 3) / rows(count); }

	// Navigation clicks must never start a level change or create undo history.
	bool navigate(Vec point, int count) {
		if (count == 1) return false;
		if (point.y < header) {
			selected = selected < 0 ? 0 : -1;
			return true;
		}
		if (selected >= 0) return false;
		int row = int((point.y - header) / rowHeight(count));
		int col = count > 4 && point.x >= box.size.x / 2 ? 1 : 0;
		int ch = col * rows(count) + row;
		if (row < rows(count) && ch < count) selected = ch;
		return true;
	}
	void step() override {
		OpaqueWidget::step();
		int count = m ? m->shownChannels.load() : 1;
		if (count == 1 || selected >= count) selected = -1;
	}
	float before[fourier2::bands]{};
	float slotWidth() const { return (box.size.x - 16) / fourier2::bands; }
	int index(float x) const { return math::clamp(int((x-8) / slotWidth()), 0, fourier2::bands-1); }
	float value(float y) const { return math::clamp((58.f-y) / 36.f, 0.f, 1.f); }
	void start() {
		for (int b = 0; b < fourier2::bands; ++b) before[b] = m->params[Fourier2::LEVEL+b].getValue();
	}
	void set(int b, float level) {
		m->getParamQuantity(Fourier2::LEVEL+b)->setValue(level);
	}
	void finish() {
		auto change = new history::ComplexAction;
		change->name = "draw Onde Spectrale spectrum";
		for (int b = 0; b < fourier2::bands; ++b) {
			float after = m->params[Fourier2::LEVEL+b].getValue();
			if (after == before[b]) continue;
			auto edit = new history::ParamChange;
			edit->moduleId = m->id;
			edit->paramId = Fourier2::LEVEL+b;
			edit->oldValue = before[b];
			edit->newValue = after;
			change->push(edit);
		}
		if (change->isEmpty()) delete change;
		else APP->history->push(change);
	}
	void onButton(const ButtonEvent& e) override {
		if (m && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			if (navigate(e.pos, m->shownChannels.load())) {
				e.consume(this);
				return;
			}
			pos = e.pos;
			drawing = true;
			start();
			set(index(pos.x), value(pos.y));
			e.consume(this);
		}
		else OpaqueWidget::onButton(e);
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (!drawing) return;
		Vec next = pos.plus(e.mouseDelta.div(getAbsoluteZoom()));
		int a = index(pos.x), b = index(next.x);
		for (int i = std::min(a,b); i <= std::max(a,b); ++i)
			set(i, a == b ? value(next.y) : crossfade(value(pos.y), value(next.y), float(i-a)/(b-a)));
		pos = next;
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (drawing) finish();
		drawing = false;
	}
	void draw(const DrawArgs& args) override { epDrawLcdBody(args.vg, box.size, m); }
	static float bandHeight(float power) {
		float db = 10.f * std::log10(std::max(1e-9f, power / 12.5f));
		return math::clamp(1.f + db / 54.f, 0.f, 1.f);
	}

	void drawVoices(NVGcontext* vg, const EpDisplayInk& ink, int count) {
		const int limit = fourier::MAX_PARTIALS / count;
		const float middle = box.size.x / 2;
		nvgFontSize(vg, 9.5f);
		nvgText(vg, 9, 10, string::f("%d CH   U %d   %s", count, m->shownVoices.load(),
			m->struck ? "STRIKE" : "DRONE").c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, nvgRGB(196,209,201));
		nvgText(vg, middle, 10, string::f("PARTIALS   MAX %d", limit).c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, box.size.x-9, 10, "DRAW LEVELS >", nullptr);
		if (count > 4) {
			nvgBeginPath(vg);
			nvgRect(vg, middle-.5f, header, 1, box.size.y-header-3);
			nvgFillColor(vg, nvgRGB(70,81,75));
			nvgFill(vg);
		}
		float pitch = rowHeight(count);
		float height = pitch - (count > 8 ? 1.5f : 3.f);
		float width = count > 4 ? middle : box.size.x;
		float dx = (width-58) / fourier2::bands;
		nvgFontSize(vg, count > 8 ? 6.5f : 10.f);
		for (int ch = 0; ch < count; ++ch) {
			float left = (ch / rows(count)) * width;
			float y = header + (ch % rows(count) + .5f) * pitch;
			auto color = epVoiceColor(ink, ch);
			auto& meter = m->meters[ch];
			float partials = meter.partials.load(std::memory_order_relaxed);
			nvgFillColor(vg, color);
			nvgText(vg, left+17, y, string::f("%d", ch+1).c_str(), nullptr);
			nvgText(vg, left+width-11, y, string::f("%.0f", partials).c_str(), nullptr);
			nvgBeginPath(vg);
			for (int b = 0; b < fourier2::bands; ++b)
				nvgRect(vg, left+22+b*dx, y-height/2, dx-2, height);
			nvgFillColor(vg, nvgRGB(27,38,33));
			nvgFill(vg);
			nvgBeginPath(vg);
			if (partials >= limit) nvgRect(vg, left+width-8, y-height/2, 1.5f, height);
			for (int b = 0; b < fourier2::bands; ++b) {
				float h = height * bandHeight(meter.energy[b].load(std::memory_order_relaxed));
				if (h > 0) nvgRect(vg, left+22+b*dx, y+height/2-h, dx-2, h);
			}
			nvgFillColor(vg, color);
			nvgFill(vg);
		}
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		const auto& ink = epDisplayInk(m);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 10);
		nvgFillColor(vg, ink.bright);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		int count = m ? m->shownChannels.load() : 1;
		if (count > 1 && (selected < 0 || selected >= count)) {
			drawVoices(vg, ink, count);
			return;
		}
		int ch = count == 1 ? 0 : selected;
		auto info = string::f("%.1f HZ    %d CH    U %d    %.0f PARTIALS    %s",
			m ? m->meters[ch].hz.load() : fourier::C4, count, m ? m->shownVoices.load() : 1,
			m ? m->meters[ch].partials.load() : 512.f, m && m->struck ? "STRIKE" : "DRONE");
		nvgText(vg, 9, 10, info.c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, count > 1 ? epVoiceColor(ink, ch) : ink.dim);
		nvgText(vg, box.size.x - 9, 10, count > 1 ? string::f("CH %d  < VOICES", ch+1).c_str() : "DRAW LEVELS", nullptr);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFontSize(vg, 9);
		for (int b = 0; b < fourier2::bands; ++b) {
			float x = 8 + slotWidth() * b;
			float level = m ? m->params[Fourier2::LEVEL+b].getValue() : 1.f;
			float power = m ? m->meters[ch].energy[b].load() : (b < 14 ? 7.f / std::pow(float(fourier2::first[b]), 1.6f) : 0.f);
			float height = bandHeight(power);
			auto bar = [&](float y, float h, NVGcolor color) {
				nvgBeginPath(vg);
				nvgRoundedRect(vg, x+2, y, slotWidth()-4, h, 1.f);
				nvgFillColor(vg, color);
				nvgFill(vg);
			};
			bar(21, 38, ink.shade(0.16f));
			if (height > 0) bar(58-35*height, 35*height, ink.shade(0.7f));
			bar(57-level*36, 2, ink.bright);
			nvgFillColor(vg, ink.dim);
			nvgText(vg, x+slotWidth()/2, 66, string::f("%d", fourier2::first[b]).c_str(), nullptr);
		}
	}
};

struct Fourier2Knob : RoundBlackKnob {
	void draw(const DrawArgs& args) override {
		RoundBlackKnob::draw(args);
		if (!module) return;
		float x = static_cast<Fourier2*>(module)->used[paramId].load();
		if (x >= 0) epDrawKnobModulation(args.vg, this, getParamQuantity()->getScaledValue(), x, 2);
	}
};

using F = Fourier2;
struct Control { const char* name; int id; };
const Control knobs[3][7] = {
	{{"COARSE", F::COARSE_PARAM}, {"FINE", F::FINE_PARAM}, {"PARTIALS", F::PARTIALS_PARAM}, {"TILT", F::TILT_PARAM},
	 {"STRETCH", F::STRETCH_PARAM}, {"DECAY", F::DECAY}, {"MODEL", F::MODEL}},
	{{"DETUNE", F::SPREAD_PARAM}, {"UNISON", F::VOICES_PARAM}, {"NOTCHES", F::NOTCHES_PARAM}, {"SKEW", F::SKEW_PARAM},
	 {"RES", F::RESONANCE_PARAM}, {"DAMP", F::DAMPING}, {"DRIFT", F::DRIFT}},
	{{"EXP FM", F::EXP_FM_PARAM}, {"LIN FM", F::LIN_FM_PARAM}, {"NOTCH CV", F::NOTCHES_CV_PARAM}, {"SKEW CV", F::SKEW_CV_PARAM},
	 {"SPLIT", F::SPLIT_PARAM}, {"MULT", F::MULT_PARAM}, {"SEED", F::SEED}}
};
const Control jacks[2][10] = {
	{{"V/OCT", F::PITCH_INPUT}, {"EXP", F::EXP_FM_INPUT}, {"LIN", F::LIN_FM_INPUT}, {"CHORD", F::CHORD_INPUT},
	 {"SYNC", F::SYNC_INPUT}, {"DETUNE", F::SPREAD_INPUT}, {"TRIG", F::TRIG}, {"OUT A", F::A_OUTPUT}, {"OUT B", F::B_OUTPUT}, {"FUND", F::FUND_OUTPUT}},
	{{"PART", F::PARTIALS_INPUT}, {"TILT", F::TILT_INPUT}, {"STRETCH", F::STRETCH_INPUT}, {"SPLIT", F::SPLIT_INPUT}, {"MULT", F::MULT_INPUT},
	 {"NOTCHES", F::NOTCHES_INPUT}, {"SKEW", F::SKEW_INPUT}, {"RES", F::RESONANCE_INPUT}, {"BANDS", F::BANDS}, {"DECAY", F::DECAY_CV}}
};
Vec knobPos(int row, int col) { return Vec(30+60*col, 139+55*row); }
Vec jackPos(int row, int col) { return Vec(21+42*col, 299+47*row); }
struct Fourier2Panel : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		epDrawOutputPlate(vg, colors.outputPlate, jackPos(0,7).x, jackPos(0,9).x, 280, 45);
		epDrawPlate(vg, colors.group, 5, 103, 110, 164);
		epDrawPlate(vg, colors.group, 305, 103, 110, 109);
		epDrawPlate(vg, colors.group, 365, 205, 50, 62);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);
		nvgText(vg, 210, 13, "onde spectrale", nullptr);
		nvgFontSize(vg, 10);
		for (int r = 0; r < 3; ++r)
			for (int c = 0; c < 7; ++c)
				nvgText(vg, knobPos(r,c).x, knobPos(r,c).y-23, knobs[r][c].name, nullptr);
		for (int r = 0; r < 2; ++r)
			for (int c = 0; c < 10; ++c)
				nvgText(vg, jackPos(r,c).x, jackPos(r,c).y-19, jacks[r][c].name, nullptr);
	}
};
struct Fourier2Widget : EpModuleWidget {
	Spectrum* display;
	Fourier2Widget(F* m) {
		setModule(m);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Fourier2.svg")));
		auto plate = new Fourier2Panel;
		plate->box.size = box.size;
		addChild(plate);
		display = new Spectrum;
		display->m = m;
		display->box.pos = Vec(10, 24);
		display->box.size = Vec(400, 73);
		addChild(display);
		addChild(new EpSpectrumView(m, display->box.pos, display->box.size, "OUT A"));
		static const char* models[] = {"STRING", "BAR", "SKIN"};
		static const char* unison[] = {"1", "3", "5"};
		for (int r = 0; r < 3; ++r) {
			for (int c = 0; c < 7; ++c) {
				int id = knobs[r][c].id;
				Vec p = knobPos(r,c);
				if (id == F::VOICES_PARAM || id == F::MODEL) {
					auto sw = createParam<EpTextSwitch>(p.minus(Vec(24,10)), m, id);
					sw->box.size.x = 48;
					sw->labels = id == F::MODEL ? models : unison;
					sw->labelCount = 3;
					addParam(sw);
				}
				else if (r == 2 && c < 4) addParam(createParamCentered<Trimpot>(p, m, id));
				else addParam(createParamCentered<Fourier2Knob>(p, m, id));
			}
		}
		for (int r = 0; r < 2; ++r) {
			for (int c = 0; c < 10; ++c) {
				int id = jacks[r][c].id;
				if (r == 0 && c >= 7) addOutput(createOutputCentered<EpOutputJack>(jackPos(r,c), m, id));
				else addInput(createInputCentered<EpInputJack>(jackPos(r,c), m, id));
			}
		}
		epAddScrews(this);
	}
	void resetBandLevels() {
		display->start();
		for (int b = 0; b < fourier2::bands; ++b) display->set(b, 1.f);
		display->finish();
	}
	void appendContextMenu(Menu* menu) override {
		auto m = static_cast<F*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		m->addAssignmentMenu(menu);
		menu->addChild(createMenuItem("Reset all band levels", "", [=]() { resetBandLevels(); }));
		menu->addChild(createIndexSubmenuItem("FUND output", {"Sine", "Square"},
			[=]() { return m->fundSquare.load() ? 1 : 0; }, [=](int i) { m->fundSquare = i == 1; }));
		menu->addChild(createMenuItem("Restart phases and drift", "", [=]() { m->resync = true; }));
		m->addSpectrumMenu(menu, "OUT A");
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};
} // namespace

void Fourier2::configureMenuCommands() {
	menuCommand("Reset all band levels", {"Reset"}, [](ModuleWidget* widget, int) {
		static_cast<Fourier2Widget*>(widget)->resetBandLevels();
	});
}

Model* modelFourier2 = createModel<Fourier2, Fourier2Widget>("OndeSpectrale");
