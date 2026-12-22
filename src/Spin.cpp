#include "plugin.hpp"
#include "EpUi.hpp"
#include "SpinCore.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <osdialog.h>

// Spin: a panel that mirrors the DJ TechTools MIDI Fighter Twister, and gives a voltage for each knob.
// 16 knobs with an LED ring and a colour bar, as on the hardware. Each knob has a CV output and a gate
// output (the push switch). One more output has all 16 CV voltages in one polyphonic cable.
//
// One module is one bank of 16 knobs. With more than one module, the middle side buttons of the Twister
// go to the previous or the next bank. The module of the bank in use controls the LEDs of the Twister.
//
// The module uses the "native mode" of the Twister firmware. In that mode the Twister sends steps and the
// module holds the values, so the resolution is not limited to 128 steps, and the module sets the ring
// style, the centre detent and the colour of each knob on the hardware. See SpinCore.hpp for the messages.
// Without a Twister, the module is a panel with 16 knobs that give voltages.

struct Spin;

// ---------------------------------------------------------------------------
// The hub: one connection to the Twister for all Spin modules
// ---------------------------------------------------------------------------

// The engine can run two modules at the same time on different threads, and the panel runs on a third
// thread. For that reason the small values are atomic, and `mutex` protects the MIDI ports, the bank
// owners and the record of what the Twister shows. The engine never waits for the mutex: it tries, and
// if the mutex is in use, it does the work some milliseconds later.
struct SpinHub {
	std::mutex mutex;
	Spin* owner[spin::BANKS];            // the module of each bank, or nullptr
	std::atomic<Spin*> master;           // the module that reads the MIDI input
	std::atomic<int> activeBank;         // the bank that the Twister controls and shows
	std::atomic<int> turns[spin::BANKS][spin::KNOBS];   // steps that the module of the bank did not use yet
	std::atomic<bool> pushed[spin::BANKS][spin::KNOBS];
	std::atomic<int> channel;            // MIDI channel of native mode (0 to 15)
	std::atomic<bool> connected;
	std::atomic<bool> enabled;           // false: the Twister is in its normal mode, for other programs
	std::atomic<bool> resend;            // true: send all settings to the Twister again
	std::atomic<int> firmwareDate;       // year * 10000 + month * 100 + day, or 0 if not known
	std::atomic<bool> highlight;         // true: the panels of the banks that the Twister does not control are dim
	std::atomic<int> modules;            // Spin modules that exist, with or without a bank
	midi::InputQueue* input = nullptr;   // made by the panel thread
	midi::Output* output = nullptr;
	spin::Cache cache;
	float keepAliveTimer = 0.f;
	float resendDelay = 0.f;
	float healTimer = 0.f;
	int healKnob = 0;
	double lastUiTime = 0.;
	// For tests: gets each message in place of the MIDI output.
	std::function<void(const spin::Message&)> sendHook;

	SpinHub() {
		for (int b = 0; b < spin::BANKS; ++b) {
			owner[b] = nullptr;
			for (int i = 0; i < spin::KNOBS; ++i) {
				turns[b][i].store(0);
				pushed[b][i].store(false);
			}
		}
		master.store(nullptr);
		activeBank.store(0);
		channel.store(spin::DEFAULT_CHANNEL);
		connected.store(false);
		enabled.store(true);
		resend.store(true);
		firmwareDate.store(0);
		highlight.store(false);
		modules.store(0);
	}

	// --- Functions that need the mutex. The caller locks it. ---

	void send(const spin::Message& m) {
		if (sendHook) {
			sendHook(m);
			return;
		}
		if (!output)
			return;
		midi::Message message;
		message.bytes.assign(m.bytes, m.bytes + m.size);
		// Rack writes this channel into each channel message. System exclusive messages have no channel.
		output->setChannel(channel.load());
		output->sendMessage(message);
	}

	void releaseAll(int bank) {
		for (int i = 0; i < spin::KNOBS; ++i) {
			pushed[bank][i].store(false);
			turns[bank][i].store(0);
		}
	}

	void changeBank(int bank) {
		int old = activeBank.load();
		if (bank < 0 || bank >= spin::BANKS || bank == old || !owner[bank])
			return;
		// A knob that is pushed during the change must not stay "pushed" in the old bank.
		releaseAll(old);
		activeBank.store(bank);
		resend.store(true);
	}

	void presentBanks(bool* present) {
		for (int b = 0; b < spin::BANKS; ++b)
			present[b] = owner[b] != nullptr;
	}

	// A message from the Twister.
	void handle(const uint8_t* bytes, int size) {
		if (size > 3) {
			int date = spin::identityDate(bytes, size);
			if (date > 0 && date != firmwareDate.load()) {
				firmwareDate.store(date);
				INFO("Spin: Twister firmware date %d", date);
			}
			return;
		}
		spin::Event e = spin::decode(bytes, size);
		if (e.type == spin::EVENT_NONE)
			return;
		// The user can change the system channel of the Twister. Use the channel that the Twister uses.
		channel.store(e.channel);
		int bank = activeBank.load();
		if (e.type == spin::EVENT_TURN) {
			turns[bank][e.index].fetch_add(e.value);
		}
		else if (e.type == spin::EVENT_PUSH) {
			pushed[bank][e.index].store(e.value != 0);
		}
		else if (e.type == spin::EVENT_SIDE && e.value) {
			bool present[spin::BANKS];
			presentBanks(present);
			if (e.index == spin::SIDE_PREVIOUS_BANK)
				changeBank(spin::nextBank(present, bank, -1));
			else if (e.index == spin::SIDE_NEXT_BANK)
				changeBank(spin::nextBank(present, bank, 1));
			else if (e.index == spin::SIDE_BOTTOM_LEFT || e.index == spin::SIDE_BOTTOM_RIGHT)
				// The two bottom buttons together set native mode off (or on), and the Twister then
				// forgets its LED settings. Send all again a short time after one of them is pushed.
				resendDelay = 1.5f;
		}
	}

	void closePorts() {
		delete input;
		delete output;
		input = nullptr;
		output = nullptr;
		connected.store(false);
	}

	// --- Functions that lock the mutex ---

	// A module comes into the rack. Returns its bank, or -1 if all banks are in use.
	int add(Spin* module, int wanted) {
		std::lock_guard<std::mutex> lock(mutex);
		bool present[spin::BANKS];
		presentBanks(present);
		bool first = true;
		for (int b = 0; b < spin::BANKS; ++b)
			if (present[b])
				first = false;
		int bank = spin::freeBank(present, wanted);
		if (bank < 0)
			return -1;
		owner[bank] = module;
		if (!master.load())
			master.store(module);
		if (first) {
			activeBank.store(bank);
			resend.store(true);
		}
		return bank;
	}

	// A module goes out of the rack.
	void remove(Spin* module) {
		std::lock_guard<std::mutex> lock(mutex);
		Spin* other = nullptr;
		int otherBank = -1;
		for (int b = 0; b < spin::BANKS; ++b) {
			if (owner[b] == module) {
				owner[b] = nullptr;
				releaseAll(b);
			}
			else if (owner[b] && !other) {
				other = owner[b];
				otherBank = b;
			}
		}
		if (master.load() == module)
			master.store(other);
		if (!other) {
			// The last module: give the Twister back to other programs.
			if (connected.load())
				send(spin::nativeModeMessage(false));
			closePorts();
			return;
		}
		if (!owner[activeBank.load()]) {
			activeBank.store(otherBank);
			resend.store(true);
		}
	}

	// Moves a module to a different bank. Returns false if a different module has that bank.
	bool move(Spin* module, int from, int to) {
		std::lock_guard<std::mutex> lock(mutex);
		if (to < 0 || to >= spin::BANKS || (owner[to] && owner[to] != module))
			return false;
		if (from == to)
			return true;
		if (from >= 0 && from < spin::BANKS && owner[from] == module) {
			owner[from] = nullptr;
			releaseAll(from);
		}
		owner[to] = module;
		if (activeBank.load() == from || !owner[activeBank.load()])
			activeBank.store(to);
		resend.store(true);
		return true;
	}

	bool bankIsFree(int bank, Spin* module) {
		std::lock_guard<std::mutex> lock(mutex);
		return bank >= 0 && bank < spin::BANKS && (!owner[bank] || owner[bank] == module);
	}

	// Makes a bank the bank that the Twister controls (a click on the bank display).
	void select(int bank) {
		std::lock_guard<std::mutex> lock(mutex);
		changeBank(bank);
	}

	// Engine: the same as select(), but it does not wait. Returns false if the mutex is in use.
	bool trySelect(int bank) {
		std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
		if (!lock.owns_lock())
			return false;
		changeBank(bank);
		return true;
	}

	// A message from the Twister, for tests.
	void receive(const uint8_t* bytes, int size) {
		std::lock_guard<std::mutex> lock(mutex);
		handle(bytes, size);
	}

	// Engine: reads the messages of the Twister. Each module calls this, but only the master does the work.
	void poll(Spin* caller, float time) {
		if (master.load() != caller)
			return;
		std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
		if (!lock.owns_lock())
			return;
		if (input) {
			midi::Message message;
			while (input->tryPop(&message, INT64_MAX))
				handle(message.bytes.data(), (int) message.bytes.size());
		}
		if (resendDelay > 0.f) {
			resendDelay -= time;
			if (resendDelay <= 0.f)
				resend.store(true);
		}
		if (connected.load() && enabled.load()) {
			// "Native mode on" each second. It does nothing if the mode is on. If the Twister lost the
			// mode (a new connection, or the two bottom buttons), this sets it on again.
			keepAliveTimer += time;
			if (keepAliveTimer >= 1.f) {
				keepAliveTimer = 0.f;
				send(spin::nativeModeMessage(true));
			}
		}
	}

	// Engine: the module of the bank in use gives what the Twister must show. Sends the differences.
	void show(const spin::Show* want, float time) {
		std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
		if (!lock.owns_lock())
			return;
		if (!connected.load() || !enabled.load())
			return;
		if (resend.exchange(false))
			cache.forgetAll();
		// Send the settings of one knob again each half second, also if nothing changed. If the Twister
		// lost its settings and the module did not see it, the LEDs are correct again after 8 seconds.
		healTimer += time;
		if (healTimer >= 0.5f) {
			healTimer = 0.f;
			cache.forget(healKnob);
			healKnob = (healKnob + 1) % spin::KNOBS;
		}
		// Not more than 12 messages in one call (10 ms), so the Twister is not flooded.
		int budget = 12;
		int ch = channel.load();
		for (int i = 0; i < spin::KNOBS; ++i)
			if (!cache.sync(i, want[i], ch, [this](const spin::Message& m) { send(m); }, budget))
				break;
	}

	// Panel thread, two times each second: finds the Twister and connects to it.
	void uiStep() {
		double now = system::getTime();
		if (now - lastUiTime < 0.5)
			return;
		lastUiTime = now;
		std::lock_guard<std::mutex> lock(mutex);
		bool any = false;
		for (int b = 0; b < spin::BANKS; ++b)
			if (owner[b])
				any = true;
		if (!any)
			return;
		if (!enabled.load()) {
			if (connected.load())
				send(spin::nativeModeMessage(false));
			closePorts();
			return;
		}
		// Find a MIDI device with the name of the Twister, for input and for output.
		int driverId = -1, inputId = -1, outputId = -1;
		for (int id : midi::getDriverIds()) {
			midi::Driver* driver = midi::getDriver(id);
			if (!driver)
				continue;
			int in = -1, out = -1;
			for (int deviceId : driver->getInputDeviceIds())
				if (in < 0 && isTwister(driver->getInputDeviceName(deviceId)))
					in = deviceId;
			for (int deviceId : driver->getOutputDeviceIds())
				if (out < 0 && isTwister(driver->getOutputDeviceName(deviceId)))
					out = deviceId;
			if (in >= 0 && out >= 0) {
				driverId = id;
				inputId = in;
				outputId = out;
				break;
			}
		}
		if (driverId < 0) {
			if (connected.load() || input)
				closePorts();
			return;
		}
		if (!input) {
			input = new midi::InputQueue;
			output = new midi::Output;
		}
		if (connected.load() && input->getDriverId() == driverId && input->getDeviceId() == inputId
			&& output->getDriverId() == driverId && output->getDeviceId() == outputId)
			return;
		input->setDriverId(driverId);
		input->setDeviceId(inputId);
		input->setChannel(-1);
		output->setDriverId(driverId);
		output->setDeviceId(outputId);
		connected.store(true);
		firmwareDate.store(0);
		keepAliveTimer = 0.f;
		send(spin::nativeModeMessage(true));
		send(spin::identityRequestMessage());
		resend.store(true);
		INFO("Spin: connected to the Twister (MIDI driver %d, input %d, output %d)", driverId, inputId, outputId);
	}

	static bool isTwister(const std::string& name) {
		return name.find("Midi Fighter Twister") != std::string::npos;
	}

	std::string status() {
		if (!enabled.load())
			return "Twister: not in use (normal mode)";
		if (!connected.load())
			return "Twister: not found";
		int date = firmwareDate.load();
		if (date <= 0)
			return "Twister: connected";
		std::string text = string::f("%04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
		if (date < spin::MINIMUM_FIRMWARE_DATE)
			return "Twister: firmware " + text + " is too old. Update it.";
		return "Twister: connected (firmware " + text + ")";
	}
};

static SpinHub spinHub;

// ---------------------------------------------------------------------------
// Module
// ---------------------------------------------------------------------------

struct Spin : EpDisplayModule {
	enum ParamId {
		ENUMS(KNOB_PARAM, spin::KNOBS),  // position of each knob, 0 to 1
		PARAMS_LEN
	};
	enum InputId {
		INPUTS_LEN
	};
	enum OutputId {
		ENUMS(CV_OUTPUT, spin::KNOBS),
		ENUMS(GATE_OUTPUT, spin::KNOBS),
		POLY_OUTPUT,
		POLY_GATE_OUTPUT,  // added after the first version: keep it last, so old patches keep their cables
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// The tooltip of a knob shows volts, and the name that you gave to the knob.
	struct KnobQuantity : ParamQuantity {
		// These read the module directly, not through the engine, so the tests can use them.
		float position() {
			return module ? module->params[paramId].getValue() : 0.f;
		}
		int range() {
			Spin* m = dynamic_cast<Spin*>(module);
			return m ? m->knobs[paramId - KNOB_PARAM].range : 0;
		}
		float getDisplayValue() override {
			return spin::toVolts(position(), range());
		}
		void setDisplayValue(float displayValue) override {
			setValue(spin::fromVolts(displayValue, range()));
		}
		std::string getLabel() override {
			Spin* m = dynamic_cast<Spin*>(module);
			int knob = paramId - KNOB_PARAM;
			if (m && m->knobs[knob].name[0])
				return std::string(m->knobs[knob].name) + string::f(" (knob %d)", knob + 1);
			return string::f("Knob %d", knob + 1);
		}
	};

	spin::KnobSettings knobs[spin::KNOBS];
	int bank = -1;          // 0 to 3, or -1 if the module has no bank
	int wantedBank = -1;    // the bank from the patch
	bool joined = false;    // the hub knows this module
	bool loaded = false;    // the settings came from a patch
	int resolution = 1;
	bool speedSensitive = true;
	int smoothing = 1;
	// The look of the plate behind the knobs: a colour from spin::FACES, or an image file.
	int face = 0;
	std::string faceImage;  // path of the image file
	int imageLevel = 2;     // brightness of the image: 50 %
	bool knobNumbers = true;  // the number of each knob shows in the middle of the knob

	bool toggled[spin::KNOBS];
	bool wasPushed[spin::KNOBS];
	std::atomic<bool> gate[spin::KNOBS];  // the gate output is high. The panel reads it for the colour.
	// The smoothed voltages are `double`. With `float`, the last small steps to a new value are lost in the
	// rounding, and the output stops before it gets there (a knob at fully right gave 9.99989 V, not 10 V).
	double smooth[spin::KNOBS];
	bool snap = true;  // the outputs go to their values without smoothing (after a load or a reset)
	double smoothStep = 1.;
	float smoothStepRate = 0.f;
	int smoothStepSetting = -1;
	int controlCounter = 0;
	float ledTimer = 0.f;

	// The parameter "Twister controls this bank": 1 on the module of the bank in use, 0 on the others.
	// A controller writes 1 to select this bank: a MIDI note or controller that a mapping module (VCV
	// MIDI-Map, MIDI-CAT) mapped to the bank display, or RackMCP. A write of 0 does nothing.
	int selectParam = 0;        // number of the parameter
	bool selectShown = false;   // the value that the module wrote to the parameter
	bool selectWanted = false;  // a controller asked for this bank, and the hub did not get the message yet

	int nameChars[spin::NAME_LENGTH];
	void configureMenus();

	void chooseImage() {
		// The name of a filter must not contain a comma or a colon: osdialog stops Rack if it does.
		std::string folder = faceImage.empty() ? asset::user("") : system::getDirectory(faceImage);
		osdialog_filters* filters = osdialog_filters_parse("PNG or JPEG image:png,jpg,jpeg");
		char* path = osdialog_file(OSDIALOG_OPEN, folder.c_str(), nullptr, filters);
		osdialog_filters_free(filters);
		if (path) {
			faceImage = path;
			face = spin::FACE_IMAGE;
			std::free(path);
		}
	}

	// The knobs that get a copy: all the knobs, the row of the source, or the column of the source.
	enum CopyGroup { COPY_ALL, COPY_ROW, COPY_COLUMN };

	void copyKnob(int knob, CopyGroup group) {
		for (int i = 0; i < spin::KNOBS; ++i) {
			if (i == knob || (group == COPY_ROW && i / 4 != knob / 4)
					|| (group == COPY_COLUMN && i % 4 != knob % 4)) continue;
			spin::KnobSettings copy = knobs[knob];
			copy.setName(knobs[i].name);
			knobs[i] = copy;
			setRange(i, copy.range);
		}
	}

	Spin() {
		spinHub.modules.fetch_add(1);
		for (auto& c : nameChars) c = ' ';
		configureMenus();
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		selectParam += PARAMS_LEN;
		paramQuantities[selectParam]->description = "Write 1 to make the Twister control this bank";
		for (int i = 0; i < spin::KNOBS; ++i) {
			configParam<KnobQuantity>(KNOB_PARAM + i, 0.f, 1.f, 0.f, string::f("Knob %d", i + 1), " V");
			configOutput(CV_OUTPUT + i, string::f("Knob %d CV", i + 1));
			configOutput(GATE_OUTPUT + i, string::f("Knob %d push switch gate", i + 1));
			toggled[i] = false;
			wasPushed[i] = false;
			gate[i].store(false);
			smooth[i] = 0.;
		}
		configOutput(POLY_OUTPUT, "All 16 knobs CV (polyphonic)");
		configOutput(POLY_GATE_OUTPUT, "All 16 push switch gates (polyphonic)");
	}

	~Spin() {
		leave();
		// "Highlight the active bank" is for all Spin modules, and each module saves it. A patch with no
		// Spin module starts with it off.
		if (spinHub.modules.fetch_sub(1) == 1)
			spinHub.highlight.store(false);
	}

	void join() {
		if (joined)
			return;
		joined = true;
		bank = spinHub.add(this, wantedBank);
		if (bank < 0)
			return;
		if (!loaded) {
			// A new module gets the colour of its bank.
			for (int i = 0; i < spin::KNOBS; ++i)
				knobs[i].colour = spin::BANK_COLOURS[bank];
		}
		else if (wantedBank >= 0 && wantedBank != bank) {
			// A copy of a module (Duplicate) gets a different bank than the bank in its data. Its knobs
			// are the knobs of a new module: default settings, the colour of the new bank, and all at
			// the start position. The settings of the module (face, resolution, smoothing) are copied.
			resetKnobs();
			for (int i = 0; i < spin::KNOBS; ++i)
				params[KNOB_PARAM + i].setValue(spin::defaultPosition(knobs[i].range));
			snap = true;
		}
	}

	void leave() {
		if (!joined)
			return;
		joined = false;
		spinHub.remove(this);
		bank = -1;
	}

	void onAdd(const AddEvent& e) override {
		Module::onAdd(e);
		join();
		refreshMenus();
	}

	void onRemove(const RemoveEvent& e) override {
		leave();
		Module::onRemove(e);
	}

	// Moves the module to a different bank. Returns false if a different module has that bank.
	bool setBank(int newBank) {
		if (!joined) {
			wantedBank = newBank;
			return true;
		}
		if (!spinHub.move(this, bank, newBank))
			return false;
		bank = newBank;
		return true;
	}

	bool isActive() {
		return bank >= 0 && spinHub.activeBank.load() == bank;
	}

	void setRange(int knob, int range) {
		knobs[knob].range = spin::clampInt(range, 0, spin::RANGE_COUNT - 1);
		// A double-click on the knob, or a push with the reset action, gives 0 V.
		if (paramQuantities[KNOB_PARAM + knob])
			paramQuantities[KNOB_PARAM + knob]->defaultValue = spin::defaultPosition(knobs[knob].range);
	}

	// The settings of the knobs go back to the defaults, with the colour of the bank. The positions of
	// the knobs do not change here.
	void resetKnobs() {
		for (int i = 0; i < spin::KNOBS; ++i) {
			knobs[i] = spin::KnobSettings();
			if (bank >= 0)
				knobs[i].colour = spin::BANK_COLOURS[bank];
			setRange(i, 0);
			toggled[i] = false;
		}
	}

	// The settings of the knobs and of the module go back to the defaults. The bank does not change.
	void resetSettings() {
		resetKnobs();
		resolution = 1;
		speedSensitive = true;
		smoothing = 1;
		face = 0;
		faceImage.clear();
		imageLevel = 2;
		knobNumbers = true;
		snap = true;
	}

	// 0: dark face. 1: light face. 2: image.
	int faceKind() {
		if (face == spin::FACE_IMAGE)
			return faceImage.empty() ? 0 : 2;
		return spin::faceIsLight(face) ? 1 : 0;
	}

	using EpDisplayModule::onReset;
	void onReset(const ResetEvent& e) override {
		for (auto& c : nameChars) c = ' ';
		resetSettings();
		EpDisplayModule::onReset(e);
	}

	// What the Twister must show for one knob.
	spin::Show showOf(int knob) {
		const spin::KnobSettings& k = knobs[knob];
		spin::Show s;
		s.style = (uint8_t) k.style;
		s.detent = spin::RANGES[k.range].bipolar ? 1 : 0;
		s.detentColour = 127;
		s.colour = gate[knob].load() ? k.pushColour : k.colour;
		s.speed = speedSensitive ? 1 : 0;
		s.maxStep = 0;
		s.position = (uint8_t) spin::ringPosition(params[KNOB_PARAM + knob].getValue());
		return s;
	}

	// The parameter "Twister controls this bank". This is done in the engine, not on the panel, so a mapped
	// MIDI note selects the bank also when the window of Rack is closed (Rack as a plugin in a DAW).
	void serviceSelect() {
		engine::Param& p = params[selectParam];
		bool active = isActive();
		// The parameter is 1 and the module did not write that: a controller asks for this bank.
		if (p.getValue() >= 0.5f && !selectShown && !active && bank >= 0)
			selectWanted = true;
		if (selectWanted) {
			if (bank < 0 || active)
				selectWanted = false;
			else if (spinHub.trySelect(bank)) {
				selectWanted = false;
				active = isActive();
			}
		}
		if (!selectWanted) {
			p.setValue(active ? 1.f : 0.f);
			selectShown = active;
		}
	}

	// The work that is not necessary for each sample: steps and pushes from the Twister, and the LEDs.
	void control(float time) {
		spinHub.poll(this, time);
		serviceSelect();
		if (bank < 0)
			return;
		float stepSize = 1.f / spin::RESOLUTION_STEPS[spin::clampInt(resolution, 0, spin::RESOLUTION_COUNT - 1)];
		for (int i = 0; i < spin::KNOBS; ++i) {
			const spin::KnobSettings& k = knobs[i];
			int steps = spinHub.turns[bank][i].exchange(0);
			bool push = spinHub.pushed[bank][i].load();
			if (push && !wasPushed[i]) {
				if (k.action == spin::PUSH_TOGGLE)
					toggled[i] = !toggled[i];
				else if (k.action == spin::PUSH_RESET)
					params[KNOB_PARAM + i].setValue(spin::defaultPosition(k.range));
			}
			wasPushed[i] = push;
			if (steps != 0) {
				float size = stepSize;
				if (k.action == spin::PUSH_FINE && push)
					size *= spin::FINE_FACTOR;
				float position = params[KNOB_PARAM + i].getValue() + steps * size;
				params[KNOB_PARAM + i].setValue(spin::clampFloat(position, 0.f, 1.f));
			}
			gate[i].store(k.action == spin::PUSH_TOGGLE ? toggled[i] : push);
		}
		ledTimer += time;
		if (ledTimer >= 0.01f) {
			if (isActive()) {
				spin::Show want[spin::KNOBS];
				for (int i = 0; i < spin::KNOBS; ++i)
					want[i] = showOf(i);
				spinHub.show(want, ledTimer);
			}
			ledTimer = 0.f;
		}
	}

	void service(const ProcessArgs& args) {
		if (++controlCounter >= 16) {
			controlCounter = 0;
			control(16.f * args.sampleTime);
		}
	}

	void process(const ProcessArgs& args) override {
		service(args);
		// Smoothing: each output moves to its value with a time constant, so a step makes no click.
		int setting = spin::clampInt(smoothing, 0, spin::SMOOTHING_COUNT - 1);
		if (setting != smoothStepSetting || args.sampleRate != smoothStepRate) {
			smoothStepSetting = setting;
			smoothStepRate = args.sampleRate;
			float time = spin::SMOOTHING_TIMES[setting];
			smoothStep = time > 0.f ? 1. - std::exp(-(double) args.sampleTime / time) : 1.;
		}
		for (int i = 0; i < spin::KNOBS; ++i) {
			float volts = spin::toVolts(params[KNOB_PARAM + i].getValue(), knobs[i].range);
			double difference = volts - smooth[i];
			// The last microvolt is one step, so the output is exactly the value of the knob.
			if (snap || std::fabs(difference) < 1e-6)
				smooth[i] = volts;
			else
				smooth[i] += difference * smoothStep;
			outputs[CV_OUTPUT + i].setVoltage((float) smooth[i]);
			outputs[POLY_OUTPUT].setVoltage((float) smooth[i], i);
			float gateVolts = gate[i].load() ? 10.f : 0.f;
			outputs[GATE_OUTPUT + i].setVoltage(gateVolts);
			outputs[POLY_GATE_OUTPUT].setVoltage(gateVolts, i);
		}
		outputs[POLY_OUTPUT].setChannels(spin::KNOBS);
		outputs[POLY_GATE_OUTPUT].setChannels(spin::KNOBS);
		snap = false;
	}

	// A bypassed module must continue to read the Twister, because it can be the master of the hub.
	void processBypass(const ProcessArgs& args) override {
		service(args);
		Module::processBypass(args);
	}

	static json_t* colourToJson(spin::Rgb c) {
		json_t* a = json_array();
		json_array_append_new(a, json_integer(c.r));
		json_array_append_new(a, json_integer(c.g));
		json_array_append_new(a, json_integer(c.b));
		return a;
	}
	static void colourFromJson(json_t* a, spin::Rgb& c) {
		if (!a || !json_is_array(a) || json_array_size(a) != 3)
			return;
		c.r = (uint8_t) spin::clampInt((int) json_integer_value(json_array_get(a, 0)), 0, 127);
		c.g = (uint8_t) spin::clampInt((int) json_integer_value(json_array_get(a, 1)), 0, 127);
		c.b = (uint8_t) spin::clampInt((int) json_integer_value(json_array_get(a, 2)), 0, 127);
	}

	json_t* dataToJson() override {
		json_t* root = EpDisplayModule::dataToJson();
		json_object_set_new(root, "bank", json_integer(joined ? bank : wantedBank));
		json_object_set_new(root, "resolution", json_integer(resolution));
		json_object_set_new(root, "speedSensitive", json_boolean(speedSensitive));
		json_object_set_new(root, "smoothing", json_integer(smoothing));
		json_object_set_new(root, "face", json_integer(face));
		json_object_set_new(root, "faceImage", json_string(faceImage.c_str()));
		json_object_set_new(root, "imageLevel", json_integer(imageLevel));
		json_object_set_new(root, "knobNumbers", json_boolean(knobNumbers));
		json_object_set_new(root, "highlightBank", json_boolean(spinHub.highlight.load()));
		json_t* list = json_array();
		for (int i = 0; i < spin::KNOBS; ++i) {
			const spin::KnobSettings& k = knobs[i];
			json_t* item = json_object();
			json_object_set_new(item, "name", json_string(k.name));
			json_object_set_new(item, "colour", colourToJson(k.colour));
			json_object_set_new(item, "pushColour", colourToJson(k.pushColour));
			json_object_set_new(item, "style", json_integer(k.style));
			json_object_set_new(item, "range", json_integer(k.range));
			json_object_set_new(item, "action", json_integer(k.action));
			json_object_set_new(item, "on", json_boolean(toggled[i]));
			json_array_append_new(list, item);
		}
		json_object_set_new(root, "knobs", list);
		return root;
	}

	void dataFromJson(json_t* root) override {
		EpDisplayModule::dataFromJson(root);
		for (auto& c : nameChars) c = ' ';
		loaded = true;
		json_t* j = json_object_get(root, "bank");
		if (j) {
			int saved = spin::clampInt((int) json_integer_value(j), -1, spin::BANKS - 1);
			if (joined) {
				// A preset or an undo on a module that is in the rack: move it, if the bank is free.
				if (saved >= 0)
					setBank(saved);
			}
			else
				wantedBank = saved;
		}
		if ((j = json_object_get(root, "resolution")))
			resolution = spin::clampInt((int) json_integer_value(j), 0, spin::RESOLUTION_COUNT - 1);
		if ((j = json_object_get(root, "speedSensitive")))
			speedSensitive = json_boolean_value(j);
		if ((j = json_object_get(root, "smoothing")))
			smoothing = spin::clampInt((int) json_integer_value(j), 0, spin::SMOOTHING_COUNT - 1);
		if ((j = json_object_get(root, "face")))
			face = spin::clampInt((int) json_integer_value(j), 0, spin::FACE_IMAGE);
		if ((j = json_object_get(root, "faceImage")) && json_is_string(j))
			faceImage = json_string_value(j);
		if ((j = json_object_get(root, "imageLevel")))
			imageLevel = spin::clampInt((int) json_integer_value(j), 0, spin::IMAGE_LEVEL_COUNT - 1);
		if ((j = json_object_get(root, "knobNumbers")))
			knobNumbers = json_boolean_value(j);
		if ((j = json_object_get(root, "highlightBank")))
			spinHub.highlight.store(json_boolean_value(j));
		json_t* list = json_object_get(root, "knobs");
		for (int i = 0; i < spin::KNOBS; ++i) {
			json_t* item = list ? json_array_get(list, i) : nullptr;
			if (!item)
				continue;
			spin::KnobSettings& k = knobs[i];
			if ((j = json_object_get(item, "name")) && json_is_string(j))
				k.setName(json_string_value(j));
			colourFromJson(json_object_get(item, "colour"), k.colour);
			colourFromJson(json_object_get(item, "pushColour"), k.pushColour);
			if ((j = json_object_get(item, "style")))
				k.style = spin::clampInt((int) json_integer_value(j), 0, spin::STYLE_COUNT - 1);
			if ((j = json_object_get(item, "range")))
				setRange(i, (int) json_integer_value(j));
			if ((j = json_object_get(item, "action")))
				k.action = spin::clampInt((int) json_integer_value(j), 0, spin::ACTION_COUNT - 1);
			if ((j = json_object_get(item, "on")))
				toggled[i] = json_boolean_value(j);
		}
		snap = true;
	}
};

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------

// The face of the Twister: a 4 x 4 grid of knobs on a dark plate.
static const float SPIN_PLATE_X = 10.f, SPIN_PLATE_Y = 42.f, SPIN_PLATE_W = 288.f, SPIN_PLATE_H = 320.f;
static const float SPIN_TITLE_Y = 21.f;  // in the middle between the top of the panel and the top of the plate
static const float SPIN_KNOB_X = 46.f, SPIN_KNOB_DX = 72.f;
static const float SPIN_KNOB_Y = 79.f, SPIN_KNOB_DY = 78.f;
static const float SPIN_NAME_DY = 40.f;  // from the centre of a knob down to its name
// The jacks: two 4 x 4 blocks in the same order as the knobs.
static const float SPIN_JACK_X = 320.f, SPIN_JACK_DX = 26.f;
// All jacks are outputs, so each group (CV, gate, polyphonic) is on an output plate (plugin rule).
// The column of output plates starts and ends level with the face of the Twister (y 42 to 362):
// CV plate 42 to 164, gate plate 167 to 289, bank display 294 to 310, polyphonic plate 315 to 362.
static const float SPIN_CV_Y = 69.f, SPIN_GATE_Y = 194.f, SPIN_JACK_DY = 26.f;
static const float SPIN_BLOCK_LABEL_DY = 18.f;  // from the centre of the first jack row up to the label of the block
static const float SPIN_COLUMN_X = 359.f;  // centre of the jack column
static const float SPIN_POLY_CV_X = 333.f, SPIN_POLY_GATE_X = 385.f;  // the two polyphonic jacks
static const float SPIN_BANK_Y = 294.f;  // the bank display, which also has the dot for the connection to the Twister
// The polyphonic jacks: label above the jack. The plate ends level with the bottom of the face.
static const float SPIN_POLY_LABEL_Y = 324.f;
static const float SPIN_POLY_Y = 345.f;
static const float SPIN_DIM = 0.55f;  // "Highlight the active bank": how dark the panel of a bank that is not active becomes

// The look of the plate behind the knobs, for the two widgets that draw on it.
struct SpinLook {
	int kind;           // 0: dark colour. 1: light colour. 2: image.
	int face;           // number in spin::FACES (for kind 0 and 1)
	std::string image;  // path of the image file (for kind 2)
	float level;        // brightness of the image
};
// In the module browser and in a Rack screenshot there is no module. Build with
// CXXFLAGS='-DSPIN_PREVIEW_FACE=3' make dist   or   CXXFLAGS='-DSPIN_PREVIEW_IMAGE="\"/path/file.png\""' make dist
// to see a face colour or an image in a Rack screenshot.
static SpinLook spinLook(Spin* m) {
	SpinLook look = {0, 0, "", 1.f};
	if (!m) {
#ifdef SPIN_PREVIEW_FACE
		look.face = spin::clampInt(SPIN_PREVIEW_FACE, 0, spin::FACE_COUNT - 1);
		look.kind = spin::faceIsLight(look.face) ? 1 : 0;
#endif
#ifdef SPIN_PREVIEW_IMAGE
		look.kind = 2;
		look.image = SPIN_PREVIEW_IMAGE;
		look.level = spin::IMAGE_LEVELS[2];
#endif
		return look;
	}
	look.kind = m->faceKind();
	look.face = spin::clampInt(m->face, 0, spin::FACE_COUNT - 1);
	if (look.kind == 2) {
		look.face = 0;
		look.image = m->faceImage;
		look.level = spin::IMAGE_LEVELS[spin::clampInt(m->imageLevel, 0, spin::IMAGE_LEVEL_COUNT - 1)];
	}
	return look;
}

static inline NVGcolor spinLedColour(spin::Rgb c, float alpha = 1.f) {
	return nvgRGBAf(c.r / 127.f, c.g / 127.f, c.b / 127.f, alpha);
}

// A knob as on the Twister: an endless knob with no pointer, a ring of 11 white LEDs, a detent LED at the
// top, and a colour bar at the bottom. The ring is the same calculation as in the Twister firmware.
struct SpinKnob : app::Knob {
	static constexpr float RING_RADIUS = 26.f;
	static constexpr float LED_RADIUS = 2.6f;
	static constexpr float CAP_RADIUS = 17.f;

	SpinKnob() {
		box.size = Vec(64.f, 64.f);
	}

	int knobIndex() {
		return math::clamp(paramId - Spin::KNOB_PARAM, 0, spin::KNOBS - 1);
	}

	static Vec ledPosition(Vec centre, int led) {
		// LED 0 is at 135 degrees left of the top, LED 10 at 135 degrees right of the top.
		float angle = (-135.f + 27.f * led - 90.f) * M_PI / 180.f;
		return Vec(centre.x + RING_RADIUS * std::cos(angle), centre.y + RING_RADIUS * std::sin(angle));
	}

	static void barPath(NVGcontext* vg, Vec centre) {
		nvgBeginPath(vg);
		nvgArc(vg, centre.x, centre.y, RING_RADIUS, 62.f * M_PI / 180.f, 118.f * M_PI / 180.f, NVG_CW);
		nvgLineCap(vg, NVG_ROUND);
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		Vec c = box.size.div(2);
		// LEDs and colour bar, off. Their colour is a little lighter than a dark face, and darker than a
		// light face. On an image they are dark and partly transparent.
		SpinLook look = spinLook(dynamic_cast<Spin*>(module));
		int kind = look.kind;
		NVGcolor ledOff, barOff;
		if (kind == 2) {
			ledOff = nvgRGBA(12, 12, 14, 165);
			barOff = nvgRGBA(12, 12, 14, 150);
		}
		else {
			const spin::Face& f = spin::FACES[look.face];
			// On a light face the LEDs that are off are faint, so the LEDs that are on (white, with a dark edge) are clear.
			int led = kind == 1 ? -34 : 30, bar = kind == 1 ? -34 : 20;
			ledOff = nvgRGB(spin::clampInt(f.r + led, 0, 255), spin::clampInt(f.g + led, 0, 255), spin::clampInt(f.b + led + 4, 0, 255));
			barOff = nvgRGB(spin::clampInt(f.r + bar, 0, 255), spin::clampInt(f.g + bar, 0, 255), spin::clampInt(f.b + bar + 3, 0, 255));
		}
		for (int i = 0; i < spin::RING_LEDS; ++i) {
			Vec p = ledPosition(c, i);
			nvgBeginPath(vg);
			nvgCircle(vg, p.x, p.y, LED_RADIUS);
			nvgFillColor(vg, ledOff);
			nvgFill(vg);
		}
		barPath(vg, c);
		nvgStrokeColor(vg, barOff);
		nvgStrokeWidth(vg, 6.f);
		nvgStroke(vg);
		// Knob cap.
		nvgBeginPath(vg);
		nvgCircle(vg, c.x, c.y, CAP_RADIUS);
		nvgFillColor(vg, nvgRGB(9, 9, 10));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, c.x, c.y, CAP_RADIUS - 2.4f);
		nvgFillPaint(vg, nvgRadialGradient(vg, c.x - 4.f, c.y - 5.f, 2.f, 22.f, nvgRGB(62, 62, 67), nvgRGB(17, 17, 19)));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, c.x, c.y, CAP_RADIUS * 0.5f);
		nvgFillColor(vg, nvgRGB(27, 27, 30));
		nvgFill(vg);
		nvgStrokeColor(vg, nvgRGB(46, 46, 51));
		nvgStrokeWidth(vg, 0.6f);
		nvgStroke(vg);
		// The number of the knob, in the middle of the cap.
		Spin* m = dynamic_cast<Spin*>(module);
		std::shared_ptr<window::Font> font = epFont();
		if (font && (!m || m->knobNumbers)) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 11);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, nvgRGB(150, 150, 158));
			nvgText(vg, c.x, c.y + 0.5f, string::f("%d", knobIndex() + 1).c_str(), nullptr);
		}
		Widget::draw(args);
	}

	// The lit LEDs are in layer 1, so they stay bright when the room lights of Rack are low.
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawLights(args.vg);
		Widget::drawLayer(args, layer);
	}

	void drawLights(NVGcontext* vg) {
		Spin* m = dynamic_cast<Spin*>(module);
		int knob = knobIndex();
		// In the module browser there is no module: show a sample.
		spin::KnobSettings sample;
		const spin::KnobSettings& k = m ? m->knobs[knob] : sample;
		float position = m ? m->params[paramId].getValue() : (knob * 5 % spin::KNOBS) / 15.f;
		bool lit = m && m->gate[knob].load();
		// The knobs of a bank that the Twister does not control at this time are dim.
		float level = (!m || m->isActive()) ? 1.f : 0.4f;
		bool bipolar = spin::RANGES[k.range].bipolar;
		int lookKind = spinLook(m).kind;
		bool outline = lookKind != 0;
		spin::Ring ring = spin::ringPattern(spin::ringPosition(position), k.style, bipolar, 127);
		Vec c = box.size.div(2);

		for (int i = 0; i < spin::RING_LEDS; ++i) {
			if (ring.led[i] <= 0.f)
				continue;
			Vec p = ledPosition(c, i);
			float a = ring.led[i] * level;
			nvgBeginPath(vg);
			nvgCircle(vg, p.x, p.y, LED_RADIUS * 1.7f);
			nvgFillColor(vg, nvgRGBAf(1.f, 1.f, 1.f, 0.10f * a));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, p.x, p.y, LED_RADIUS);
			nvgFillColor(vg, nvgRGBAf(0.96f, 0.96f, 1.f, a));
			nvgFill(vg);
			if (outline) {
				// On a light face or an image, a dark edge shows which LEDs are on.
				nvgStrokeColor(vg, nvgRGBAf(0.1f, 0.1f, 0.12f, (lookKind == 1 ? 0.95f : 0.75f) * a));
				nvgStrokeWidth(vg, lookKind == 1 ? 1.5f : 0.9f);
				nvgStroke(vg);
			}
		}
		if (ring.detentRed > 0.f || ring.detentBlue > 0.f) {
			// The detent LED is at the top, where LED 5 is.
			Vec p = ledPosition(c, 5);
			NVGcolor colour = nvgRGBAf(ring.detentRed, 0.25f * ring.detentBlue, ring.detentBlue, level);
			nvgBeginPath(vg);
			nvgCircle(vg, p.x, p.y, LED_RADIUS * 1.7f);
			nvgFillColor(vg, nvgTransRGBAf(colour, 0.2f * level));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, p.x, p.y, LED_RADIUS);
			nvgFillColor(vg, colour);
			nvgFill(vg);
		}
		spin::Rgb colour = lit ? k.pushColour : k.colour;
		if (!spin::sameColour(colour, spin::COLOUR_OFF)) {
			barPath(vg, c);
			nvgStrokeColor(vg, spinLedColour(colour, 0.22f * level));
			nvgStrokeWidth(vg, 11.f);
			nvgStroke(vg);
			barPath(vg, c);
			nvgStrokeColor(vg, spinLedColour(colour, level));
			nvgStrokeWidth(vg, 6.f);
			nvgStroke(vg);
		}
	}

	void appendContextMenu(ui::Menu* menu) override;
};

constexpr float SpinKnob::RING_RADIUS;
constexpr float SpinKnob::LED_RADIUS;
constexpr float SpinKnob::CAP_RADIUS;

// Colour selection in a menu: three rows of colours. Click a colour to use it. The menu stays open.
struct SpinSwatches : widget::OpaqueWidget {
	static const int COLUMNS = 12;
	static const int ROWS = 3;
	static constexpr float CELL = 18.f;
	static constexpr float MARGIN = 6.f;
	Spin* module = nullptr;
	int knob = 0;
	bool push = false;  // true: the colour while the knob is pushed

	SpinSwatches() {
		box.size = Vec(COLUMNS * CELL + 2.f * MARGIN, ROWS * CELL + 2.f * MARGIN);
	}

	static spin::Rgb colourAt(int row, int column) {
		if (row == 0)
			return spin::fromHsv(column / (float) COLUMNS, 1.f, 1.f);  // strong colours
		if (row == 1)
			return spin::fromHsv(column / (float) COLUMNS, 0.55f, 1.f);  // light colours
		if (column == 0)
			return spin::COLOUR_WHITE;
		if (column == 1)
			return spin::COLOUR_OFF;
		return spin::fromHsv((column - 2) / 10.f, 1.f, 0.3f);  // dim colours
	}

	spin::Rgb& target() {
		return push ? module->knobs[knob].pushColour : module->knobs[knob].colour;
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		for (int row = 0; row < ROWS; ++row) {
			for (int column = 0; column < COLUMNS; ++column) {
				spin::Rgb colour = colourAt(row, column);
				float x = MARGIN + column * CELL + 1.5f;
				float y = MARGIN + row * CELL + 1.5f;
				float size = CELL - 3.f;
				nvgBeginPath(vg);
				nvgRoundedRect(vg, x, y, size, size, 3.f);
				nvgFillColor(vg, spinLedColour(colour));
				nvgFill(vg);
				if (spin::sameColour(colour, spin::COLOUR_OFF)) {
					// "Off": a dark square with a diagonal line.
					nvgStrokeColor(vg, nvgRGB(120, 120, 120));
					nvgStrokeWidth(vg, 1.f);
					nvgStroke(vg);
					nvgBeginPath(vg);
					nvgMoveTo(vg, x + 3.f, y + size - 3.f);
					nvgLineTo(vg, x + size - 3.f, y + 3.f);
					nvgStroke(vg);
				}
				if (module && spin::sameColour(colour, target())) {
					nvgBeginPath(vg);
					nvgRoundedRect(vg, x - 1.5f, y - 1.5f, size + 3.f, size + 3.f, 4.f);
					nvgStrokeColor(vg, nvgRGB(255, 255, 255));
					nvgStrokeWidth(vg, 1.5f);
					nvgStroke(vg);
				}
			}
		}
	}

	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			int column = (int) std::floor((e.pos.x - MARGIN) / CELL);
			int row = (int) std::floor((e.pos.y - MARGIN) / CELL);
			if (column >= 0 && column < COLUMNS && row >= 0 && row < ROWS)
				target() = colourAt(row, column);
		}
		e.consume(this);
	}
};

constexpr float SpinSwatches::CELL;
constexpr float SpinSwatches::MARGIN;

// Text field in the menu of a knob, for the name of the knob. Enter closes the menu.
struct SpinNameField : ui::TextField {
	Spin* module = nullptr;
	int knob = 0;

	SpinNameField() {
		box.size.x = 140.f;
		placeholder = "Name (8 characters)";
	}

	void step() override {
		APP->event->setSelectedWidget(this);
		ui::TextField::step();
	}

	void onChange(const ChangeEvent& e) override {
		ui::TextField::onChange(e);
		if (module)
			module->knobs[knob].setName(string::uppercase(text).c_str());
	}

	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
			ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
			if (overlay)
				overlay->requestDelete();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};

// Rack's numeric field reclaims focus every frame. Close its menu before editing a name.
struct SpinRenameItem : ui::MenuItem {
	Spin* module = nullptr;
	int knob = 0;

	void populateEditor(ui::Menu* menu) {
		menu->addChild(createMenuLabel(string::f("Knob %d name (max 8)", knob + 1)));
		auto* field = new SpinNameField;
		field->module = module;
		field->knob = knob;
		field->text = module->knobs[knob].name;
		field->selectAll();
		menu->addChild(field);
	}

	void onAction(const ActionEvent& e) override {
		populateEditor(createMenu());
		e.consume(this);
	}
};

static std::vector<std::string> spinNames(const char* const* names, int count) {
	std::vector<std::string> list;
	for (int i = 0; i < count; ++i)
		list.push_back(names[i]);
	return list;
}

static std::vector<std::string> spinRangeNames() {
	std::vector<std::string> list;
	for (int i = 0; i < spin::RANGE_COUNT; ++i)
		list.push_back(std::string(spin::RANGES[i].name) + (spin::RANGES[i].bipolar ? "  (centre detent)" : ""));
	return list;
}

// Share the order of the on-screen swatches. The four default bank colours
// are also selectable. Leave unrecognised colours from older patches intact.
static const std::vector<spin::Rgb>& spinPalette() {
	static const auto colors = []() {
		std::vector<spin::Rgb> result;
		for (int r = 0; r < SpinSwatches::ROWS; ++r)
			for (int c = 0; c < SpinSwatches::COLUMNS; ++c)
				result.push_back(SpinSwatches::colourAt(r, c));
		for (auto c : spin::BANK_COLOURS) result.push_back(c);
		return result;
	}();
	return colors;
}

void Spin::configureMenus() {
	menuToggle("Use the Twister", spinHub.enabled);
	menuCommand("Send all settings to the Twister again", {"Send"},
		[](ModuleWidget*, int) { spinHub.resend = true; });
	menuSetting("Bank", 0, spin::BANKS, [this]() { return (joined ? bank : wantedBank) + 1; },
		[this](int v) { if (v) setBank(v - 1); }, {"None", "1", "2", "3", "4"});
	menuChoice("Knob resolution", resolution, spinNames(spin::RESOLUTION_NAMES, spin::RESOLUTION_COUNT));
	menuToggle("Fast turn gives larger steps", speedSensitive);
	menuChoice("Smoothing of the CV outputs", smoothing, spinNames(spin::SMOOTHING_NAMES, spin::SMOOTHING_COUNT));
	menuToggle("Knob numbers in the knobs", knobNumbers);
	Labels faces;
	for (auto& f : spin::FACES) faces.emplace_back(f.name);
	faces.push_back("Current image");
	menuSetting("Face colour", 0, spin::FACE_IMAGE, [this]() { return face; },
		[this](int v) { if (v != spin::FACE_IMAGE || !faceImage.empty()) face = v; }, faces);
	menuEdit("Open image file chooser", {"Choose file"}, [this](int) { chooseImage(); });
	menuChoice("Image brightness", imageLevel, spinNames(spin::IMAGE_LEVEL_NAMES, spin::IMAGE_LEVEL_COUNT));

	auto styles = spinNames(spin::STYLE_NAMES, spin::STYLE_COUNT);
	auto ranges = spinRangeNames();
	auto actions = spinNames(spin::ACTION_NAMES, spin::ACTION_COUNT);
	Labels numbers;
	Labels colors = {"Custom"};
	for (auto c : spinPalette())
		colors.push_back(string::f("#%02X%02X%02X", c.r * 255 / 127, c.g * 255 / 127, c.b * 255 / 127));
	for (int i = 0; i < spin::KNOBS; ++i) {
		std::string prefix = string::f("Knob %d ", i + 1);
		numbers.push_back(std::to_string(i + 1));
		menuChoice(prefix + "ring style", knobs[i].style, styles);
		menuSetting(prefix + "range", 0, spin::RANGE_COUNT - 1, [this, i]() { return knobs[i].range; },
			[this, i](int v) { setRange(i, v); }, ranges);
		menuChoice(prefix + "push action", knobs[i].action, actions);
		for (int push = 0; push < 2; ++push) {
			auto& rgb = push ? knobs[i].pushColour : knobs[i].colour;
			menuSetting(prefix + (push ? "colour while pushed" : "colour"), 0, int(spinPalette().size()),
				[&rgb]() {
					int j = 0;
					for (auto c : spinPalette()) {
						++j;
						if (spin::sameColour(c, rgb)) return j;
					}
					return 0;
				}, [&rgb](int v) { if (v) rgb = spinPalette()[v - 1]; }, colors);
		}
	}
	menuEdit("All knobs ring style", styles, [this](int v) {
		for (auto& k : knobs) k.style = v - 1;
	});
	menuEdit("All knobs range", ranges, [this](int v) {
		for (int i = 0; i < spin::KNOBS; ++i) setRange(i, v - 1);
	});
	menuEdit("All knobs push action", actions, [this](int v) {
		for (auto& k : knobs) k.action = v - 1;
	});
	menuEdit("Copy knob settings to row", numbers, [this](int v) { copyKnob(v - 1, COPY_ROW); });
	menuEdit("Copy knob settings to all", numbers, [this](int v) { copyKnob(v - 1, COPY_ALL); });

	// Rack parameters are numbers. Stage up to eight printable ASCII characters
	// and apply them to a specific knob in the same transaction.
	for (int i = 0; i < spin::NAME_LENGTH; ++i)
		menuNumber(string::f("Name character %d (ASCII)", i + 1), nameChars[i], 32, 126);
	menuEdit("Rename knob", numbers, [this](int v) {
		std::string name;
		for (auto& c : nameChars) {
			name += char(c);
			c = ' ';
		}
		while (!name.empty() && name.back() == ' ') name.pop_back();
		knobs[v - 1].setName(string::uppercase(name).c_str());
	});
	// New menu parameters go at the end, so the numbers of the parameters above do not change.
	menuEdit("Copy knob settings to column", numbers, [this](int v) { copyKnob(v - 1, COPY_COLUMN); });
	// The bank display on the panel is the control of this parameter. See serviceSelect().
	selectParam = int(bindings.size());
	menuSetting("Twister controls this bank", 0, 1, [this]() { return isActive() ? 1 : 0; },
		[this](int v) { if (v && bank >= 0) spinHub.select(bank); }, {"Off", "On"});
	menuToggle("Highlight the active bank", spinHub.highlight);
}

void SpinKnob::appendContextMenu(ui::Menu* menu) {
	Spin* m = dynamic_cast<Spin*>(module);
	if (!m)
		return;
	int knob = knobIndex();
	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuLabel(string::f("Knob %d", knob + 1)));

	auto* rename = createMenuItem<SpinRenameItem>("Rename knob...", m->knobs[knob].name);
	rename->module = m;
	rename->knob = knob;
	menu->addChild(rename);

	menu->addChild(createSubmenuItem("Colour", "", [=](ui::Menu* sub) {
		SpinSwatches* swatches = new SpinSwatches;
		swatches->module = m;
		swatches->knob = knob;
		sub->addChild(swatches);
	}));
	menu->addChild(createSubmenuItem("Colour while pushed", "", [=](ui::Menu* sub) {
		SpinSwatches* swatches = new SpinSwatches;
		swatches->module = m;
		swatches->knob = knob;
		swatches->push = true;
		sub->addChild(swatches);
	}));
	menu->addChild(createIndexSubmenuItem("Ring style", spinNames(spin::STYLE_NAMES, spin::STYLE_COUNT),
		[=]() { return (size_t) m->knobs[knob].style; },
		[=](size_t value) { m->knobs[knob].style = (int) value; }));
	menu->addChild(createIndexSubmenuItem("Range", spinRangeNames(),
		[=]() { return (size_t) m->knobs[knob].range; },
		[=](size_t value) { m->setRange(knob, (int) value); }));
	menu->addChild(createIndexSubmenuItem("Push action", spinNames(spin::ACTION_NAMES, spin::ACTION_COUNT),
		[=]() { return (size_t) m->knobs[knob].action; },
		[=](size_t value) { m->knobs[knob].action = (int) value; }));

	menu->addChild(createSubmenuItem("Copy the settings of this knob to", "", [=](ui::Menu* sub) {
		sub->addChild(createMenuItem("The knobs of this row", "", [=]() { m->copyKnob(knob, Spin::COPY_ROW); }));
		sub->addChild(createMenuItem("The knobs of this column", "", [=]() { m->copyKnob(knob, Spin::COPY_COLUMN); }));
		sub->addChild(createMenuItem("All knobs of this module", "", [=]() { m->copyKnob(knob, Spin::COPY_ALL); }));
	}));
}

// The parts of the panel that are not controls: title, the dark plate, labels, and the names of the knobs.
// Below each knob: its name. If the numbers do not show in the knobs, a knob with no name has its
// number here. `lit`: the names in the colour of a lit display, for the panel of the active bank.
static void spinDrawNames(NVGcontext* vg, Spin* module, int kind, bool lit) {
	std::shared_ptr<window::Font> font = epFont();
	if (!font)
		return;
	bool numbersInKnobs = !module || module->knobNumbers;
	nvgFontFaceId(vg, font->handle);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	for (int i = 0; i < spin::KNOBS; ++i) {
		float x = SPIN_KNOB_X + SPIN_KNOB_DX * (i % 4);
		float y = SPIN_KNOB_Y + SPIN_KNOB_DY * (i / 4) + SPIN_NAME_DY;
		const char* name = module ? module->knobs[i].name : "";
#ifdef SPIN_PREVIEW_HIGHLIGHT
		static const char* const samples[4] = {"CUTOFF", "RESO", "DECAY", "LEVEL"};
		if (i < 4)
			name = samples[i];
#endif
		if (name[0]) {
			nvgFontSize(vg, 10);
			if (lit)
				nvgFillColor(vg, nvgRGB(255, 255, 255));
			else
				nvgFillColor(vg, kind == 1 ? nvgRGB(40, 40, 46) : (kind == 2 ? nvgRGB(240, 240, 244) : nvgRGB(200, 200, 208)));
			nvgText(vg, x, y, name, nullptr);
		}
		else if (!numbersInKnobs && !lit) {
			nvgFontSize(vg, 9);
			nvgFillColor(vg, kind == 1 ? nvgRGB(104, 104, 110) : (kind == 2 ? nvgRGBA(240, 240, 244, 150) : nvgRGB(96, 96, 104)));
			nvgText(vg, x, y, string::f("%d", i + 1).c_str(), nullptr);
		}
	}
}

struct SpinFace : EpPanelArtwork {
	Spin* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		NVGcontext* vg = args.vg;
		// The dark plate behind the knobs.
		nvgBeginPath(vg);
		nvgRoundedRect(vg, SPIN_PLATE_X, SPIN_PLATE_Y, SPIN_PLATE_W, SPIN_PLATE_H, 10.f);
		SpinLook look = spinLook(module);
		int kind = look.kind;
		std::shared_ptr<window::Image> image;
		if (kind == 2)
			image = APP->window->loadImage(look.image);
		int imageWidth = 0, imageHeight = 0;
		if (image)
			nvgImageSize(vg, image->handle, &imageWidth, &imageHeight);
		if (image && imageWidth > 0 && imageHeight > 0) {
			// The image fills the plate. The parts that do not fit (left and right, or top and bottom) are cut off.
			float scale = std::max(SPIN_PLATE_W / imageWidth, SPIN_PLATE_H / imageHeight);
			float w = imageWidth * scale, h = imageHeight * scale;
			float x = SPIN_PLATE_X + (SPIN_PLATE_W - w) / 2.f, y = SPIN_PLATE_Y + (SPIN_PLATE_H - h) / 2.f;
			nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, image->handle, 1.f));
			nvgFill(vg);
			// A black layer makes the image dim.
			nvgFillColor(vg, nvgRGBAf(0.f, 0.f, 0.f, 1.f - look.level));
			nvgFill(vg);
		}
		else {
			// A colour. (Also if the image file is not found: black.)
			const spin::Face& f = spin::FACES[look.face];
			nvgFillColor(vg, nvgRGB(f.r, f.g, f.b));
			nvgFill(vg);
			if (kind == 2)
				kind = 0;
		}
		nvgStrokeColor(vg, nvgRGB(120, 120, 120));
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);

		// Plates behind the outputs: the CV block, the gate block, and the two polyphonic jacks.
		// A block plate starts above its label and ends 4 px below its last row of jacks.
		const float jackLeft = SPIN_JACK_X, jackRight = SPIN_JACK_X + 3.f * SPIN_JACK_DX;
		const float blockHeight = EP_PLATE_TOP + SPIN_BLOCK_LABEL_DY + 3.f * SPIN_JACK_DY + 13.f + 4.f;
		epDrawOutputPlate(vg, colors.outputPlate, jackLeft, jackRight, SPIN_CV_Y - SPIN_BLOCK_LABEL_DY, blockHeight);
		epDrawOutputPlate(vg, colors.outputPlate, jackLeft, jackRight, SPIN_GATE_Y - SPIN_BLOCK_LABEL_DY, blockHeight);
		epDrawOutputPlate(vg, colors.outputPlate, jackLeft, jackRight, SPIN_POLY_LABEL_Y);

		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 15);  // the same title size as Hosking
		nvgText(vg, box.size.x / 2.f, SPIN_TITLE_Y, "spin", nullptr);
		nvgFontSize(vg, 10);
		nvgText(vg, SPIN_COLUMN_X, SPIN_CV_Y - SPIN_BLOCK_LABEL_DY, "CV", nullptr);
		nvgText(vg, SPIN_COLUMN_X, SPIN_GATE_Y - SPIN_BLOCK_LABEL_DY, "GATE", nullptr);
		nvgText(vg, SPIN_POLY_CV_X, SPIN_POLY_LABEL_Y, "POLY CV", nullptr);
		nvgText(vg, SPIN_POLY_GATE_X, SPIN_POLY_LABEL_Y, "POLY GT", nullptr);

		spinDrawNames(vg, module, kind, false);
	}
};

// LCD with the bank of the module. Bright: the Twister controls this bank. Click it to make the Twister
// control this bank. The dot at its left shows the connection to the Twister: green if the Twister is
// found, orange if its firmware is too old, dark if there is no Twister.
// Without a Twister the bank has no function, so the display shows NO TWISTER (not found) or
// TWISTER OFF (menu item "Use the Twister" is off) and not the bank. A Twister with firmware that is
// too old does not work with Spin, so the display shows OLD FIRMWARE: the user sees the cause on the
// panel, not only in the menu.
// The display is the control of the parameter "Twister controls this bank", so a mapping module (VCV
// MIDI-Map, MIDI-CAT) can map a MIDI note or controller to it: start the mapping, then click the display.
// The module browser and the manual picture show the connected condition.
// CXXFLAGS=-DSPIN_PREVIEW_STATUS=n make dist shows a condition in the headless screenshot:
// 0 connected, 1 firmware too old, 2 not found, 3 not in use.
enum SpinStatus { SPIN_CONNECTED, SPIN_OLD_FIRMWARE, SPIN_NOT_FOUND, SPIN_NOT_IN_USE };

static SpinStatus spinStatus(Spin* module) {
#ifdef SPIN_PREVIEW_STATUS
	return (SpinStatus) SPIN_PREVIEW_STATUS;
#endif
#ifdef EP_SCREENSHOTS
	return SPIN_CONNECTED;
#endif
	if (!module)
		return SPIN_CONNECTED;
	if (!spinHub.enabled.load())
		return SPIN_NOT_IN_USE;
	if (!spinHub.connected.load())
		return SPIN_NOT_FOUND;
	int date = spinHub.firmwareDate.load();
	return date > 0 && date < spin::MINIMUM_FIRMWARE_DATE ? SPIN_OLD_FIRMWARE : SPIN_CONNECTED;
}

// Menu item "Highlight the active bank". The panel of the bank that the Twister controls has a bright
// frame around its bank display and bright knob names. The panels of the other Spin modules are dim.
// Without a Twister that works, no bank is in control, so no panel changes.
// CXXFLAGS=-DSPIN_PREVIEW_HIGHLIGHT=n make dist shows a condition in the headless screenshot:
// 1 the active bank, 2 a bank that is not active.
enum SpinHighlight { SPIN_HIGHLIGHT_OFF, SPIN_HIGHLIGHT_ACTIVE, SPIN_HIGHLIGHT_DIM };

static SpinHighlight spinHighlight(Spin* module) {
#ifdef SPIN_PREVIEW_HIGHLIGHT
	return (SpinHighlight) SPIN_PREVIEW_HIGHLIGHT;
#endif
	if (!module || !spinHub.highlight.load() || spinStatus(module) != SPIN_CONNECTED)
		return SPIN_HIGHLIGHT_OFF;
	return module->isActive() ? SPIN_HIGHLIGHT_ACTIVE : SPIN_HIGHLIGHT_DIM;
}

struct SpinBankDisplay : app::ParamWidget {
	ui::Tooltip* tip = nullptr;

	~SpinBankDisplay() {
		closeTip();
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
		// The small square that Rack shows on a mapped control.
		ParamWidget::draw(args);
	}

	// The text of the tooltip. The name of the parameter ("Menu: ...") is for controllers, not for the panel.
	static std::string tipText(int bank, bool active, SpinStatus status) {
		if (status == SPIN_NOT_FOUND)
			return "No Twister found";
		if (status == SPIN_NOT_IN_USE)
			return "The Twister is not in use (menu: Use the Twister)";
		if (status == SPIN_OLD_FIRMWARE)
			return "The firmware of the Twister is too old. Update it.";
		if (bank < 0)
			return "No bank: all four banks are in use";
		if (active)
			return string::f("The Twister controls bank %d", bank + 1);
		return string::f("Click to make the Twister control bank %d", bank + 1);
	}

	void closeTip() {
		if (!tip)
			return;
		APP->scene->removeChild(tip);
		delete tip;
		tip = nullptr;
	}

	void onEnter(const EnterEvent& e) override {
		Spin* m = dynamic_cast<Spin*>(module);
		if (!settings::tooltips || tip || !m)
			return;
		tip = new ui::Tooltip;
		tip->text = tipText(m->bank, m->isActive(), spinStatus(m));
		APP->scene->addChild(tip);
	}

	void onLeave(const LeaveEvent& e) override {
		closeTip();
	}

	void step() override {
		Spin* m = dynamic_cast<Spin*>(module);
		if (tip && m)
			tip->text = tipText(m->bank, m->isActive(), spinStatus(m));
		ParamWidget::step();
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		Spin* module = dynamic_cast<Spin*>(this->module);
		std::shared_ptr<window::Font> font = epFont();
		if (layer == 1 && font) {
			const auto& ink = epDisplayInk(module);
			int bank = module ? module->bank : 0;
			bool active = !module || module->isActive();
			SpinStatus status = spinStatus(module);
			bool twister = status == SPIN_CONNECTED || status == SPIN_OLD_FIRMWARE;
			std::string text = bank >= 0 ? string::f("BANK %d", bank + 1) : "NO BANK";
			if (status == SPIN_NOT_FOUND)
				text = "NO TWISTER";
			else if (status == SPIN_NOT_IN_USE)
				text = "TWISTER OFF";
			else if (status == SPIN_OLD_FIRMWARE)
				text = "OLD FIRMWARE";
			nvgFontFaceId(args.vg, font->handle);
			nvgFontSize(args.vg, 10);
			nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(args.vg, !twister ? ink.dim : (status == SPIN_OLD_FIRMWARE ? nvgRGB(255, 160, 40)
				: (active ? ink.bright : ink.shade(0.4f))));
			// The dot is at the left. Text that is as wide as the display starts after the dot.
			float textX = status == SPIN_OLD_FIRMWARE ? box.size.x / 2.f + 6.f : box.size.x / 2.f;
			nvgText(args.vg, textX, box.size.y / 2.f, text.c_str(), nullptr);

			nvgBeginPath(args.vg);
			nvgCircle(args.vg, 11.f, box.size.y / 2.f, 3.f);
			nvgFillColor(args.vg, status == SPIN_OLD_FIRMWARE ? nvgRGB(255, 160, 40)
				: (status == SPIN_CONNECTED ? nvgRGB(46, 210, 95) : nvgRGB(52, 66, 58)));
			nvgFill(args.vg);

			if (spinHighlight(module) == SPIN_HIGHLIGHT_ACTIVE) {
				// A bright frame, with a soft glow around it.
				nvgBeginPath(args.vg);
				nvgRect(args.vg, -6.f, -6.f, box.size.x + 12.f, box.size.y + 12.f);
				nvgRoundedRect(args.vg, 0.f, 0.f, box.size.x, box.size.y, 3.f);
				nvgPathWinding(args.vg, NVG_HOLE);
				NVGcolor glow = ink.bright;
				glow.a = 0.45f;
				nvgFillPaint(args.vg, nvgBoxGradient(args.vg, 0.f, 0.f, box.size.x, box.size.y, 3.f, 5.f,
					glow, nvgRGBAf(glow.r, glow.g, glow.b, 0.f)));
				nvgFill(args.vg);
				nvgBeginPath(args.vg);
				nvgRoundedRect(args.vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 3.f);
				nvgStrokeColor(args.vg, ink.bright);
				nvgStrokeWidth(args.vg, 1.2f);
				nvgStroke(args.vg);
			}
		}
		Widget::drawLayer(args, layer);
	}

	void onButton(const ButtonEvent& e) override {
		Spin* m = dynamic_cast<Spin*>(module);
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && m && m->bank >= 0)
			spinHub.select(m->bank);
		// Rack records the click as a touch of the parameter. That is how a mapping module learns it.
		ParamWidget::onButton(e);
	}
};

struct SpinWidget : EpModuleWidget {
	SpinWidget(Spin* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Spin.svg")));

		SpinFace* face = new SpinFace;
		face->module = module;
		face->box.size = box.size;
		addChild(face);

		for (int i = 0; i < spin::KNOBS; ++i) {
			int row = i / 4, column = i % 4;
			addParam(createParamCentered<SpinKnob>(
				Vec(SPIN_KNOB_X + SPIN_KNOB_DX * column, SPIN_KNOB_Y + SPIN_KNOB_DY * row), module, Spin::KNOB_PARAM + i));
			float x = SPIN_JACK_X + SPIN_JACK_DX * column;
			addOutput(createOutputCentered<EpOutputJack>(Vec(x, SPIN_CV_Y + SPIN_JACK_DY * row), module, Spin::CV_OUTPUT + i));
			addOutput(createOutputCentered<EpOutputJack>(Vec(x, SPIN_GATE_Y + SPIN_JACK_DY * row), module, Spin::GATE_OUTPUT + i));
		}
		addOutput(createOutputCentered<EpOutputJack>(Vec(SPIN_POLY_CV_X, SPIN_POLY_Y), module, Spin::POLY_OUTPUT));
		addOutput(createOutputCentered<EpOutputJack>(Vec(SPIN_POLY_GATE_X, SPIN_POLY_Y), module, Spin::POLY_GATE_OUTPUT));

		SpinBankDisplay* bankDisplay = createParam<SpinBankDisplay>(
			Vec(SPIN_JACK_X - 10.f, SPIN_BANK_Y), module, module ? module->selectParam : 0);
		bankDisplay->box.size = Vec(3.f * SPIN_JACK_DX + 20.f, 16.f);
		addParam(bankDisplay);

		epAddScrews(this);
	}

	// "Highlight the active bank". This is in layer 1, after the lights of the knobs: the lights of a
	// bank that is not active become dim too. The bank display stays clear, because a click on it makes
	// the bank active.
	void drawLayer(const DrawArgs& args, int layer) override {
		EpModuleWidget::drawLayer(args, layer);
		if (layer != 1)
			return;
		Spin* m = dynamic_cast<Spin*>(module);
		SpinHighlight highlight = spinHighlight(m);
		if (highlight == SPIN_HIGHLIGHT_ACTIVE) {
			// On a light face the names are dark, and they stay dark.
			int kind = spinLook(m).kind;
			if (kind != 1)
				spinDrawNames(args.vg, m, kind, true);
		}
		else if (highlight == SPIN_HIGHLIGHT_DIM) {
			nvgBeginPath(args.vg);
			nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
			nvgRoundedRect(args.vg, SPIN_JACK_X - 12.f, SPIN_BANK_Y - 2.f, 3.f * SPIN_JACK_DX + 24.f, 20.f, 4.f);
			nvgPathWinding(args.vg, NVG_HOLE);
			nvgFillColor(args.vg, nvgRGBAf(0.f, 0.f, 0.f, SPIN_DIM));
			nvgFill(args.vg);
		}
	}

	void step() override {
		// The connection to the Twister is made here, not in the engine: a search for MIDI devices is slow.
		// Not in the build for the manual pictures: that build must not change the state of the hardware.
#ifndef EP_SCREENSHOTS
		if (module)
			spinHub.uiStep();
#endif
		EpModuleWidget::step();
	}

	void appendContextMenu(ui::Menu* menu) override {
		Spin* m = dynamic_cast<Spin*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel(spinHub.status()));
		menu->addChild(createCheckMenuItem("Use the Twister", "",
			[]() { return spinHub.enabled.load(); },
			[]() { spinHub.enabled.store(!spinHub.enabled.load()); }));
		menu->addChild(createMenuItem("Send all settings to the Twister again", "",
			[]() { spinHub.resend.store(true); }));

		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Bank", m->bank >= 0 ? string::f("%d", m->bank + 1) : "none", [=](ui::Menu* sub) {
			for (int b = 0; b < spin::BANKS; ++b) {
				bool free = spinHub.bankIsFree(b, m);
				sub->addChild(createCheckMenuItem(string::f("Bank %d", b + 1), free ? "" : "in use",
					[=]() { return m->bank == b; },
					[=]() { m->setBank(b); },
					!free));
			}
		}));
		menu->addChild(createIndexSubmenuItem("Knob resolution", spinNames(spin::RESOLUTION_NAMES, spin::RESOLUTION_COUNT),
			[=]() { return (size_t) m->resolution; },
			[=](size_t value) { m->resolution = (int) value; }));
		menu->addChild(createBoolPtrMenuItem("Fast turn gives larger steps", "", &m->speedSensitive));
		menu->addChild(createIndexSubmenuItem("Smoothing of the CV outputs", spinNames(spin::SMOOTHING_NAMES, spin::SMOOTHING_COUNT),
			[=]() { return (size_t) m->smoothing; },
			[=](size_t value) { m->smoothing = (int) value; }));

		menu->addChild(createCheckMenuItem("Highlight the active bank", "",
			[]() { return spinHub.highlight.load(); },
			[]() { spinHub.highlight.store(!spinHub.highlight.load()); }));
		menu->addChild(createBoolPtrMenuItem("Knob numbers in the knobs", "", &m->knobNumbers));
		std::string faceName = m->face == spin::FACE_IMAGE ? "Image" : spin::FACES[spin::clampInt(m->face, 0, spin::FACE_COUNT - 1)].name;
		menu->addChild(createSubmenuItem("Face colour", faceName, [=](ui::Menu* sub) {
			for (int f = 0; f < spin::FACE_COUNT; ++f)
				sub->addChild(createCheckMenuItem(spin::FACES[f].name, "",
					[=]() { return m->face == f; },
					[=]() { m->face = f; }));
			sub->addChild(new ui::MenuSeparator);
			sub->addChild(createCheckMenuItem("Image file...", "",
				[=]() { return m->face == spin::FACE_IMAGE; },
				[=]() {
					m->chooseImage();
				}));
			sub->addChild(createIndexSubmenuItem("Image brightness", spinNames(spin::IMAGE_LEVEL_NAMES, spin::IMAGE_LEVEL_COUNT),
				[=]() { return (size_t) m->imageLevel; },
				[=](size_t value) { m->imageLevel = (int) value; }));
		}));

		menu->addChild(createSubmenuItem("All knobs", "", [=](ui::Menu* sub) {
			sub->addChild(createSubmenuItem("Ring style", "", [=](ui::Menu* list) {
				for (int s = 0; s < spin::STYLE_COUNT; ++s)
					list->addChild(createMenuItem(spin::STYLE_NAMES[s], "", [=]() {
						for (int i = 0; i < spin::KNOBS; ++i)
							m->knobs[i].style = s;
					}));
			}));
			sub->addChild(createSubmenuItem("Range", "", [=](ui::Menu* list) {
				std::vector<std::string> names = spinRangeNames();
				for (int r = 0; r < spin::RANGE_COUNT; ++r)
					list->addChild(createMenuItem(names[r], "", [=]() {
						for (int i = 0; i < spin::KNOBS; ++i)
							m->setRange(i, r);
					}));
			}));
			sub->addChild(createSubmenuItem("Push action", "", [=](ui::Menu* list) {
				for (int a = 0; a < spin::ACTION_COUNT; ++a)
					list->addChild(createMenuItem(spin::ACTION_NAMES[a], "", [=]() {
						for (int i = 0; i < spin::KNOBS; ++i)
							m->knobs[i].action = a;
					}));
			}));
		}));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};

Model* modelSpin = createModel<Spin, SpinWidget>("Spin");
