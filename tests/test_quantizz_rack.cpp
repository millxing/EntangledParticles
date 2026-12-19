// Tests of the Quantizz and Quantizz Convert Rack modules without the Rack window.
// Run with: make test-rack

#include "../src/Quantizz.cpp"
#include "../src/QuantizzConvert.cpp"
#include <cstdio>
#include <limits>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)
#define NEAR(a, b) \
	do { \
		float got = (a), expected = (b); \
		if (!(std::fabs(got - expected) < 0.000004f)) { \
			std::printf("FAIL line %d: got %f, expected %f\n", __LINE__, got, expected); \
			failures++; \
		} \
	} while (0)

static const float NOT_A_NUMBER = std::numeric_limits<float>::quiet_NaN();

// One Quantizz. Call link() to put a Quantizz Convert to its right.
struct Harness {
	Quantizz q;
	QuantizzConvert convert;
	Module::ProcessArgs args{};

	Harness() {
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		q.model = modelQuantizz;
		convert.model = modelQuantizzConvert;
		// Rack sets channels to 0 on a port with no cable. 1 means "a cable is connected".
		q.outputs[Quantizz::PITCH_OUTPUT].channels = 1;
		pitch().channels = 1;
	}
	Input& pitch() {
		return q.inputs[Quantizz::PITCH_INPUT];
	}
	Input& cv() {
		return q.inputs[Quantizz::TRANSPOSE_INPUT];
	}
	Output& out() {
		return q.outputs[Quantizz::PITCH_OUTPUT];
	}
	void link() {
		q.rightExpander.module = &convert;
		convert.leftExpander.module = &q;
		tick();
	}
	void unlink() {
		q.rightExpander.module = nullptr;
		convert.leftExpander.module = nullptr;
		tick();
	}
	// The knobs, as the user moves them.
	void set(int id, float value) {
		q.getParamQuantity(id)->setValue(value);
		tick();
	}
	void setTarget(int id, float value) {
		convert.getParamQuantity(id)->setValue(value);
		tick();
	}
	// Rack calls the modules from left to right. A bypassed module gets processBypass().
	void tick() {
		if (q.isBypassed())
			q.processBypass(args);
		else
			q.process(args);
		if (convert.isBypassed())
			convert.processBypass(args);
		else
			convert.process(args);
		++args.frame;
	}
	float play(float volts) {
		pitch().setVoltage(volts);
		tick();
		return out().getVoltage();
	}
};

// Alone, the module quantizes to the scale of its knobs.
static void testQuantize() {
	Harness h;
	CHECK(!h.q.converting);
	NEAR(h.play(0.25f), 2.f / 12);  // C major: the middle between D and E goes to D
	NEAR(h.play(0.99f), 1.f);
	NEAR(h.play(-0.125f), -1.f / 12);
	CHECK(h.play(NOT_A_NUMBER) == 0.f);
	h.set(Quantizz::ROOT_PARAM, 2);
	h.set(Quantizz::SCALE_PARAM, 11);  // D minor pentatonic: D F G A C
	NEAR(h.play(4.f / 12), 5.f / 12);  // E goes to F (1 semitone), not to D (2 semitones)
	NEAR(h.play(11.f / 12), 1.f);      // B goes to C
	CHECK(h.q.getParamQuantity(Quantizz::ROOT_PARAM)->getLabel() == "Root");
	CHECK(h.q.getParamQuantity(Quantizz::SCALE_PARAM)->getLabel() == "Scale");
	CHECK(h.q.getParamQuantity(Quantizz::ROOT_PARAM)->getDisplayValueString() == "D");
	CHECK(h.q.getParamQuantity(Quantizz::SCALE_PARAM)->getDisplayValueString() == "Minor Pentatonic (5 notes)");
}

// With the expander, the knobs of Quantizz are the original scale and the knobs of the expander are the target scale.
static void testConvert() {
	Harness h;
	h.set(Quantizz::SCALE_PARAM, 1);  // original: C minor
	h.link();
	h.setTarget(QuantizzConvert::ROOT_PARAM, 5);  // target: F major
	CHECK(h.q.converting);
	CHECK(h.convert.linked);
	CHECK(h.convert.originalRoot == 0 && h.convert.originalMask == quantizz::maskOf(quantizz::scales[1]));
	CHECK(h.q.getParamQuantity(Quantizz::ROOT_PARAM)->getLabel() == "Original root");
	CHECK(h.q.getParamQuantity(Quantizz::SCALE_PARAM)->getLabel() == "Original scale");

	// C D Eb F G Ab Bb becomes F G A Bb C D E.
	const int original[] = {0, 2, 3, 5, 7, 8, 10};
	const int target[] = {5, 7, 9, 10, 12, 14, 16};
	for (int d = 0; d < 7; ++d)
		NEAR(h.play(original[d] / 12.f), target[d] / 12.f);
	// 16 channels, each in its own octave.
	h.pitch().channels = 16;
	for (int c = 0; c < 16; ++c)
		h.pitch().setVoltage((c - 8) + 3.f / 12, c);
	h.tick();
	CHECK(h.out().getChannels() == 16);
	for (int c = 0; c < 16; ++c)
		NEAR(h.out().getVoltage(c), (c - 8) + 9.f / 12);
	h.pitch().channels = 1;
	h.tick();
	CHECK(h.out().getChannels() == 1);

	// A note that is not in the original scale goes through. The module does not quantize it.
	NEAR(h.play(4.f / 12), 4.f / 12);
	NEAR(h.play(0.02f), 0.02f);
	CHECK(h.play(NOT_A_NUMBER) == 0.f);

	// Without the expander, the module quantizes again, to the scale of its own knobs.
	h.unlink();
	CHECK(!h.q.converting);
	CHECK(!h.convert.linked);
	NEAR(h.play(3.4f / 12), 3.f / 12);  // a voltage near Eb goes to Eb of C minor
	CHECK(h.q.getParamQuantity(Quantizz::ROOT_PARAM)->getLabel() == "Root");

	// A bypassed expander is the same as no expander.
	h.link();
	NEAR(h.play(3.f / 12), 9.f / 12);
	h.convert.setBypassed(true);
	h.tick();
	CHECK(!h.q.converting);
	CHECK(!h.convert.linked);
	NEAR(h.play(3.4f / 12), 3.f / 12);
	h.convert.setBypassed(false);
	h.tick();
	NEAR(h.play(3.f / 12), 9.f / 12);

	// A module of a different type to the right is not an expander.
	Quantizz other;
	other.model = modelQuantizz;
	h.q.rightExpander.module = &other;
	h.tick();
	CHECK(!h.q.converting);
	// A Quantizz Convert with a different module to its left is not connected.
	QuantizzConvert second;
	second.model = modelQuantizzConvert;
	second.leftExpander.module = &h.convert;
	second.process(h.args);
	CHECK(!second.linked);
}

// The SCALE knob of the expander goes only to scales with the same number of notes as the original scale.
static void testTargetScaleLimits() {
	Harness h;
	h.link();
	ParamQuantity* target = h.convert.getParamQuantity(QuantizzConvert::SCALE_PARAM);
	for (int original = 0; original < quantizz::scaleCount; ++original) {
		h.set(Quantizz::SCALE_PARAM, (float) original);
		CHECK(h.q.scaleKnob() == original);
		int count = quantizz::scales[original].count;
		CHECK(h.convert.requiredCount() == count);
		target->setValue((float) original);
		CHECK(h.convert.scaleKnob() == original);
		// The custom scale has 12 notes here, so the knob cannot go to it.
		for (int requested = 0; requested <= quantizz::customIndex; ++requested) {
			target->setValue((float) requested);
			CHECK(h.convert.scale().count == count);
			// A scale with the correct number of notes is always available.
			if (requested < quantizz::scaleCount && quantizz::compatible(requested, original))
				CHECK(h.convert.scaleKnob() == requested);
			target->setDisplayValue((float) requested);
			CHECK(h.convert.scale().count == count);
			if (requested < quantizz::scaleCount) {
				target->setDisplayValueString(quantizz::scales[requested].name);
				CHECK(h.convert.scale().count == count);
			}
		}
		target->setDisplayValueString("Custom");
		CHECK(h.convert.agrees() && !h.convert.isCustom());
		// A value from a patch or from automation that does not agree: the knob keeps it, and the original scale is in use.
		int other = quantizz::compatible(0, original) ? 11 : 0;
		h.convert.params[QuantizzConvert::SCALE_PARAM].setValue((float) other);
		h.tick();
		CHECK(h.convert.scaleKnob() == other);
		CHECK(!h.convert.agrees());
		CHECK(quantizz::maskOf(h.convert.scaleInUse()) == quantizz::maskOf(quantizz::scales[original]));
	}

	// The output uses the scale in use, not the scale of the knob.
	h.set(Quantizz::ROOT_PARAM, 0);
	h.set(Quantizz::SCALE_PARAM, 11);  // original: C minor pentatonic (5 notes)
	h.convert.params[QuantizzConvert::ROOT_PARAM].setValue(0.f);
	h.convert.params[QuantizzConvert::SCALE_PARAM].setValue(2.f);  // Dorian (7 notes) does not agree
	h.tick();
	CHECK(!h.convert.agrees());
	CHECK(h.convert.scaleKnob() == 2);
	NEAR(h.play(3.f / 12), 3.f / 12);  // Eb stays Eb: target = original
	// The knob keeps its scale. It is in use again when the original scale agrees, or when the expander is alone.
	h.set(Quantizz::SCALE_PARAM, 1);  // original: C minor (7 notes)
	CHECK(h.convert.agrees());
	NEAR(h.play(8.f / 12), 9.f / 12);  // Ab (degree 6 of minor) becomes A (degree 6 of Dorian)
	h.set(Quantizz::SCALE_PARAM, 11);
	h.unlink();
	CHECK(h.convert.agrees() && h.convert.scaleKnob() == 2);
	// Alone, the expander has no limits.
	for (int i = 0; i <= quantizz::customIndex; ++i) {
		h.setTarget(QuantizzConvert::SCALE_PARAM, (float) i);
		CHECK(h.convert.scaleKnob() == i);
	}
}

// A click on a key of the display adds or removes a note. toggleNote() is the function behind the click.
static void testCustomScale() {
	Harness h;
	ParamQuantity* scale = h.q.getParamQuantity(Quantizz::SCALE_PARAM);
	CHECK(!h.q.isCustom());

	// C major without B: C D E F G A is not in the list, so it is the custom scale.
	CHECK(h.q.toggleNote(11));
	h.tick();
	CHECK(h.q.isCustom() && h.q.scale().count == 6);
	CHECK(scale->getDisplayValueString() == "Custom (6 notes)");
	NEAR(h.play(11.f / 12), 1.f);  // B goes to C (1 semitone), not to A (2 semitones)
	// Add Bb: C Mixolydian is in the list, so the SCALE knob goes to it.
	CHECK(h.q.toggleNote(10));
	h.tick();
	CHECK(h.q.scaleKnob() == 3 && !h.q.isCustom());
	CHECK(scale->getDisplayValueString() == "Mixolydian (7 notes)");
	// The last position of the knob still has the notes of the last click.
	h.set(Quantizz::SCALE_PARAM, (float) quantizz::customIndex);
	CHECK(h.q.isCustom() && h.q.mask() == quantizz::maskOf(quantizz::scales[3]));
	scale->setDisplayValueString("Major");
	CHECK(h.q.scaleKnob() == 0);
	scale->setDisplayValueString("Custom");
	CHECK(h.q.isCustom());

	// C major without C. The scale has no root: degree 1 is D.
	h.set(Quantizz::SCALE_PARAM, 0);
	CHECK(h.q.toggleNote(0));
	h.tick();
	CHECK(h.q.isCustom() && h.q.scale().count == 6 && h.q.scale().notes[0] == 2);
	NEAR(h.play(0.4f / 12), -1.f / 12);  // near C: B below is nearer than D above
	h.set(Quantizz::TRANSPOSE_PARAM, 1);
	NEAR(h.play(11.f / 12), 14.f / 12);  // B, then +1 degree: D of the next octave
	h.set(Quantizz::TRANSPOSE_PARAM, 0);
	// ROOT moves the custom scale: with D, the notes are E F# G A B C#.
	h.set(Quantizz::ROOT_PARAM, 2);
	NEAR(h.play(2.4f / 12), 1.f / 12);  // near D: C# below is nearer than E above
	// A click is on a note of the keyboard, not on a degree: D makes D major.
	CHECK(h.q.toggleNote(2));
	h.tick();
	CHECK(h.q.scaleKnob() == 0);
	NEAR(h.play(2.4f / 12), 2.f / 12);

	// A scale has a minimum of one note.
	h.q.customMask = 1;
	h.set(Quantizz::SCALE_PARAM, (float) quantizz::customIndex);
	CHECK(!h.q.toggleNote(2));
	CHECK(h.q.mask() == 1 && h.q.isCustom());
	CHECK(scale->getDisplayValueString() == "Custom (1 note)");
	NEAR(h.play(0.6f), 2.f / 12);  // only D
	h.set(Quantizz::TRANSPOSE_PARAM, 1);
	NEAR(h.play(0.6f), 14.f / 12);  // 1 degree is 1 octave

	// Rack saves the custom scale with the patch, with a preset, and for undo.
	json_t* params = h.q.paramsToJson();
	json_t* data = h.q.dataToJson();
	Quantizz loaded;
	loaded.paramsFromJson(params);
	loaded.dataFromJson(data);
	json_decref(params);
	json_decref(data);
	CHECK(loaded.isCustom() && loaded.mask() == 1 && loaded.root() == 2);
	// A value in a patch that is not a scale gives all notes.
	data = json_pack("{s:i}", "customMask", 0);
	loaded.dataFromJson(data);
	json_decref(data);
	CHECK(loaded.customMask == quantizz::allNotes);
	// A patch from before the custom scale has no data. The module stays as it is.
	data = json_object();
	loaded.customMask = 5;
	loaded.dataFromJson(data);
	json_decref(data);
	CHECK(loaded.customMask == 5);
	// Initialize.
	Module::ResetEvent reset;
	h.q.onReset(reset);
	CHECK(h.q.scaleKnob() == 0 && h.q.root() == 0 && h.q.customMask == quantizz::allNotes);
}

// Custom scales with the expander. The number of notes must agree.
static void testCustomConvert() {
	Harness h;
	h.set(Quantizz::SCALE_PARAM, 12);  // original: C major pentatonic, C D E G A
	h.link();
	// The target is C major (7 notes). It does not agree, so the original scale is in use.
	CHECK(h.convert.requiredCount() == 5 && !h.convert.agrees());
	NEAR(h.play(4.f / 12), 4.f / 12);
	// Clicks on the target display: C major becomes C C# F G B.
	CHECK(h.convert.toggleNote(2));
	h.tick();
	CHECK(!h.convert.agrees());  // 6 notes
	CHECK(h.convert.toggleNote(4));
	h.tick();
	CHECK(h.convert.agrees());  // C F G A B: 5 notes
	CHECK(h.convert.toggleNote(9));
	h.tick();
	CHECK(!h.convert.agrees());  // 4 notes
	NEAR(h.play(4.f / 12), 4.f / 12);
	CHECK(quantizz::maskOf(h.convert.scaleInUse()) == h.q.mask());
	CHECK(h.convert.toggleNote(1));
	h.tick();
	CHECK(h.convert.agrees() && h.convert.isCustom());
	// C D E G A becomes C C# F G B.
	const int original[] = {0, 2, 4, 7, 9};
	const int target[] = {0, 1, 5, 7, 11};
	for (int d = 0; d < 5; ++d)
		NEAR(h.play(original[d] / 12.f - 1), target[d] / 12.f - 1);
	NEAR(h.play(5.f / 12), 5.f / 12);  // F is not in the original scale
	// The target root moves the custom target scale.
	h.setTarget(QuantizzConvert::ROOT_PARAM, 3);
	for (int d = 0; d < 5; ++d)
		NEAR(h.play(original[d] / 12.f), (3 + target[d]) / 12.f);
	h.setTarget(QuantizzConvert::ROOT_PARAM, 0);
	// TRANS moves in the custom target scale: C becomes C, then +1 degree gives C#.
	h.set(Quantizz::TRANSPOSE_PARAM, 1);
	NEAR(h.play(0.f), 1.f / 12);
	h.set(Quantizz::TRANSPOSE_PARAM, 0);

	// The SCALE knob of the expander can go to the custom scale only while its number of notes agrees.
	ParamQuantity* knob = h.convert.getParamQuantity(QuantizzConvert::SCALE_PARAM);
	knob->setValue(11.f);
	CHECK(h.convert.scaleKnob() == 11);
	knob->setValue((float) quantizz::customIndex);
	CHECK(h.convert.isCustom());
	CHECK(knob->getDisplayValueString() == "Custom (5 notes)");

	// A custom original scale: C D F G A. After the first click it has 4 notes, so the target does not agree.
	CHECK(h.q.toggleNote(4));
	h.tick();
	h.tick();
	CHECK(h.q.isCustom() && h.convert.requiredCount() == 4 && !h.convert.agrees());
	CHECK(h.q.toggleNote(5));
	h.tick();
	h.tick();
	CHECK(h.q.isCustom() && h.convert.agrees());
	CHECK(h.convert.originalMask == h.q.mask());
	NEAR(h.play(5.f / 12), 5.f / 12);   // F (degree 3) becomes F (degree 3)
	NEAR(h.play(9.f / 12), 11.f / 12);  // A (degree 5) becomes B (degree 5)
	NEAR(h.play(4.f / 12), 4.f / 12);   // E is not in the original scale now
	// 16 channels.
	h.pitch().channels = 16;
	for (int c = 0; c < 16; ++c)
		h.pitch().setVoltage((c - 8) + 2.f / 12, c);
	h.tick();
	CHECK(h.out().getChannels() == 16);
	for (int c = 0; c < 16; ++c)
		NEAR(h.out().getVoltage(c), (c - 8) + 1.f / 12);

	// The expander saves its custom scale also.
	json_t* params = h.convert.paramsToJson();
	json_t* data = h.convert.dataToJson();
	QuantizzConvert loaded;
	loaded.paramsFromJson(params);
	loaded.dataFromJson(data);
	json_decref(params);
	json_decref(data);
	CHECK(loaded.isCustom() && loaded.mask() == h.convert.mask());
}

// The keys on the display. A click on a key adds or removes its note.
static void testKeyboardClicks() {
	Harness h;
	QuantizzDisplay display;
	display.box.size = Vec(104, 80);
	const float keyWidth = display.keyWidth();
	// The centre of each key gives its note: seven keys in the bottom row, five keys in the top row.
	const int bottom[7] = {0, 2, 4, 5, 7, 9, 11};
	const int top[5] = {1, 3, 6, 8, 10};
	const float bottomY = QUANTIZZ_WHITE_TOP + QUANTIZZ_WHITE_HEIGHT / 2;
	const float topY = QUANTIZZ_BLACK_TOP + QUANTIZZ_BLACK_HEIGHT / 2;
	for (int i = 0; i < 7; ++i)
		CHECK(display.keyAt(Vec(QUANTIZZ_LCD_PAD_X + (i + 0.5f) * keyWidth, bottomY)) == bottom[i]);
	for (int i = 0; i < 5; ++i) {
		CHECK(display.keyAt(Vec(display.blackCentre(i), topY)) == top[i]);
		// Each key of the top row is between two keys of the bottom row.
		CHECK(top[i] - 1 == display.keyAt(Vec(display.blackCentre(i) - 4, bottomY)));
		CHECK(top[i] + 1 == display.keyAt(Vec(display.blackCentre(i) + 4, bottomY)));
	}
	// Each position gives a note from 0 to 11, or -1.
	bool found[12] = {};
	for (float y = 0; y <= 80; y += 0.5f) {
		for (float x = 0; x <= 104; x += 0.5f) {
			int key = display.keyAt(Vec(x, y));
			CHECK(key >= -1 && key <= 11);
			if (key >= 0)
				found[key] = true;
			// The text above the keyboard is not a key.
			if (y < QUANTIZZ_BLACK_TOP - 4)
				CHECK(key == -1);
		}
	}
	for (int i = 0; i < 12; ++i)
		CHECK(found[i]);
	// No key between E and F, and between B and the edge, in the top row.
	CHECK(display.keyAt(Vec(QUANTIZZ_LCD_PAD_X + 3 * keyWidth, topY)) == -1);
	CHECK(display.keyAt(Vec(103, topY)) == -1);

	// A left click on B removes B from C major. A click that is not on a key does nothing.
	widget::EventContext context;
	Widget::ButtonEvent click{};
	click.context = &context;
	click.action = GLFW_PRESS;
	click.button = GLFW_MOUSE_BUTTON_LEFT;
	click.pos = Vec(QUANTIZZ_LCD_PAD_X + 6.5f * keyWidth, bottomY);
	display.onButton(click);  // no module (module browser): no effect
	CHECK(!context.consumed);
	display.module = &h.q;
	display.onButton(click);
	h.tick();
	CHECK(context.consumed && h.q.isCustom() && h.q.scale().count == 6);
	NEAR(h.play(11.f / 12), 1.f);
	display.onButton(click);
	h.tick();
	CHECK(h.q.scaleKnob() == 0);
	context = widget::EventContext();
	click.pos = Vec(20, 27);
	display.onButton(click);
	CHECK(!context.consumed && h.q.scaleKnob() == 0);
	// The right button is for the menu of the module.
	click.pos = Vec(QUANTIZZ_LCD_PAD_X + 6.5f * keyWidth, bottomY);
	click.button = GLFW_MOUSE_BUTTON_RIGHT;
	display.onButton(click);
	CHECK(!context.consumed && h.q.scaleKnob() == 0);
}

// TRANS and its CV move the output by degrees of the scale at the output.
static void testTranspose() {
	Harness h;
	CHECK(h.q.params[Quantizz::TRANSPOSE_PARAM].getValue() == 0.f);
	CHECK(h.q.getParamQuantity(Quantizz::TRANSPOSE_PARAM)->minValue == -7.f);
	CHECK(h.q.getParamQuantity(Quantizz::TRANSPOSE_PARAM)->maxValue == 7.f);

	// C major, input 0 V, CV from -8 V to +7 V on 16 channels.
	const int semitones[] = {-12, -10, -8, -7, -5, -3, -1, 0, 2, 4, 5, 7, 9, 11, 12};
	h.pitch().channels = 16;
	h.cv().channels = 16;
	for (int c = 0; c < 16; ++c) {
		h.pitch().setVoltage(0.f, c);
		h.cv().setVoltage((float) (c - 8), c);
	}
	h.tick();
	CHECK(h.out().getChannels() == 16);
	for (int c = 0; c < 16; ++c)
		NEAR(h.out().getVoltage(c), semitones[std::max(-7, c - 8) + 7] / 12.f);
	// One CV channel goes to all voices. The knob and the CV add, then the limit applies.
	h.cv().setChannels(1);
	h.cv().setVoltage(-2.f);
	h.set(Quantizz::TRANSPOSE_PARAM, 1);
	for (int c = 0; c < 16; ++c)
		NEAR(h.out().getVoltage(c), -1.f / 12);
	h.cv().setVoltage(6.f);
	h.set(Quantizz::TRANSPOSE_PARAM, 5);
	NEAR(h.out().getVoltage(), 1.f);
	h.cv().setVoltage(-6.f);
	h.set(Quantizz::TRANSPOSE_PARAM, -5);
	NEAR(h.out().getVoltage(), -1.f);
	// No cable, or no CV channel for a voice: no transposition from the CV.
	h.cv().setChannels(0);
	h.set(Quantizz::TRANSPOSE_PARAM, 0);
	for (int c = 0; c < 16; ++c)
		NEAR(h.out().getVoltage(c), 0.f);
	h.cv().channels = 2;
	h.cv().setVoltage(1.f, 0);
	h.cv().setVoltage(-1.f, 1);
	h.tick();
	NEAR(h.out().getVoltage(0), 2.f / 12);
	NEAR(h.out().getVoltage(1), -1.f / 12);
	for (int c = 2; c < 16; ++c)
		NEAR(h.out().getVoltage(c), 0.f);
	h.cv().setChannels(0);
	h.pitch().setChannels(1);

	// Quantize, then transpose: the middle between D and E goes to D, then +1 gives E.
	h.set(Quantizz::TRANSPOSE_PARAM, 1);
	NEAR(h.play(0.25f), 4.f / 12);

	// Convert, then transpose in the target scale: Eb of C minor becomes A of F major, then +1 gives Bb.
	h.set(Quantizz::SCALE_PARAM, 1);
	h.link();
	h.setTarget(QuantizzConvert::ROOT_PARAM, 5);
	NEAR(h.play(0.25f), 10.f / 12);
	// E is not in the original scale. It is a note of the target scale, but it must go through with no change.
	NEAR(h.play(4.f / 12), 4.f / 12);
	NEAR(h.play(NOT_A_NUMBER), 0.f);
}

// Rack saves the knobs with the patch.
static void testSaveAndLoad() {
	Harness h;
	h.set(Quantizz::ROOT_PARAM, 9);
	h.set(Quantizz::SCALE_PARAM, 13);
	h.set(Quantizz::TRANSPOSE_PARAM, -4);
	h.setTarget(QuantizzConvert::ROOT_PARAM, 3);
	h.setTarget(QuantizzConvert::SCALE_PARAM, 24);

	json_t* saved = h.q.paramsToJson();
	Quantizz q;
	q.paramsFromJson(saved);
	json_decref(saved);
	CHECK(q.root() == 9 && q.scaleKnob() == 13);
	CHECK(q.params[Quantizz::TRANSPOSE_PARAM].getValue() == -4.f);

	saved = h.convert.paramsToJson();
	QuantizzConvert convert;
	convert.paramsFromJson(saved);
	json_decref(saved);
	CHECK(convert.root() == 3 && convert.scaleKnob() == 24);

	// The knob ids that the two modules share.
	CHECK(Quantizz::ROOT_PARAM == 0 && Quantizz::SCALE_PARAM == 1 && Quantizz::TRANSPOSE_PARAM == 2);
	CHECK(QuantizzConvert::ROOT_PARAM == 0 && QuantizzConvert::SCALE_PARAM == 1);
}

// When Quantizz is bypassed, the input goes to the output.
static void testBypass() {
	Harness h;
	h.q.setBypassed(true);
	NEAR(h.play(0.1234f), 0.1234f);
	h.link();
	CHECK(h.q.converting);  // the panel still shows the expander
	h.q.setBypassed(false);
	NEAR(h.play(0.25f), 0.25f);  // Eb is not in C major: convert sends it through
}

int main() {
	// The knobs use the engine of the Rack context.
	Context context;
	context.engine = new engine::Engine;
	contextSet(&context);

	testQuantize();
	testConvert();
	testTargetScaleLimits();
	testCustomScale();
	testCustomConvert();
	testKeyboardClicks();
	testTranspose();
	testSaveAndLoad();
	testBypass();

	if (failures) {
		std::printf("%d Quantizz module test(s) FAILED\n", failures);
		return 1;
	}
	std::printf("Quantizz module tests passed\n");
	return 0;
}
