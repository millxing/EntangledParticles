#pragma once
// Core of Spin: the messages of the DJ TechTools MIDI Fighter Twister in "native mode", the LED ring
// patterns, the voltage ranges, and the record of what the hardware shows. No Rack code is necessary.
//
// Native mode is a mode of the Twister firmware. In native mode the computer controls all LEDs, and the
// knobs send steps (left or right), not values. The Twister keeps no native mode setting after a disconnect.
// Source of the message formats: doc/NativeMode.md in the firmware source (branch "setup-mode") at
// https://github.com/DJ-TechTools/Midi_Fighter_Twister_Open_Source
// All formats in this file were tested on a Twister with firmware 2026-11-20.

#include <cmath>
#include <cstdint>
#include <cstring>

namespace spin {

static const int KNOBS = 16;        // 4 x 4, row by row, knob 0 is top left
static const int BANKS = 4;         // one Spin module for each bank
static const int SIDE_BUTTONS = 6;  // 0 to 2: left side, top to bottom. 3 to 5: right side.
static const int RING_LEDS = 11;

// Ring styles. The numbers are the numbers of the firmware.
enum RingStyle {
	DOT,
	BAR,
	BLENDED_BAR,
	SPREAD_BAR,
	STYLE_COUNT
};
static const char* const STYLE_NAMES[STYLE_COUNT] = {"Dot", "Bar", "Blended bar", "Spread bar"};

// What a push on a knob does.
enum PushAction {
	PUSH_GATE,    // gate output is high while you push
	PUSH_TOGGLE,  // each push changes the gate output between low and high
	PUSH_RESET,   // a push sets the knob to its default
	PUSH_FINE,    // turn while you push: small steps
	ACTION_COUNT
};
static const char* const ACTION_NAMES[ACTION_COUNT] = {
	"Gate (high while pushed)",
	"Toggle (each push: on or off)",
	"Reset the knob to its default",
	"Fine (turn while pushed)",
};
static const float FINE_FACTOR = 0.125f;

// Voltage ranges. A bipolar range gives the knob a centre detent on the ring.
struct Range {
	const char* name;
	float low;
	float high;
	bool bipolar;
};
static const int RANGE_COUNT = 6;
static const Range RANGES[RANGE_COUNT] = {
	{"0 V to 10 V", 0.f, 10.f, false},
	{"0 V to 5 V", 0.f, 5.f, false},
	{"0 V to 1 V", 0.f, 1.f, false},
	{"-5 V to +5 V", -5.f, 5.f, true},
	{"-10 V to +10 V", -10.f, 10.f, true},
	{"-1 V to +1 V", -1.f, 1.f, true},
};

static inline int clampInt(int value, int low, int high) {
	return value < low ? low : (value > high ? high : value);
}
static inline float clampFloat(float value, float low, float high) {
	return value < low ? low : (value > high ? high : value);
}

// Knob position (0 to 1) to volts.
static inline float toVolts(float position, int range) {
	const Range& r = RANGES[clampInt(range, 0, RANGE_COUNT - 1)];
	return r.low + (r.high - r.low) * clampFloat(position, 0.f, 1.f);
}
static inline float fromVolts(float volts, int range) {
	const Range& r = RANGES[clampInt(range, 0, RANGE_COUNT - 1)];
	return clampFloat((volts - r.low) / (r.high - r.low), 0.f, 1.f);
}
// The position that a reset gives: the centre for a bipolar range, fully left for the others.
static inline float defaultPosition(int range) {
	return RANGES[clampInt(range, 0, RANGE_COUNT - 1)].bipolar ? 0.5f : 0.f;
}

// Knob position (0 to 1) to the ring position that the Twister uses (0 to 127). 0.5 gives 64, the detent.
static inline int ringPosition(float position) {
	return clampInt((int) std::floor(clampFloat(position, 0.f, 1.f) * 127.f + 0.5f), 0, 127);
}

// Number of knob steps for the full travel, for each resolution setting.
static const int RESOLUTION_COUNT = 4;
static const int RESOLUTION_STEPS[RESOLUTION_COUNT] = {127, 254, 508, 1016};
static const char* const RESOLUTION_NAMES[RESOLUTION_COUNT] = {
	"Coarse (127 steps)",
	"Normal (254 steps)",
	"Fine (508 steps)",
	"Very fine (1016 steps)",
};

// Smoothing time of the CV outputs (seconds), for each setting.
static const int SMOOTHING_COUNT = 4;
static const float SMOOTHING_TIMES[SMOOTHING_COUNT] = {0.f, 0.005f, 0.02f, 0.1f};
static const char* const SMOOTHING_NAMES[SMOOTHING_COUNT] = {"Off", "5 ms", "20 ms", "100 ms"};

// Colour of the bar below a knob. Each part is 0 to 127, as the Twister uses.
struct Rgb {
	uint8_t r, g, b;
};
static inline bool sameColour(const Rgb& a, const Rgb& b) {
	return a.r == b.r && a.g == b.g && a.b == b.b;
}
static const Rgb COLOUR_OFF = {0, 0, 0};
static const Rgb COLOUR_WHITE = {127, 127, 127};
// Default colour of the knobs of each bank, so you can see on the Twister which bank is in use.
static const Rgb BANK_COLOURS[BANKS] = {
	{0, 40, 127},   // blue
	{0, 127, 30},   // green
	{127, 50, 0},   // orange
	{127, 0, 90},   // magenta
};

// Hue (0 to 1), saturation and brightness (0 to 1) to a colour.
static inline Rgb fromHsv(float hue, float saturation, float value) {
	hue = hue - std::floor(hue);
	float h = hue * 6.f;
	int sector = (int) h;
	float f = h - sector;
	float p = value * (1.f - saturation);
	float q = value * (1.f - saturation * f);
	float t = value * (1.f - saturation * (1.f - f));
	float r = value, g = t, b = p;
	switch (sector % 6) {
		case 0: r = value; g = t; b = p; break;
		case 1: r = q; g = value; b = p; break;
		case 2: r = p; g = value; b = t; break;
		case 3: r = p; g = q; b = value; break;
		case 4: r = t; g = p; b = value; break;
		default: r = value; g = p; b = q; break;
	}
	Rgb c;
	c.r = (uint8_t) clampInt((int) (r * 127.f + 0.5f), 0, 127);
	c.g = (uint8_t) clampInt((int) (g * 127.f + 0.5f), 0, 127);
	c.b = (uint8_t) clampInt((int) (b * 127.f + 0.5f), 0, 127);
	return c;
}

// Colours of the plate behind the knobs (the "face" of the Twister on the panel). Each part is 0 to 255.
// This is only the look of the panel. It changes nothing on the hardware.
struct Face {
	const char* name;
	uint8_t r, g, b;
};
static const int FACE_COUNT = 11;
static const Face FACES[FACE_COUNT] = {
	{"Black", 24, 24, 26},
	{"Graphite", 62, 62, 68},
	{"Silver", 172, 174, 180},
	{"White", 236, 236, 232},
	{"Sand", 206, 190, 152},
	{"Navy", 18, 30, 68},
	{"Teal", 10, 62, 66},
	{"Forest", 18, 56, 34},
	{"Burgundy", 78, 18, 32},
	{"Plum", 54, 24, 72},
	{"Rust", 122, 54, 20},
};
// This face number shows an image file on the plate.
static const int FACE_IMAGE = FACE_COUNT;
// On a light face, the LEDs that are off and the text are dark.
static inline bool faceIsLight(int face) {
	const Face& f = FACES[clampInt(face, 0, FACE_COUNT - 1)];
	return 0.299f * f.r + 0.587f * f.g + 0.114f * f.b > 140.f;
}
// Brightness of the image on the plate. A dim image keeps the LEDs easy to read.
static const int IMAGE_LEVEL_COUNT = 4;
static const float IMAGE_LEVELS[IMAGE_LEVEL_COUNT] = {1.f, 0.75f, 0.5f, 0.3f};
static const char* const IMAGE_LEVEL_NAMES[IMAGE_LEVEL_COUNT] = {"100 %", "75 %", "50 %", "30 %"};

static const int NAME_LENGTH = 8;

// Settings of one knob. They are saved in the patch.
struct KnobSettings {
	Rgb colour;
	Rgb pushColour;  // colour while the knob is pushed (or while a toggle is on)
	int style;
	int range;
	int action;
	char name[NAME_LENGTH + 1];

	KnobSettings() {
		colour = BANK_COLOURS[0];
		pushColour = COLOUR_WHITE;
		style = BAR;
		range = 0;
		action = PUSH_GATE;
		name[0] = 0;
	}
	void setName(const char* text) {
		std::strncpy(name, text ? text : "", NAME_LENGTH);
		name[NAME_LENGTH] = 0;
	}
};

// ---------------------------------------------------------------------------
// LED ring
// ---------------------------------------------------------------------------

// Brightness of each LED of a ring (0 to 1). LED 0 is fully left, LED 5 is at the top, LED 10 is fully right.
// The detent LED is at the top. It has a red part and a blue part.
struct Ring {
	float led[RING_LEDS];
	float detentRed;
	float detentBlue;
};

// The ring that the Twister shows for a position (0 to 127). This is the same calculation as
// build_indicator_pattern() in the firmware (src/display_driver.c), so the panel and the hardware agree.
// In the firmware each LED is one bit of a 16-bit mask: bit 15 is LED 0, bit 5 is LED 10.
// Pattern B is fully on. Pattern A is the "blend": an LED that is partly on.
static inline Ring ringPattern(int position, int style, bool detent, int detentColour) {
	Ring ring;
	for (int i = 0; i < RING_LEDS; ++i)
		ring.led[i] = 0.f;
	ring.detentRed = 0.f;
	ring.detentBlue = 0.f;
	position = clampInt(position, 0, 127);

	uint32_t maskA = 0, maskB = 0;
	int levelA = 0, levelB = 0;
	bool blended = style == BLENDED_BAR || style == SPREAD_BAR;
	bool bar = style == BAR || style == BLENDED_BAR;

	if (style == SPREAD_BAR) {
		// Opens from the top to the two sides. It ignores the detent.
		if (position > 0) {
			uint32_t mask = 0x0400;
			float spreadPosition = (position - 1) * 5.f / 126.f;
			int spread = (int) spreadPosition;
			int blend = (int) ((spreadPosition - spread) * 127.f);
			for (int i = 0; i < spread; ++i)
				mask |= (mask >> 1) | (mask << 1);
			if (blend > 0 && spread < 5) {
				uint32_t edge = (mask | (mask >> 1) | (mask << 1)) & ~mask;
				maskA = mask | edge;
				levelA = blend;
				maskB = mask;
				levelB = 127 - blend;
			}
			else {
				maskB = mask;
				levelB = 127;
			}
		}
	}
	else {
		uint32_t mask = 0;
		int dots = 0;
		float remainder = 0.f;
		int fraction = 0;
		if (detent) {
			if (position == 63 || position == 64) {
				// In the detent: only the detent LED is on.
				detentColour = clampInt(detentColour, 0, 127);
				ring.detentBlue = detentColour / 127.f;
				ring.detentRed = (127 - detentColour) / 127.f;
				return ring;
			}
			mask = 0x0400;
			if (blended) {
				dots = (int) ((position - 63) / 12.7f);
				remainder = std::fmod((float) (position - 63), 12.7f);
				fraction = (int) std::fabs(remainder * 10.f);
			}
			else {
				int centre = position > 63 ? 63 : 64;
				dots = (int) ((position - centre) / 15.9f);
				remainder = std::fmod((float) (position - centre), 15.9f);
				if (remainder < 0.f)
					dots -= 1;
				else
					dots += 1;
			}
		}
		else {
			if (blended) {
				dots = (int) (position / 11.5f);
				remainder = std::fmod((float) position, 11.5f);
				fraction = (int) (remainder * 11.f);
				mask = 0x10000;
			}
			else {
				dots = (int) (position / 11.65f);
				mask = 0x8000;
			}
			if (position == 0)
				mask = 0;
		}
		if (bar) {
			for (int count = dots; count > 0; --count)
				mask |= mask >> 1;
			for (int count = dots; count < 0; ++count)
				mask |= mask << 1;
		}
		else {
			if (dots >= 0)
				mask = mask >> dots;
			else
				mask = mask << (-dots);
		}
		maskB = mask;
		levelB = 127;
		if (blended && remainder > 0.f) {
			maskA = mask | (mask >> 1);
			levelA = fraction;
		}
		else if (blended && remainder < 0.f) {
			maskA = mask | (mask << 1);
			levelA = fraction;
		}
	}

	// The firmware shows a level as the number of display frames (of 96) in which the LED is on.
	float onA = clampInt(levelA, 0, 96) / 96.f;
	float onB = clampInt(levelB, 0, 96) / 96.f;
	for (int i = 0; i < RING_LEDS; ++i) {
		uint32_t bit = 1u << (15 - i);
		float level = 0.f;
		if (maskA & bit)
			level = onA;
		if ((maskB & bit) && onB > level)
			level = onB;
		ring.led[i] = level;
	}
	return ring;
}

// ---------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------

// Native mode uses one MIDI channel, the "system channel" of the Twister. The default is channel 4 (3 on the wire).
static const int DEFAULT_CHANNEL = 3;
// Controller numbers in native mode. The knob number (0 to 15) or button number (0 to 5) is added.
static const int CC_TURN = 64;  // from the Twister: 64 + steps. To the Twister: ring position (0 to 127).
static const int CC_PUSH = 80;  // from the Twister: 127 = pushed, 0 = released
static const int CC_SIDE = 96;  // from the Twister: 127 = pushed, 0 = released
// Side buttons with a function in Spin.
static const int SIDE_PREVIOUS_BANK = 1;  // left side, middle
static const int SIDE_NEXT_BANK = 4;      // right side, middle
static const int SIDE_BOTTOM_LEFT = 2;    // the two bottom buttons together set native mode on or off
static const int SIDE_BOTTOM_RIGHT = 5;

struct Message {
	uint8_t bytes[12];
	int size;
};

static inline Message sysex(uint8_t a, uint8_t b = 0xff, uint8_t c = 0xff, uint8_t d = 0xff, uint8_t e = 0xff, uint8_t f = 0xff) {
	// F0, manufacturer 00 01 79 (DJ TechTools), 06 = native mode command, content, F7.
	Message m;
	const uint8_t head[5] = {0xf0, 0x00, 0x01, 0x79, 0x06};
	std::memcpy(m.bytes, head, 5);
	m.size = 5;
	const uint8_t content[6] = {a, b, c, d, e, f};
	for (int i = 0; i < 6 && content[i] != 0xff; ++i)
		m.bytes[m.size++] = content[i];
	m.bytes[m.size++] = 0xf7;
	return m;
}

// Native mode on or off.
static inline Message nativeModeMessage(bool on) {
	return sysex(0x00, on ? 1 : 0);
}
// Ring style and detent of one knob. detentColour: 0 = red, 127 = blue.
static inline Message ringConfigMessage(int knob, int style, bool detent, int detentColour) {
	return sysex(0x01, 0x00, (uint8_t) clampInt(knob, 0, KNOBS - 1), (uint8_t) clampInt(style, 0, STYLE_COUNT - 1),
		detent ? 1 : 0, (uint8_t) clampInt(detentColour, 0, 127));
}
// Colour of the bar below one knob.
static inline Message colourMessage(int knob, Rgb colour) {
	return sysex(0x01, 0x01, (uint8_t) clampInt(knob, 0, KNOBS - 1), colour.r & 0x7f, colour.g & 0x7f, colour.b & 0x7f);
}
// How one knob sends its steps. speed = true: a fast turn sends larger steps (to maxStep, 1 to 17; 0 = 17).
static inline Message inputModeMessage(int knob, bool speed, int maxStep) {
	return sysex(0x01, 0x02, (uint8_t) clampInt(knob, 0, KNOBS - 1), speed ? 1 : 0, 0, (uint8_t) clampInt(maxStep, 0, 17));
}
// Ring position of one knob (0 to 127).
static inline Message ringPositionMessage(int channel, int knob, int position) {
	Message m;
	m.bytes[0] = (uint8_t) (0xb0 | (channel & 0x0f));
	m.bytes[1] = (uint8_t) (CC_TURN + clampInt(knob, 0, KNOBS - 1));
	m.bytes[2] = (uint8_t) clampInt(position, 0, 127);
	m.size = 3;
	return m;
}
// Standard MIDI question "who are you". The Twister answers with its firmware date.
static inline Message identityRequestMessage() {
	Message m;
	const uint8_t bytes[6] = {0xf0, 0x7e, 0x7f, 0x06, 0x01, 0xf7};
	std::memcpy(m.bytes, bytes, 6);
	m.size = 6;
	return m;
}

// Firmware date (year * 10000 + month * 100 + day) from the answer to the identity request, or 0.
// Example of an answer: F0 7E 7F 06 02 00 01 79 05 00 01 00 20 26 11 20 F7 gives 20261120.
static inline int identityDate(const uint8_t* bytes, int size) {
	if (size < 17 || bytes[0] != 0xf0 || bytes[1] != 0x7e || bytes[3] != 0x06 || bytes[4] != 0x02)
		return 0;
	if (bytes[5] != 0x00 || bytes[6] != 0x01 || bytes[7] != 0x79)
		return 0;
	// The last four data bytes are the date, two decimal digits in each byte (for example 0x26 is "26").
	int value = 0;
	for (int i = size - 5; i < size - 1; ++i) {
		int high = bytes[i] >> 4, low = bytes[i] & 0x0f;
		if (high > 9 || low > 9)
			return 0;
		value = value * 100 + high * 10 + low;
	}
	return value;
}
// The module shows a warning for firmware older than this date. The date is an estimate: the firmware
// source got native mode on the system channel in September 2026. Only firmware 2026-11-20 was tested.
static const int MINIMUM_FIRMWARE_DATE = 20260917;

// What a message from the Twister means.
enum EventType {
	EVENT_NONE,
	EVENT_TURN,  // value = steps: above 0 is to the right
	EVENT_PUSH,  // value = 1 pushed, 0 released
	EVENT_SIDE,  // value = 1 pushed, 0 released
};
struct Event {
	EventType type;
	int index;
	int value;
	int channel;
};
static inline Event decode(const uint8_t* bytes, int size) {
	Event e;
	e.type = EVENT_NONE;
	e.index = 0;
	e.value = 0;
	e.channel = 0;
	if (size != 3 || (bytes[0] & 0xf0) != 0xb0)
		return e;
	e.channel = bytes[0] & 0x0f;
	int number = bytes[1] & 0x7f;
	int value = bytes[2] & 0x7f;
	if (number >= CC_TURN && number < CC_TURN + KNOBS) {
		e.type = EVENT_TURN;
		e.index = number - CC_TURN;
		e.value = value - 64;
	}
	else if (number >= CC_PUSH && number < CC_PUSH + KNOBS) {
		e.type = EVENT_PUSH;
		e.index = number - CC_PUSH;
		e.value = value >= 64 ? 1 : 0;
	}
	else if (number >= CC_SIDE && number < CC_SIDE + SIDE_BUTTONS) {
		e.type = EVENT_SIDE;
		e.index = number - CC_SIDE;
		e.value = value >= 64 ? 1 : 0;
	}
	return e;
}

// ---------------------------------------------------------------------------
// Banks
// ---------------------------------------------------------------------------

// The next bank that has a module, in the given direction (+1 or -1). It goes around at the ends.
// If no other bank has a module, the result is `current`.
static inline int nextBank(const bool* present, int current, int direction) {
	for (int step = 1; step <= BANKS; ++step) {
		int bank = ((current + direction * step) % BANKS + BANKS) % BANKS;
		if (present[bank])
			return bank;
	}
	return current;
}
// The first bank with no module, or -1.
static inline int freeBank(const bool* present, int wanted) {
	if (wanted >= 0 && wanted < BANKS && !present[wanted])
		return wanted;
	for (int bank = 0; bank < BANKS; ++bank)
		if (!present[bank])
			return bank;
	return -1;
}

// ---------------------------------------------------------------------------
// What the hardware shows
// ---------------------------------------------------------------------------

// All that the Twister shows and does for one knob.
struct Show {
	uint8_t style;
	uint8_t detent;
	uint8_t detentColour;
	Rgb colour;
	uint8_t speed;     // 1: a fast turn sends larger steps
	uint8_t maxStep;
	uint8_t position;  // 0 to 127
};

// Record of the last values sent to the Twister. sync() sends only what is different.
struct Cache {
	static const uint8_t UNKNOWN = 0xff;
	Show sent[KNOBS];

	Cache() {
		forgetAll();
	}
	void forget(int knob) {
		std::memset(&sent[knob], UNKNOWN, sizeof(Show));
	}
	void forgetAll() {
		for (int i = 0; i < KNOBS; ++i)
			forget(i);
	}
	// Sends the messages that make knob `knob` of the Twister agree with `want`.
	// `send` is called with each message. `budget` is the number of messages that this call can send;
	// it is decreased. If the budget is used up, the remaining differences stay for the next call.
	// Returns true if the knob agrees after this call.
	template <typename Send>
	bool sync(int knob, const Show& want, int channel, Send send, int& budget) {
		Show& have = sent[knob];
		if (have.style != want.style || have.detent != want.detent || have.detentColour != want.detentColour) {
			if (budget <= 0)
				return false;
			send(ringConfigMessage(knob, want.style, want.detent != 0, want.detentColour));
			--budget;
			have.style = want.style;
			have.detent = want.detent;
			have.detentColour = want.detentColour;
		}
		if (!sameColour(have.colour, want.colour)) {
			if (budget <= 0)
				return false;
			send(colourMessage(knob, want.colour));
			--budget;
			have.colour = want.colour;
		}
		if (have.speed != want.speed || have.maxStep != want.maxStep) {
			if (budget <= 0)
				return false;
			send(inputModeMessage(knob, want.speed != 0, want.maxStep));
			--budget;
			have.speed = want.speed;
			have.maxStep = want.maxStep;
		}
		if (have.position != want.position) {
			if (budget <= 0)
				return false;
			send(ringPositionMessage(channel, knob, want.position));
			--budget;
			have.position = want.position;
		}
		return true;
	}
};

}  // namespace spin
