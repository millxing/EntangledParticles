#include "plugin.hpp"
#include "EpUi.hpp"
#include "HoskingShared.hpp"

#include <atomic>

// Hosking Snap: expander for Hosking. Put it to the right of Hosking.
// SAVE copies the values in use of all four tracks (knob + Hosking CV voltage) to a slot.
// There are eight slots. While PLAY is on, the selected slot plays: its values replace the knobs
// and the voltages of Hosking, and the knobs do not move. With PLAY off, Hosking is live.
// The TRACKS buttons select the tracks that the slots play on. The other tracks stay live.
// A slot also holds the root note and the scale (menu item; they are for all four tracks).
// The NEXT and RST inputs select the slot, so a clock can play the slots.
// A voltage at SLOT selects the slot that plays: 0 V to 10 V goes through the slots that have data.
// Hosking reads this module (see HoskingOverride in HoskingShared.hpp). Hosking uses only the
// first Snap in a row of expanders.

// The SLOT input: 0 V to 10 V is divided into equal bands, one for each slot that the input can use.
static const float HOSKING_SNAP_SLOT_RANGE = 10.f;
// A voltage must be this far into a different band before the slot changes.
static const float HOSKING_SNAP_SLOT_EDGE = 0.125f;

// The data of one slot: the ten values of each track in knob units, then the root note and the scale.
struct HoskingSnapSlot {
	static const int VALUES = hosking::TRACK_COUNT * HOSKING_PARAMS_PER_TRACK;
	static const int ROOT = VALUES;
	static const int SCALE = VALUES + 1;
	static const int CELLS = VALUES + 2;

	bool used = false;
	int cells[CELLS] = {};
};

struct HoskingSnap : HoskingSnapBase {
	enum ParamId {
		SLOT_PARAM,                                                // 8 buttons
		TRACK_PARAM = SLOT_PARAM + HOSKING_SNAP_SLOTS,             // 4 switches
		PLAY_PARAM = TRACK_PARAM + hosking::TRACK_COUNT,
		SAVE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		SLOT_INPUT,
		NEXT_INPUT,
		RESET_INPUT,
		PLAY_INPUT,
		SAVE_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};
	// What the display shows about the connection.
	enum Link {
		LINK_NONE,    // no Hosking to the left
		LINK_FIRST,   // Hosking uses this module
		LINK_SECOND   // a different Snap is nearer to Hosking, so Hosking does not use this one
	};

	// The slots. The audio thread, the menu, Rack undo, and patch save all use them.
	std::atomic<bool> slotUsed[HOSKING_SNAP_SLOTS];
	std::atomic<int> slotCells[HOSKING_SNAP_SLOTS][HoskingSnapSlot::CELLS];

	// The slot that the buttons, NEXT, and RST selected. SAVE writes to this slot.
	// It is also the slot that plays, unless a voltage at SLOT selects the slot.
	std::atomic<int> selected{0};
	// Menu settings.
	std::atomic<bool> atClock{true};     // a change occurs at the next clock pulse of Hosking
	std::atomic<bool> setsKey{true};     // a slot also gives the root note and the scale
	std::atomic<bool> keepOnLive{true};  // a track that goes from a slot to live continues from the slot
	std::atomic<bool> skipEmpty{true};   // NEXT, RST, and SLOT use only the slots that have data

	// Written in process() (audio thread), read by the panel.
	std::atomic<int> shownSlot{0};       // the slot in use: from the SLOT voltage, or the selected slot
	std::atomic<bool> byVoltage{false};  // the SLOT voltage selects the slot in use
	std::atomic<bool> playOn{false};     // PLAY in use: the switch, or the gate at the PLAY input
	std::atomic<int> link{LINK_NONE};
	std::atomic<int> hostSlot{-1};       // the slot that Hosking plays at this moment. -1 = none.
	std::atomic<bool> hostWaits{false};  // Hosking waits for the next clock to make a change
	std::atomic<int> savedFlash{0};      // samples that the display continues to show SAVED
	std::atomic<int> savedSlot{0};       // the slot of the last save

	// A save with the SAVE button, for Rack undo: the slot and what it held before.
	// process() writes these, and the panel makes the undo step (see HoskingSnapWidget::step()).
	std::atomic<bool> undoPending{false};
	std::atomic<int> undoSlot{0};
	std::atomic<bool> undoUsed{false};
	std::atomic<int> undoCells[HoskingSnapSlot::CELLS];

	// Audio thread only.
	dsp::BooleanTrigger slotButtons[HOSKING_SNAP_SLOTS];
	dsp::BooleanTrigger saveButton;
	dsp::SchmittTrigger nextTrigger;
	dsp::SchmittTrigger resetTrigger;
	dsp::SchmittTrigger saveTrigger;
	bool playGate = false;
	int slotBand = 0;        // the band that the SLOT voltage is in
	int slotBandCount = 0;   // the number of bands when slotBand was set. 0 = no voltage in use.
	int nextIgnore = 0;      // samples that NEXT has no effect after a pulse at RST
	HoskingOverride published;

	void configureMenuCommands();

	HoskingSnap() {
		menuSetting("Slot change", 0, 1, [this]() { return !atClock.load(); },
			[this](int v) { atClock = v == 0; }, {"At the next clock pulse of Hosking", "Immediately"});
		menuToggle("Slots set the root note and the scale", setsKey);
		menuToggle("LIVE continues from the slot", keepOnLive);
		menuToggle("NEXT, RST, and SLOT use only slots with data", skipEmpty);
		configureMenuCommands();
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
			configButton(SLOT_PARAM + s, string::f("Slot %d", s + 1));
			slotUsed[s] = false;
			for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
				slotCells[s][n] = 0;
		}
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			configSwitch(TRACK_PARAM + t, 0.f, 1.f, 1.f, string::f("Track %d", t + 1), {"Live (the slots do not play on this track)", "The slots play on this track"});
		configSwitch(PLAY_PARAM, 0.f, 1.f, 0.f, "Play", {"Live (Hosking uses its knobs)", "Play (Hosking uses the slot)"});
		configButton(SAVE_PARAM, "Save the values in use to the selected slot");
		// Randomize must not change what plays, and must not save.
		for (int i = 0; i < PARAMS_LEN; ++i)
			getParamQuantity(i)->randomizeEnabled = false;
		configInput(SLOT_INPUT, "Slot CV (0 V to 10 V goes through the slots with data; only in PLAY)");
		configInput(NEXT_INPUT, "Next slot trigger");
		configInput(RESET_INPUT, "First slot trigger");
		configInput(PLAY_INPUT, "Play gate (replaces the PLAY switch)");
		configInput(SAVE_INPUT, "Save trigger");
		for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
			undoCells[n] = 0;
	}

	HoskingSnapSlot getSlot(int s) const {
		HoskingSnapSlot slot;
		if (s < 0 || s >= HOSKING_SNAP_SLOTS)
			return slot;
		slot.used = slotUsed[s];
		for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
			slot.cells[n] = slotCells[s][n];
		return slot;
	}

	void setSlot(int s, const HoskingSnapSlot& slot) {
		if (s < 0 || s >= HOSKING_SNAP_SLOTS)
			return;
		for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
			slotCells[s][n] = slot.cells[n];
		slotUsed[s] = slot.used;
	}

	void clearSlot(int s) {
		setSlot(s, HoskingSnapSlot());
	}

	// The slot for a pulse at RST.
	int firstSlot() const {
		if (skipEmpty) {
			for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
				if (slotUsed[s])
					return s;
			}
		}
		return 0;
	}

	// The slot for a pulse at NEXT. After the last slot, it goes back to the first.
	int slotAfter(int s) const {
		if (!skipEmpty)
			return (s + 1) % HOSKING_SNAP_SLOTS;
		for (int k = 1; k <= HOSKING_SNAP_SLOTS; ++k) {
			int candidate = (s + k) % HOSKING_SNAP_SLOTS;
			if (slotUsed[candidate])
				return candidate;
		}
		return s;  // no slot has data
	}

	// Copy the values that Hosking uses at this moment to a slot.
	void save(int s, HoskingHostBase* host, bool withUndo, float sampleRate) {
		HoskingSnapSlot next;
		next.used = true;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i)
				next.cells[hoskingParamId(t, i)] = (int) std::round(host->inUse[t][i].load());
		}
		next.cells[HoskingSnapSlot::ROOT] = host->rootInUse;
		next.cells[HoskingSnapSlot::SCALE] = host->scaleInUse;
		// If the panel did not take the last undo data yet, keep that data.
		if (withUndo && !undoPending) {
			HoskingSnapSlot old = getSlot(s);
			undoSlot = s;
			undoUsed = old.used;
			for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
				undoCells[n] = old.cells[n];
			undoPending = true;
		}
		setSlot(s, next);
		savedSlot = s;
		savedFlash = (int) (0.7f * sampleRate);
	}

	// Finds Hosking, and finds out if this is the first Snap to the right of it.
	HoskingHostBase* findHost(bool& first) {
		first = true;
		Module* m = leftExpander.module;
		for (int n = 0; n < HOSKING_MAX_CHAIN && m; ++n) {
			if (m->model == modelHosking)
				return static_cast<HoskingHostBase*>(m);
			if (!hoskingIsExpander(m))
				return NULL;
			if (m->model == modelHoskingSnap)
				first = false;
			m = m->leftExpander.module;
		}
		return NULL;
	}

	void process(const ProcessArgs& args) override {
		bool first = true;
		HoskingHostBase* host = findHost(first);
		const bool inUse = host && first;
		link = !host ? LINK_NONE : (first ? LINK_FIRST : LINK_SECOND);

		// PLAY: the switch, or the gate if a cable is connected.
		bool play = params[PLAY_PARAM].getValue() > 0.5f;
		if (inputs[PLAY_INPUT].isConnected()) {
			float volts = inputs[PLAY_INPUT].getVoltage();
			if (volts >= 2.f)
				playGate = true;
			else if (volts <= 0.1f)
				playGate = false;
			play = playGate;
		}
		else {
			playGate = false;
		}
		playOn = play;

		// The RST, NEXT, and SLOT inputs have an effect only in PLAY. In LIVE you change the knobs
		// and save, and the slot that SAVE writes to must not change below your hands.
		// The triggers still read their inputs in LIVE, so that a pulse that started in LIVE
		// does not count when PLAY comes on.
		// RST, then NEXT. For 1 ms after a pulse at RST, NEXT has no effect. Thus a pulse at
		// both inputs at the same time gives the first slot.
		const bool reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 2.f);
		const bool next = nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 2.f);
		if (reset && play) {
			selected = firstSlot();
			nextIgnore = (int) (0.001f * args.sampleRate) + 1;
		}
		if (nextIgnore > 0)
			nextIgnore--;
		else if (next && play)
			selected = slotAfter(selected);

		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
			if (slotButtons[s].process(params[SLOT_PARAM + s].getValue() > 0.5f))
				selected = s;
		}

		// The SLOT voltage selects the slot that plays. 0 V to 10 V is divided into equal bands,
		// one for each slot with data (or one for each of the eight slots, if the menu item is
		// off). The lowest band is the slot with the lowest number. Outside 0 V to 10 V the bands
		// continue, and after the last slot comes the first. The slot changes only when the
		// voltage is clearly in a different band, so a voltage with a little noise at the edge of
		// a band does not make the slot jump.
		// While the voltage selects the slot, the selected slot is only the slot that SAVE writes to.
		// In LIVE the voltage has no effect: the slot in use is the selected slot.
		int slot = selected;
		int count = 0;
		if (play && inputs[SLOT_INPUT].isConnected()) {
			int list[HOSKING_SNAP_SLOTS];
			for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
				if (!skipEmpty || slotUsed[s])
					list[count++] = s;
			}
			if (count > 0) {
				const float volts = math::clamp(inputs[SLOT_INPUT].getVoltage(), -100.f, 100.f);
				const float pos = volts * count / HOSKING_SNAP_SLOT_RANGE;
				const float edge = HOSKING_SNAP_SLOT_EDGE * count / HOSKING_SNAP_SLOT_RANGE;
				// A save or a clear changes the number of bands. Then the old band has no meaning.
				if (count != slotBandCount || pos < slotBand - edge || pos > slotBand + 1.f + edge) {
					// Exactly 0 V and exactly 10 V are the two ends of the range, not the start of
					// the band after them.
					if (pos < 0.f && pos >= -edge)
						slotBand = 0;
					else if (pos >= count && pos <= count + edge)
						slotBand = count - 1;
					else
						slotBand = (int) std::floor(pos);
				}
				slot = list[hosking::positiveModulo(slotBand, count)];
			}
		}
		slotBandCount = count;
		byVoltage = count > 0;
		shownSlot = slot;

		bool save = saveButton.process(params[SAVE_PARAM].getValue() > 0.5f);
		bool saveByInput = saveTrigger.process(inputs[SAVE_INPUT].getVoltage(), 0.1f, 2.f);
		if ((save || saveByInput) && inUse)
			this->save(selected, host, save, args.sampleRate);
		if (savedFlash > 0)
			savedFlash--;

		// Tell Hosking what to play. An empty slot plays nothing: Hosking stays live.
		HoskingOverride wantedNow;
		wantedNow.atClock = atClock;
		// A track that goes from a slot to live continues from the values of the slot: Hosking
		// sets its knobs to them. This is for a change that you make by hand (the PLAY switch, a
		// TRACKS button, an empty slot). It is not for the PLAY gate and not for a SLOT voltage
		// that goes to an empty slot: these can change many times a second, and each change
		// would write to the knobs.
		const bool emptyByVoltage = play && byVoltage && !slotUsed[slot];
		wantedNow.keep = keepOnLive && !inputs[PLAY_INPUT].isConnected() && !emptyByVoltage;
		if (play && slotUsed[slot]) {
			wantedNow.slot = slot;
			wantedNow.key = setsKey;
			wantedNow.root = slotCells[slot][HoskingSnapSlot::ROOT];
			wantedNow.scaleIndex = slotCells[slot][HoskingSnapSlot::SCALE];
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				wantedNow.track[t] = params[TRACK_PARAM + t].getValue() > 0.5f;
				for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i)
					wantedNow.units[t][i] = slotCells[slot][hoskingParamId(t, i)];
			}
		}
		if (!(wantedNow == published)) {
			wanted.write(wantedNow);
			published = wantedNow;
		}

		hostSlot = inUse ? host->slotInUse.load() : -1;
		hostWaits = inUse && host->slotWaits;
	}

	// A bypassed Snap plays nothing: Hosking is live, immediately.
	void processBypass(const ProcessArgs&) override {
		HoskingOverride none;
		if (!(none == published)) {
			wanted.write(none);
			published = none;
		}
		playOn = false;
		hostSlot = -1;
		hostWaits = false;
	}

	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		resetData();
		refreshMenus();
	}

	// Initialize: all slots become empty, and the menu settings go to their defaults.
	void resetData() {
		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s)
			clearSlot(s);
		selected = 0;
		atClock = true;
		setsKey = true;
		keepOnLive = true;
		skipEmpty = true;
		undoPending = false;
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpPanelModule::dataToJson();
		json_object_set_new(rootJ, "selected", json_integer(selected));
		json_object_set_new(rootJ, "atClock", json_boolean(atClock));
		json_object_set_new(rootJ, "setsKey", json_boolean(setsKey));
		json_object_set_new(rootJ, "keepOnLive", json_boolean(keepOnLive));
		json_object_set_new(rootJ, "skipEmpty", json_boolean(skipEmpty));
		// One item for each slot: null for an empty slot.
		json_t* slotsJ = json_array();
		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
			HoskingSnapSlot slot = getSlot(s);
			if (!slot.used) {
				json_array_append_new(slotsJ, json_null());
				continue;
			}
			json_t* slotJ = json_object();
			json_t* valuesJ = json_array();
			for (int n = 0; n < HoskingSnapSlot::VALUES; ++n)
				json_array_append_new(valuesJ, json_integer(slot.cells[n]));
			json_object_set_new(slotJ, "values", valuesJ);
			json_object_set_new(slotJ, "root", json_integer(slot.cells[HoskingSnapSlot::ROOT]));
			json_object_set_new(slotJ, "scaleIndex", json_integer(slot.cells[HoskingSnapSlot::SCALE]));
			json_array_append_new(slotsJ, slotJ);
		}
		json_object_set_new(rootJ, "slots", slotsJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpPanelModule::dataFromJson(rootJ);
		if (!rootJ)
			return;
		json_t* value = NULL;
		if ((value = json_object_get(rootJ, "selected")))
			selected = hosking::clampValue((int) json_integer_value(value), 0, HOSKING_SNAP_SLOTS - 1);
		if ((value = json_object_get(rootJ, "atClock")))
			atClock = json_is_true(value);
		if ((value = json_object_get(rootJ, "setsKey")))
			setsKey = json_is_true(value);
		if ((value = json_object_get(rootJ, "keepOnLive")))
			keepOnLive = json_is_true(value);
		if ((value = json_object_get(rootJ, "skipEmpty")))
			skipEmpty = json_is_true(value);
		json_t* slotsJ = json_object_get(rootJ, "slots");
		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
			HoskingSnapSlot slot;
			json_t* slotJ = json_is_array(slotsJ) ? json_array_get(slotsJ, s) : NULL;
			json_t* valuesJ = json_is_object(slotJ) ? json_object_get(slotJ, "values") : NULL;
			if (json_is_array(valuesJ) && json_array_size(valuesJ) == (size_t) HoskingSnapSlot::VALUES) {
				slot.used = true;
				for (int n = 0; n < HoskingSnapSlot::VALUES; ++n)
					slot.cells[n] = (int) json_integer_value(json_array_get(valuesJ, n));
				slot.cells[HoskingSnapSlot::ROOT] = hosking::clampValue((int) json_integer_value(json_object_get(slotJ, "root")), 0, 11);
				slot.cells[HoskingSnapSlot::SCALE] = hosking::clampValue((int) json_integer_value(json_object_get(slotJ, "scaleIndex")), 0, (int) hosking::scaleDefinitions().size() - 1);
			}
			setSlot(s, slot);
		}
	}
};

// ---------------------------------------------------------------------------
// Rack undo
// ---------------------------------------------------------------------------

// A change of the data of one slot (SAVE button, or Clear slot in the menu).
struct HoskingSnapSlotAction : history::ModuleAction {
	int slot = 0;
	HoskingSnapSlot before;
	HoskingSnapSlot after;

	void set(const HoskingSnapSlot& data) {
		HoskingSnap* m = dynamic_cast<HoskingSnap*>(APP->engine->getModule(moduleId));
		if (m)
			m->setSlot(slot, data);
	}
	void undo() override {
		set(before);
	}
	void redo() override {
		set(after);
	}
};

// A change of the root note and the scale of Hosking (Copy slot to the Hosking knobs).
struct HoskingSnapKeyAction : history::ModuleAction {
	int oldRoot = 0, oldScale = 0, newRoot = 0, newScale = 0;

	void set(int root, int scale) {
		HoskingHostBase* host = dynamic_cast<HoskingHostBase*>(APP->engine->getModule(moduleId));
		if (host) {
			host->root = root;
			host->scaleIndex = scale;
		}
	}
	void undo() override {
		set(oldRoot, oldScale);
	}
	void redo() override {
		set(newRoot, newScale);
	}
};

// ---------------------------------------------------------------------------
// Panel layout (pixels; the panel is 120 x 380, which is 8 HP)
// ---------------------------------------------------------------------------

static const float HOSKING_SNAP_COLUMN_X[4] = {21.f, 47.f, 73.f, 99.f};  // slot and track buttons
static const float HOSKING_SNAP_SLOT_LABEL_Y = 77.f;
static const float HOSKING_SNAP_SLOT_Y = 96.f;        // first row of slot buttons
static const float HOSKING_SNAP_SLOT_ROW = 26.f;
static const float HOSKING_SNAP_TRACK_LABEL_Y = 153.f;
static const float HOSKING_SNAP_TRACK_Y = 172.f;
static const float HOSKING_SNAP_PAIR_X[2] = {34.f, 86.f};  // PLAY and SAVE, each with its jack below
static const float HOSKING_SNAP_PAIR_LABEL_Y = 216.f;
static const float HOSKING_SNAP_PAIR_Y = 236.f;
static const float HOSKING_SNAP_PAIR_JACK_Y = 272.f;
static const float HOSKING_SNAP_JACK_X[3] = {21.f, 60.f, 99.f};  // SLOT, NEXT, RST
static const float HOSKING_SNAP_JACK_LABEL_Y = 324.f;
static const float HOSKING_SNAP_JACK_Y = 345.f;  // the same row as the jacks of Hosking

// True in the bright half of a blink. For an item that waits for the next clock.
static inline bool hoskingSnapBlink() {
	return std::fmod(system::getTime(), 0.4) < 0.2;
}

struct HoskingSnapLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, colors.label);
		nvgFontSize(args.vg, 13);
		nvgText(args.vg, box.size.x / 2.f, 29, "hosking snap", nullptr);  // low: space below the screws
		nvgFontSize(args.vg, 10);
		nvgText(args.vg, box.size.x / 2.f, HOSKING_SNAP_SLOT_LABEL_Y, "SLOTS", nullptr);
		nvgText(args.vg, box.size.x / 2.f, HOSKING_SNAP_TRACK_LABEL_Y, "TRACKS", nullptr);
		nvgText(args.vg, HOSKING_SNAP_PAIR_X[0], HOSKING_SNAP_PAIR_LABEL_Y, "PLAY", nullptr);
		nvgText(args.vg, HOSKING_SNAP_PAIR_X[1], HOSKING_SNAP_PAIR_LABEL_Y, "SAVE", nullptr);
		static const char* const jackLabels[3] = {"SLOT", "NEXT", "RST"};
		for (int i = 0; i < 3; ++i)
			nvgText(args.vg, HOSKING_SNAP_JACK_X[i], HOSKING_SNAP_JACK_LABEL_Y, jackLabels[i], nullptr);
		// A line from the PLAY switch and the SAVE button to the jack that does the same function.
		nvgStrokeColor(args.vg, nvgRGB(150, 150, 150));
		nvgStrokeWidth(args.vg, 1.f);
		for (int i = 0; i < 2; ++i) {
			nvgBeginPath(args.vg);
			nvgMoveTo(args.vg, HOSKING_SNAP_PAIR_X[i], HOSKING_SNAP_PAIR_Y + 12.f);
			nvgLineTo(args.vg, HOSKING_SNAP_PAIR_X[i], HOSKING_SNAP_PAIR_JACK_Y - 14.f);
			nvgStroke(args.vg);
		}
	}
};

// Small LCD: the slot in use and its condition, or a message if Hosking does not use this module.
struct HoskingSnapDisplay : TransparentWidget {
	HoskingSnap* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawText(args);
		Widget::drawLayer(args, layer);
	}

	void drawText(const DrawArgs& args) {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 10);
		const float y = box.size.y / 2.f;
		int link = module ? module->link.load() : (int) HoskingSnap::LINK_FIRST;
		if (link != HoskingSnap::LINK_FIRST) {
			nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(args.vg, EP_LCD_DIM);
			nvgText(args.vg, box.size.x / 2.f, y, link == HoskingSnap::LINK_NONE ? "NO HOSKING" : "NOT IN USE", nullptr);
			return;
		}
		// The slot in use. For a moment after a save: the slot of the save (with a voltage at
		// SLOT, that can be a different slot).
		const bool saved = module && module->savedFlash > 0;
		int slot = module ? (saved ? module->savedSlot.load() : module->shownSlot.load()) : 0;
		bool plays = module && module->hostSlot == slot;
#ifdef HOSKING_SNAP_PREVIEW
		// The same sample condition as on the slot buttons (see HoskingSnapSlotButton).
		if (!module) {
			slot = 2;
			plays = true;
		}
#endif
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, EP_LCD_DIM);
		nvgText(args.vg, 6, y, "SLOT", nullptr);
		nvgFillColor(args.vg, EP_LCD_GREEN);
		nvgText(args.vg, 32, y, string::f("%d", slot + 1).c_str(), nullptr);

		// The condition of the slot, at the right.
		const char* text = "";
		NVGcolor color = EP_LCD_GREEN;
		if (saved) {
			text = "SAVED";
		}
		else if (module && module->hostWaits) {
			// Hosking makes the change at the next clock pulse.
			text = hoskingSnapBlink() ? "WAIT" : "";
		}
		else if (plays) {
			text = "PLAY";
			color = hoskingShade(HOSKING_SLOT_ON_DISPLAY, 1.f);
		}
		else if (!module || !module->slotUsed[slot]) {
			text = "EMPTY";
			color = EP_LCD_DIM;
		}
		nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, color);
		nvgText(args.vg, box.size.x - 6, y, text, nullptr);
	}
};

// A square button with a number, drawn as a small LCD. `filled` gives a bright square with a dark number.
static inline void hoskingSnapDrawSquare(NVGcontext* vg, math::Vec size, int number, NVGcolor color, bool filled, bool frame, NVGcolor frameColor = EP_LCD_GREEN) {
	if (filled) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 2.f, 2.f, size.x - 4.f, size.y - 4.f, 2.f);
		nvgFillColor(vg, color);
		nvgFill(vg);
	}
	if (frame) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 2.f, 2.f, size.x - 4.f, size.y - 4.f, 2.f);
		nvgStrokeColor(vg, frameColor);
		nvgStrokeWidth(vg, 1.3f);
		nvgStroke(vg);
	}
	std::shared_ptr<window::Font> font = hoskingFont();
	if (!font)
		return;
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, 12);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, filled ? EP_LCD_BACK : color);
	nvgText(vg, size.x / 2.f, size.y / 2.f + 0.5f, string::f("%d", number).c_str(), nullptr);
}

// Slot button. Click it to select the slot.
// Bright number = the slot has data. Green frame = the selected slot (SAVE writes to it).
// Violet square = Hosking plays the slot. While Hosking waits for the next clock, the frame of the
// slot that comes next blinks. With a voltage at SLOT, that slot can be a different slot from the
// selected slot: then its frame is violet.
struct HoskingSnapSlotButton : app::Switch {
	int slot = 0;

	HoskingSnapSlotButton() {
		momentary = true;
		box.size = Vec(22.f, 22.f);
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			HoskingSnap* m = dynamic_cast<HoskingSnap*>(module);
			bool used = m && m->slotUsed[slot];
			bool current = m ? m->selected == slot : slot == 0;
			bool plays = m && m->hostSlot == slot;
			bool waits = m && m->hostWaits && m->shownSlot == slot;
			bool byVoltage = m && m->byVoltage;
#ifdef HOSKING_SNAP_PREVIEW
			// Build with -DHOSKING_SNAP_PREVIEW to see saved slots and a slot that plays in a Rack screenshot (no module).
			if (!m) {
				used = slot < 5;
				current = plays = slot == 2;
			}
#endif
			const NVGcolor violet = hoskingShade(HOSKING_SLOT_ON_DISPLAY, 1.f);
			NVGcolor color = plays ? violet : (used ? EP_LCD_GREEN : nvgRGB(62, 76, 68));
			bool frame = false;
			NVGcolor frameColor = EP_LCD_GREEN;
			if (current && (!plays || byVoltage)) {
				frame = !waits || hoskingSnapBlink();
			}
			else if (waits && !plays) {
				frame = hoskingSnapBlink();
				frameColor = violet;
			}
			hoskingSnapDrawSquare(args.vg, box.size, slot + 1, color, plays, frame, frameColor);
		}
		Widget::drawLayer(args, layer);
	}
};

// Track button. Bright square in the colour of the track = the slots play on this track.
struct HoskingSnapTrackButton : app::Switch {
	int track = 0;

	HoskingSnapTrackButton() {
		box.size = Vec(22.f, 22.f);
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			engine::ParamQuantity* quantity = getParamQuantity();
			bool on = quantity ? quantity->getValue() > 0.5f : true;
			hoskingSnapDrawSquare(args.vg, box.size, track + 1, hoskingShade(hoskingTrackColor(track), on ? 1.f : 0.4f), on, false);
		}
		Widget::drawLayer(args, layer);
	}
};

// PLAY switch: a text switch that shows LIVE or PLAY. With a cable at the PLAY input, it shows the gate.
static const char* const HOSKING_SNAP_PLAY_LABELS[2] = {"LIVE", "PLAY"};

struct HoskingSnapPlaySwitch : EpTextSwitch {
	HoskingSnapPlaySwitch() {
		labels = HOSKING_SNAP_PLAY_LABELS;
		labelCount = 2;
		box.size = Vec(44.f, 20.f);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			HoskingSnap* m = dynamic_cast<HoskingSnap*>(module);
			int current = m ? (m->playOn ? 1 : 0) : index();
			epDrawTextSwitchText(args.vg, box.size, labels[current], labelCount, current);
		}
		Widget::drawLayer(args, layer);
	}
};

struct HoskingSnapWidget : EpModuleWidget {
	HoskingSnapWidget(HoskingSnap* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/HoskingSnap.svg")));

		HoskingSnapLabels* labels = new HoskingSnapLabels;
		labels->box.size = box.size;
		addChild(labels);

		HoskingSnapDisplay* display = new HoskingSnapDisplay;
		display->module = module;
		display->box.pos = Vec(10, 44);
		display->box.size = Vec(100, 18);
		addChild(display);

		for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
			Vec pos(HOSKING_SNAP_COLUMN_X[s % 4], HOSKING_SNAP_SLOT_Y + (s / 4) * HOSKING_SNAP_SLOT_ROW);
			HoskingSnapSlotButton* button = createParamCentered<HoskingSnapSlotButton>(pos, module, HoskingSnap::SLOT_PARAM + s);
			button->slot = s;
			addParam(button);
		}
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			HoskingSnapTrackButton* button = createParamCentered<HoskingSnapTrackButton>(Vec(HOSKING_SNAP_COLUMN_X[t], HOSKING_SNAP_TRACK_Y), module, HoskingSnap::TRACK_PARAM + t);
			button->track = t;
			addParam(button);
		}
		addParam(createParamCentered<HoskingSnapPlaySwitch>(Vec(HOSKING_SNAP_PAIR_X[0], HOSKING_SNAP_PAIR_Y), module, HoskingSnap::PLAY_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(HOSKING_SNAP_PAIR_X[1], HOSKING_SNAP_PAIR_Y), module, HoskingSnap::SAVE_PARAM));
		addInput(createInputCentered<EpInputJack>(Vec(HOSKING_SNAP_PAIR_X[0], HOSKING_SNAP_PAIR_JACK_Y), module, HoskingSnap::PLAY_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(HOSKING_SNAP_PAIR_X[1], HOSKING_SNAP_PAIR_JACK_Y), module, HoskingSnap::SAVE_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(HOSKING_SNAP_JACK_X[0], HOSKING_SNAP_JACK_Y), module, HoskingSnap::SLOT_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(HOSKING_SNAP_JACK_X[1], HOSKING_SNAP_JACK_Y), module, HoskingSnap::NEXT_INPUT));
		addInput(createInputCentered<EpInputJack>(Vec(HOSKING_SNAP_JACK_X[2], HOSKING_SNAP_JACK_Y), module, HoskingSnap::RESET_INPUT));

		epAddScrews(this);
	}

	void step() override {
		HoskingSnap* m = dynamic_cast<HoskingSnap*>(module);
		if (m && m->undoPending)
			addSaveToUndo(m);
		if (m && m->link == HoskingSnap::LINK_FIRST)
			addKeepToUndo(m);
		EpModuleWidget::step();
	}

	// Hosking set its knobs to the values of a slot in process(), because a track went from the
	// slot to live (menu item "LIVE continues from the slot"). Make the Rack undo step for it here.
	static void addKeepToUndo(HoskingSnap* m) {
		HoskingHostBase* host = hoskingFindHost(m);
		if (!host || !host->keptPending)
			return;
		history::ComplexAction* all = new history::ComplexAction;
		all->name = "continue from Hosking Snap slot";
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i) {
				const float oldValue = host->keptOld[t][i];
				const float newValue = host->keptNew[t][i];
				if (oldValue == newValue)
					continue;
				history::ParamChange* change = new history::ParamChange;
				change->moduleId = host->id;
				change->paramId = hoskingParamId(t, i);
				change->oldValue = oldValue;
				change->newValue = newValue;
				all->push(change);
			}
		}
		if (host->keptOldRoot != host->keptNewRoot || host->keptOldScale != host->keptNewScale) {
			HoskingSnapKeyAction* key = new HoskingSnapKeyAction;
			key->moduleId = host->id;
			key->oldRoot = host->keptOldRoot;
			key->oldScale = host->keptOldScale;
			key->newRoot = host->keptNewRoot;
			key->newScale = host->keptNewScale;
			all->push(key);
		}
		host->keptPending = false;
		if (all->isEmpty())
			delete all;
		else
			APP->history->push(all);
	}

	// The SAVE button saved a slot in process(). Make the Rack undo step for it here.
	static void addSaveToUndo(HoskingSnap* m) {
		HoskingSnapSlotAction* action = new HoskingSnapSlotAction;
		action->name = "save Hosking Snap slot";
		action->moduleId = m->id;
		action->slot = m->undoSlot;
		action->before.used = m->undoUsed;
		for (int n = 0; n < HoskingSnapSlot::CELLS; ++n)
			action->before.cells[n] = m->undoCells[n];
		action->after = m->getSlot(action->slot);
		m->undoPending = false;
		APP->history->push(action);
	}

	static void clearSlots(HoskingSnap* m, const std::vector<int>& slots) {
		history::ComplexAction* all = new history::ComplexAction;
		all->name = "clear Hosking Snap slot";
		for (int s : slots) {
			HoskingSnapSlotAction* action = new HoskingSnapSlotAction;
			action->moduleId = m->id;
			action->slot = s;
			action->before = m->getSlot(s);
			if (!action->before.used) {
				delete action;
				continue;
			}
			m->clearSlot(s);
			all->push(action);
		}
		if (all->isEmpty())
			delete all;
		else
			APP->history->push(all);
	}

	// Copy a slot to the knobs of Hosking, for the tracks that have their TRACKS button on.
	// With the menu item for the root note and the scale on, those two also go to Hosking.
	// Rack undo restores the old values.
	static void copyToKnobs(HoskingSnap* m, int s) {
		HoskingHostBase* host = hoskingFindHost(m);
		HoskingSnapSlot slot = m->getSlot(s);
		if (!host || !slot.used)
			return;
		history::ComplexAction* all = new history::ComplexAction;
		all->name = "copy Hosking Snap slot to the knobs";
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (m->params[HoskingSnap::TRACK_PARAM + t].getValue() < 0.5f)
				continue;
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i) {
				int id = hoskingParamId(t, i);
				engine::ParamQuantity* quantity = host->paramQuantities[id];
				float oldValue = host->params[id].getValue();
				float newValue = math::clamp((float) slot.cells[id], quantity->minValue, quantity->maxValue);
				if (oldValue == newValue)
					continue;
				APP->engine->setParamValue(host, id, newValue);
				history::ParamChange* change = new history::ParamChange;
				change->moduleId = host->id;
				change->paramId = id;
				change->oldValue = oldValue;
				change->newValue = newValue;
				all->push(change);
			}
		}
		if (m->setsKey) {
			HoskingSnapKeyAction* key = new HoskingSnapKeyAction;
			key->moduleId = host->id;
			key->oldRoot = host->root;
			key->oldScale = host->scaleIndex;
			key->newRoot = hosking::clampValue(slot.cells[HoskingSnapSlot::ROOT], 0, 11);
			key->newScale = hosking::clampValue(slot.cells[HoskingSnapSlot::SCALE], 0, (int) hosking::scaleDefinitions().size() - 1);
			if (key->oldRoot == key->newRoot && key->oldScale == key->newScale) {
				delete key;
			}
			else {
				key->redo();
				all->push(key);
			}
		}
		if (all->isEmpty())
			delete all;
		else
			APP->history->push(all);
	}

	void appendContextMenu(Menu* menu) override {
		HoskingSnap* m = dynamic_cast<HoskingSnap*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Slot change", {"At the next clock pulse of Hosking", "Immediately"},
			[=]() { return (size_t) (m->atClock.load() ? 0 : 1); },
			[=](size_t index) { m->atClock = index == 0; }));
		menu->addChild(createBoolMenuItem("Slots set the root note and the scale", "",
			[=]() { return m->setsKey.load(); },
			[=](bool on) { m->setsKey = on; }));
		menu->addChild(createBoolMenuItem("LIVE continues from the slot", "",
			[=]() { return m->keepOnLive.load(); },
			[=](bool on) { m->keepOnLive = on; }));
		menu->addChild(createBoolMenuItem("NEXT, RST, and SLOT use only slots with data", "",
			[=]() { return m->skipEmpty.load(); },
			[=](bool on) { m->skipEmpty = on; }));

		menu->addChild(new MenuSeparator);
		int slot = m->selected;
		bool canCopy = m->slotUsed[slot] && hoskingFindHost(m);
		menu->addChild(createMenuItem(string::f("Copy slot %d to the Hosking knobs", slot + 1), "", [=]() {
			copyToKnobs(m, slot);
		}, !canCopy));
		menu->addChild(createSubmenuItem("Clear slot", "", [=](Menu* submenu) {
			std::vector<int> used;
			for (int s = 0; s < HOSKING_SNAP_SLOTS; ++s) {
				if (!m->slotUsed[s])
					continue;
				used.push_back(s);
				submenu->addChild(createMenuItem(string::f("Slot %d", s + 1), "", [=]() {
					clearSlots(m, {s});
				}));
			}
			if (used.empty())
				submenu->addChild(createMenuLabel("All slots are empty"));
			else
				submenu->addChild(createMenuItem("All slots", "", [=]() {
					clearSlots(m, used);
				}));
		}));
		m->addPanelThemeMenu(menu);
	}
};

void HoskingSnap::configureMenuCommands() {
	Labels slots;
	for (int s = 1; s <= HOSKING_SNAP_SLOTS; ++s) slots.push_back(string::f("Slot %d", s));
	menuCommand("Copy slot to the Hosking knobs", slots, [this](ModuleWidget*, int s) {
		HoskingSnapWidget::copyToKnobs(this, s - 1);
	});
	slots.push_back("All slots");
	menuCommand("Clear slot", slots, [this](ModuleWidget*, int s) {
		std::vector<int> targets;
		for (int i = 0; i < HOSKING_SNAP_SLOTS; ++i)
			if (slotUsed[i] && (s == i + 1 || s > HOSKING_SNAP_SLOTS)) targets.push_back(i);
		HoskingSnapWidget::clearSlots(this, targets);
	});
}

Model* modelHoskingSnap = createModel<HoskingSnap, HoskingSnapWidget>("HoskingSnap");
