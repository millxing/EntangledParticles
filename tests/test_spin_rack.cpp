// Tests of the Spin Rack module without the Rack window and without a Twister: knobs, outputs, banks,
// messages from and to the Twister (simulated), save and load.
// Run with: make test-rack

#include "../src/Spin.cpp"
#include <cstdio>
#include <vector>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-3f) {
	return std::fabs(a - b) <= epsilon;
}

static const float RATE = 48000.f;

// The messages that the module sent to the "Twister".
static std::vector<spin::Message> sent;

static int countSysex(int command) {
	int count = 0;
	for (const spin::Message& m : sent)
		if (m.size > 6 && m.bytes[0] == 0xf0 && m.bytes[5] == 0x01 && m.bytes[6] == command)
			count++;
	return count;
}
static int countPositions() {
	int count = 0;
	for (const spin::Message& m : sent)
		if (m.size == 3 && (m.bytes[0] & 0xf0) == 0xb0)
			count++;
	return count;
}
static int lastPosition(int knob) {
	int value = -1;
	for (const spin::Message& m : sent)
		if (m.size == 3 && m.bytes[1] == spin::CC_TURN + knob)
			value = m.bytes[2];
	return value;
}
static spin::Rgb lastColour(int knob) {
	spin::Rgb c = {255, 255, 255};
	for (const spin::Message& m : sent)
		if (m.size == 12 && m.bytes[5] == 0x01 && m.bytes[6] == 0x01 && m.bytes[7] == knob) {
			c.r = m.bytes[8];
			c.g = m.bytes[9];
			c.b = m.bytes[10];
		}
	return c;
}

// A simulated Twister: the hub sends to `sent`, and the test gives the messages of the knobs.
static void connectTwister() {
	spinHub.sendHook = [](const spin::Message& m) { sent.push_back(m); };
	spinHub.connected.store(true);
	spinHub.enabled.store(true);
	spinHub.resend.store(true);
	sent.clear();
}
static void twister(int a, int b, int c) {
	const uint8_t bytes[3] = {(uint8_t) a, (uint8_t) b, (uint8_t) c};
	spinHub.receive(bytes, 3);
}
static void turn(int knob, int steps) {
	twister(0xb3, spin::CC_TURN + knob, 64 + steps);
}
static void push(int knob, bool down) {
	twister(0xb3, spin::CC_PUSH + knob, down ? 127 : 0);
}
static void side(int button, bool down) {
	twister(0xb3, spin::CC_SIDE + button, down ? 127 : 0);
}

struct Harness {
	Spin m;
	Module::ProcessArgs args{};

	Harness() {
		args.sampleRate = RATE;
		args.sampleTime = 1.f / RATE;
		// Rack sets channels to 0 on an output with no cable. 1 means "a cable is connected".
		m.outputs[Spin::POLY_OUTPUT].channels = 1;
		m.outputs[Spin::POLY_GATE_OUTPUT].channels = 1;
		m.onAdd(Module::AddEvent());
	}
	void set(int knob, float value) {
		m.params[Spin::KNOB_PARAM + knob].setValue(value);
	}
	float knob(int k) {
		return m.params[Spin::KNOB_PARAM + k].getValue();
	}
	float cv(int k) {
		return m.outputs[Spin::CV_OUTPUT + k].getVoltage();
	}
	float gate(int k) {
		return m.outputs[Spin::GATE_OUTPUT + k].getVoltage();
	}
	void run(float seconds = 0.05f) {
		int total = (int) (RATE * seconds);
		for (int i = 0; i < total; ++i) {
			m.process(args);
			++args.frame;
		}
	}
};

static void testOutputs() {
	std::printf("outputs\n");
	Harness h;
	CHECK(h.m.bank == 0);
	h.m.smoothing = 0;
	h.set(0, 0.5f);
	h.set(1, 1.f);
	h.m.setRange(2, 3);  // -5 V to +5 V
	h.set(2, 0.5f);
	h.m.setRange(3, 1);  // 0 V to 5 V
	h.set(3, 1.f);
	h.run();
	CHECK(closeTo(h.cv(0), 5.f));
	CHECK(closeTo(h.cv(1), 10.f));
	CHECK(closeTo(h.cv(2), 0.f));
	CHECK(closeTo(h.cv(3), 5.f));
	CHECK(closeTo(h.cv(4), 0.f));
	// The polyphonic output has the same 16 voltages.
	CHECK(h.m.outputs[Spin::POLY_OUTPUT].getChannels() == 16);
	for (int i = 0; i < spin::KNOBS; ++i)
		CHECK(closeTo(h.m.outputs[Spin::POLY_OUTPUT].getVoltage(i), h.cv(i)));
	// The default of a bipolar knob is the centre.
	CHECK(closeTo(h.m.paramQuantities[Spin::KNOB_PARAM + 2]->defaultValue, 0.5f));
	CHECK(closeTo(h.m.paramQuantities[Spin::KNOB_PARAM + 3]->defaultValue, 0.f));
	// The tooltip shows volts, and the name of the knob.
	CHECK(closeTo(h.m.paramQuantities[Spin::KNOB_PARAM + 1]->getDisplayValue(), 10.f));
	CHECK(closeTo(h.m.paramQuantities[Spin::KNOB_PARAM + 2]->getDisplayValue(), 0.f));
	CHECK(h.m.paramQuantities[Spin::KNOB_PARAM + 0]->getLabel() == "Knob 1");
	h.m.knobs[0].setName("CUTOFF");
	CHECK(h.m.paramQuantities[Spin::KNOB_PARAM + 0]->getLabel() == "CUTOFF (knob 1)");

	// Smoothing: after a jump, the output moves to the new value and gets there.
	h.m.smoothing = 2;  // 20 ms
	h.set(0, 1.f);
	h.run(0.002f);
	CHECK(h.cv(0) > 5.f && h.cv(0) < 9.f);
	h.run(0.3f);
	CHECK(closeTo(h.cv(0), 10.f, 0.01f));
}

static void testTwisterInput() {
	std::printf("twister input\n");
	Harness h;
	connectTwister();
	h.m.smoothing = 0;
	h.m.resolution = 1;  // 254 steps
	h.run();
	// 127 steps to the right: half of the travel.
	for (int i = 0; i < 127; ++i)
		turn(0, 1);
	h.run();
	CHECK(closeTo(h.knob(0), 0.5f));
	CHECK(closeTo(h.cv(0), 5.f));
	// A fast turn sends larger steps.
	turn(0, -17);
	h.run();
	CHECK(closeTo(h.knob(0), 0.5f - 17.f / 254.f));
	// The ends of the travel.
	for (int i = 0; i < 400; ++i)
		turn(0, 1);
	h.run();
	CHECK(h.knob(0) == 1.f);
	for (int i = 0; i < 400; ++i)
		turn(0, -2);
	h.run();
	CHECK(h.knob(0) == 0.f);
	// Resolution: coarse is 127 steps.
	h.m.resolution = 0;
	turn(5, 1);
	h.run();
	CHECK(closeTo(h.knob(5), 1.f / 127.f, 1e-5f));

	// Push action: gate.
	CHECK(h.gate(1) == 0.f);
	push(1, true);
	h.run();
	CHECK(h.gate(1) == 10.f);
	// The polyphonic gate output: channel 2 is knob 2, and the other channels are low.
	CHECK(h.m.outputs[Spin::POLY_GATE_OUTPUT].getChannels() == 16);
	for (int i = 0; i < spin::KNOBS; ++i)
		CHECK(h.m.outputs[Spin::POLY_GATE_OUTPUT].getVoltage(i) == (i == 1 ? 10.f : 0.f));
	push(1, false);
	h.run();
	CHECK(h.gate(1) == 0.f);
	// Toggle.
	h.m.knobs[2].action = spin::PUSH_TOGGLE;
	push(2, true);
	h.run();
	push(2, false);
	h.run();
	CHECK(h.gate(2) == 10.f);
	push(2, true);
	h.run();
	push(2, false);
	h.run();
	CHECK(h.gate(2) == 0.f);
	// Reset: to 0 V. On a bipolar range that is the centre.
	h.m.knobs[3].action = spin::PUSH_RESET;
	h.m.setRange(3, 3);
	h.set(3, 0.9f);
	push(3, true);
	h.run();
	CHECK(closeTo(h.knob(3), 0.5f));
	push(3, false);
	// Fine: steps are 1/8 while the knob is pushed.
	h.m.knobs[4].action = spin::PUSH_FINE;
	h.m.resolution = 1;
	push(4, true);
	h.run();
	turn(4, 8);
	h.run();
	CHECK(closeTo(h.knob(4), 1.f / 254.f, 1e-5f));
	push(4, false);
	h.run();
	turn(4, 8);
	h.run();
	CHECK(closeTo(h.knob(4), 9.f / 254.f, 1e-5f));
}

static void testTwisterOutput() {
	std::printf("twister output\n");
	Harness h;
	connectTwister();
	h.run(0.5f);
	// All settings of the 16 knobs go to the Twister: ring, colour, input mode, position.
	CHECK(countSysex(0x00) >= 16);
	CHECK(countSysex(0x01) >= 16);
	CHECK(countSysex(0x02) >= 16);
	CHECK(countPositions() >= 16);
	CHECK(spin::sameColour(lastColour(0), spin::BANK_COLOURS[0]));
	CHECK(lastPosition(7) == 0);
	// "Native mode on" goes out each second.
	sent.clear();
	h.run(2.1f);
	int nativeOn = 0;
	for (const spin::Message& m : sent)
		if (m.size == 8 && m.bytes[5] == 0x00 && m.bytes[6] == 0x01)
			nativeOn++;
	CHECK(nativeOn == 2);
	// No change: only the slow repeat of one knob each half second (4 messages for a knob).
	CHECK((int) sent.size() - nativeOn <= 4 * 5);

	// A knob that moves on the panel: the ring of the Twister follows.
	sent.clear();
	h.set(7, 1.f);
	h.run(0.05f);
	CHECK(lastPosition(7) == 127);
	h.set(7, 0.5f);
	h.run(0.05f);
	CHECK(lastPosition(7) == 64);
	// A knob that the Twister turns: the ring follows also.
	sent.clear();
	h.m.resolution = 0;
	turn(8, 10);
	h.run(0.05f);
	CHECK(lastPosition(8) == 10);
	// A new ring style, and a bipolar range (detent on).
	sent.clear();
	h.m.knobs[9].style = spin::DOT;
	h.m.setRange(9, 3);
	h.run(0.05f);
	bool found = false;
	for (const spin::Message& m : sent)
		if (m.size == 12 && m.bytes[6] == 0x00 && m.bytes[7] == 9 && m.bytes[8] == spin::DOT && m.bytes[9] == 1)
			found = true;
	CHECK(found);
	// The colour while the knob is pushed.
	sent.clear();
	push(0, true);
	h.run(0.05f);
	CHECK(spin::sameColour(lastColour(0), spin::COLOUR_WHITE));
	push(0, false);
	h.run(0.05f);
	CHECK(spin::sameColour(lastColour(0), spin::BANK_COLOURS[0]));
	// "Use the Twister" off: nothing goes out.
	spinHub.enabled.store(false);
	sent.clear();
	h.set(1, 1.f);
	h.run(1.5f);
	CHECK(sent.empty());
	spinHub.enabled.store(true);
}

static void testBanks() {
	std::printf("banks\n");
	connectTwister();
	Harness* a = new Harness;
	Harness* b = new Harness;
	CHECK(a->m.bank == 0 && b->m.bank == 1);
	// A new module has the colour of its bank.
	CHECK(spin::sameColour(b->m.knobs[0].colour, spin::BANK_COLOURS[1]));
	CHECK(a->m.isActive() && !b->m.isActive());
	a->m.resolution = b->m.resolution = 0;
	auto runBoth = [&](float seconds = 0.05f) {
		int total = (int) (RATE * seconds);
		for (int i = 0; i < total; ++i) {
			a->m.process(a->args);
			b->m.process(b->args);
		}
	};
	runBoth(0.3f);
	// The Twister controls bank 1.
	turn(0, 10);
	runBoth();
	CHECK(closeTo(a->knob(0), 10.f / 127.f, 1e-5f) && b->knob(0) == 0.f);
	// The right middle side button: the next bank. All settings of that bank go to the Twister.
	sent.clear();
	side(spin::SIDE_NEXT_BANK, true);
	side(spin::SIDE_NEXT_BANK, false);
	runBoth(0.3f);
	CHECK(!a->m.isActive() && b->m.isActive());
	CHECK(countSysex(0x01) >= 16);
	CHECK(spin::sameColour(lastColour(0), spin::BANK_COLOURS[1]));
	CHECK(lastPosition(0) == 0);
	turn(0, 20);
	runBoth();
	CHECK(closeTo(a->knob(0), 10.f / 127.f, 1e-5f) && closeTo(b->knob(0), 20.f / 127.f, 1e-5f));
	// Next again: around to bank 1. The left middle button goes back.
	side(spin::SIDE_NEXT_BANK, true);
	runBoth();
	CHECK(a->m.isActive());
	side(spin::SIDE_PREVIOUS_BANK, true);
	runBoth();
	CHECK(b->m.isActive());
	// A knob that is pushed during a bank change does not stay pushed.
	push(3, true);
	runBoth();
	CHECK(b->gate(3) == 10.f);
	side(spin::SIDE_NEXT_BANK, true);
	runBoth();
	CHECK(b->gate(3) == 0.f && a->gate(3) == 0.f);
	// A click on the bank display.
	spinHub.select(1);
	CHECK(b->m.isActive());
	// A bank that a different module has cannot be taken. A free bank can.
	CHECK(!b->m.setBank(0));
	CHECK(b->m.bank == 1);
	CHECK(b->m.setBank(3));
	CHECK(b->m.bank == 3 && b->m.isActive());
	// The module that reads the Twister (the first one) goes out of the rack: the other continues.
	delete a;
	b->m.resolution = 0;
	turn(1, 5);
	b->run();
	CHECK(closeTo(b->knob(1), 5.f / 127.f, 1e-5f));
	// The last module goes out: the Twister goes back to its normal mode.
	sent.clear();
	delete b;
	bool nativeOff = false;
	for (const spin::Message& m : sent)
		if (m.size == 8 && m.bytes[5] == 0x00 && m.bytes[6] == 0x00)
			nativeOff = true;
	CHECK(nativeOff);
	CHECK(!spinHub.connected.load());

	// Five modules: the fifth has no bank, and it still gives voltages.
	Harness* list[5];
	for (int i = 0; i < 5; ++i)
		list[i] = new Harness;
	CHECK(list[3]->m.bank == 3 && list[4]->m.bank == -1);
	list[4]->m.smoothing = 0;
	list[4]->set(0, 1.f);
	list[4]->run();
	CHECK(closeTo(list[4]->cv(0), 10.f));
	for (int i = 0; i < 5; ++i)
		delete list[i];
}

static void testSaveLoad() {
	std::printf("save and load\n");
	json_t* saved;
	{
		Harness other;  // has bank 1
		Harness h;      // has bank 2
		CHECK(h.m.bank == 1);
		h.m.knobs[5].setName("RESO");
		spin::Rgb pink = {127, 20, 90};
		h.m.knobs[5].colour = pink;
		h.m.knobs[5].pushColour = spin::COLOUR_OFF;
		h.m.knobs[5].style = spin::SPREAD_BAR;
		h.m.setRange(5, 4);
		h.m.knobs[5].action = spin::PUSH_TOGGLE;
		h.m.toggled[5] = true;
		h.m.resolution = 3;
		h.m.speedSensitive = false;
		h.m.smoothing = 3;
		h.m.face = spin::FACE_IMAGE;
		h.m.faceImage = "/tmp/face.png";
		h.m.imageLevel = 1;
		h.m.knobNumbers = false;
		h.m.params[Spin::KNOB_PARAM + 5].setValue(0.8f);
		saved = h.m.dataToJson();
	}
	{
		// Load in an empty rack: the module gets its bank from the patch, and keeps its colours.
		Spin m;
		m.dataFromJson(saved);
		m.onAdd(Module::AddEvent());
		CHECK(m.bank == 1);
		CHECK(std::string(m.knobs[5].name) == "RESO");
		CHECK(m.knobs[5].colour.r == 127 && m.knobs[5].colour.g == 20 && m.knobs[5].colour.b == 90);
		CHECK(spin::sameColour(m.knobs[5].pushColour, spin::COLOUR_OFF));
		CHECK(m.knobs[5].style == spin::SPREAD_BAR);
		CHECK(m.knobs[5].range == 4);
		CHECK(closeTo(m.paramQuantities[Spin::KNOB_PARAM + 5]->defaultValue, 0.5f));
		CHECK(m.knobs[5].action == spin::PUSH_TOGGLE && m.toggled[5]);
		CHECK(m.resolution == 3 && !m.speedSensitive && m.smoothing == 3);
		CHECK(spin::sameColour(m.knobs[0].colour, spin::BANK_COLOURS[1]));
		// A copy of the module (the same patch data): the bank is in use, so it gets the next free bank.
		Spin copy;
		copy.dataFromJson(saved);
		copy.onAdd(Module::AddEvent());
		CHECK(copy.bank == 0);
		// The knobs of the copy are the knobs of a new module: default settings, the colour of the new
		// bank, and the start position.
		for (int i = 0; i < spin::KNOBS; ++i) {
			CHECK(copy.knobs[i].name[0] == 0);
			CHECK(spin::sameColour(copy.knobs[i].colour, spin::BANK_COLOURS[0]));
			CHECK(copy.knobs[i].style == spin::BAR && copy.knobs[i].range == 0 && copy.knobs[i].action == spin::PUSH_GATE);
			CHECK(!copy.toggled[i]);
			CHECK(closeTo(copy.params[Spin::KNOB_PARAM + i].getValue(), 0.f));
			CHECK(closeTo(copy.paramQuantities[Spin::KNOB_PARAM + i]->defaultValue, 0.f));
		}
		// The settings of the module are copied.
		CHECK(copy.resolution == 3 && !copy.speedSensitive && copy.smoothing == 3);
		CHECK(copy.face == spin::FACE_IMAGE && copy.faceImage == "/tmp/face.png" && copy.imageLevel == 1);
		CHECK(copy.faceKind() == 2);
		CHECK(!copy.knobNumbers);
		// The original did not change.
		CHECK(std::string(m.knobs[5].name) == "RESO" && m.knobs[5].range == 4 && !m.knobNumbers);
		// Reset gives the defaults, with the colour of the bank.
		// (The test calls resetSettings(), because onReset() also resets the knobs through the Rack engine.)
		m.resetSettings();
		CHECK(m.face == 0 && m.faceImage.empty() && m.faceKind() == 0 && m.knobNumbers);
		CHECK(m.knobs[5].name[0] == 0 && m.knobs[5].range == 0 && m.knobs[5].style == spin::BAR);
		CHECK(spin::sameColour(m.knobs[5].colour, spin::BANK_COLOURS[1]));
		CHECK(m.bank == 1);
	}
	json_decref(saved);
	// Bad patch data does not break the module.
	json_t* bad = json_pack("{s:i, s:i, s:[{s:i, s:i, s:[i,i]}]}", "bank", 99, "resolution", -4, "knobs", "style", 77, "range", -3, "colour", 1, 2);
	Spin m;
	m.dataFromJson(bad);
	m.onAdd(Module::AddEvent());
	CHECK(m.bank >= 0 && m.bank < spin::BANKS);
	CHECK(m.resolution == 0);
	CHECK(m.knobs[0].style == spin::STYLE_COUNT - 1 && m.knobs[0].range == 0);
	json_decref(bad);
}

static void testKnobNameEditor() {
	Spin m;
	SpinKnob knob;
	knob.module = &m;
	knob.paramId = Spin::KNOB_PARAM + 5;
	m.knobs[5].setName("OLD");
	ui::Menu menu;
	knob.appendContextMenu(&menu);
	// Rack's numeric field reclaims focus in the original menu.
	CHECK(!menu.getFirstDescendantOfType<SpinNameField>());
	auto* rename = menu.getFirstDescendantOfType<SpinRenameItem>();
	CHECK(rename);
	if (!rename) return;
	ui::Menu editor;
	rename->populateEditor(&editor);
	auto* field = editor.getFirstDescendantOfType<SpinNameField>();
	CHECK(field);
	if (!field) return;
	float before = m.params[knob.paramId].getValue();
	for (char c : std::string("bass")) {
		field->step();
		CHECK(APP->event->getSelectedWidget() == field);
		Widget::SelectTextEvent e;
		e.codepoint = c;
		field->onSelectText(e);
	}
	CHECK(std::string(m.knobs[5].name) == "BASS");
	CHECK(m.params[knob.paramId].getValue() == before);
	json_t* saved = m.dataToJson();
	Spin restored;
	restored.dataFromJson(saved);
	json_decref(saved);
	CHECK(std::string(restored.knobs[5].name) == "BASS");
	field->setText("");
	CHECK(m.knobs[5].name[0] == 0);
	APP->event->setSelectedWidget(nullptr);
}

int main() {
	setvbuf(stdout, nullptr, _IONBF, 0);
	testOutputs();
	testTwisterInput();
	testTwisterOutput();
	testBanks();
	testSaveLoad();
	Context context;
	context.event = new widget::EventState;
	contextSet(&context);
	testKnobNameEditor();
	contextSet(nullptr);
	if (failures == 0)
		std::printf("spin rack: all tests passed\n");
	else
		std::printf("spin rack: %d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
