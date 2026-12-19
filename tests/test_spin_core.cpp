// Tests of the Spin core: Twister messages, ring patterns, ranges, banks, and the record of what the
// hardware shows. No Rack code is necessary.
// Run with: make test
// The message bytes and the ring patterns in this file were checked on a Twister (firmware 2026-11-20).

#include "SpinCore.hpp"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float epsilon = 1e-4f) {
	return std::fabs(a - b) <= epsilon;
}

static bool sameBytes(const spin::Message& m, std::vector<int> want) {
	if (m.size != (int) want.size())
		return false;
	for (int i = 0; i < m.size; ++i)
		if (m.bytes[i] != want[i])
			return false;
	return true;
}

// Number of LEDs that are on (more than half), and the first and last of them.
struct Lit {
	int count, first, last;
};
static Lit lit(const spin::Ring& ring) {
	Lit l = {0, -1, -1};
	for (int i = 0; i < spin::RING_LEDS; ++i) {
		if (ring.led[i] > 0.5f) {
			if (l.first < 0)
				l.first = i;
			l.last = i;
			l.count++;
		}
	}
	return l;
}

static void testMessages() {
	std::printf("messages\n");
	CHECK(sameBytes(spin::nativeModeMessage(true), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x00, 0x01, 0xf7}));
	CHECK(sameBytes(spin::nativeModeMessage(false), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x00, 0x00, 0xf7}));
	// Knob 4: bar, with detent, blue detent LED.
	CHECK(sameBytes(spin::ringConfigMessage(3, spin::BAR, true, 127), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x00, 0x03, 0x01, 0x01, 0x7f, 0xf7}));
	// Knob 1: dot, no detent.
	CHECK(sameBytes(spin::ringConfigMessage(0, spin::DOT, false, 0), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf7}));
	spin::Rgb red = {127, 0, 0};
	CHECK(sameBytes(spin::colourMessage(0, red), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x01, 0x00, 0x7f, 0x00, 0x00, 0xf7}));
	spin::Rgb green = {0, 127, 0};
	CHECK(sameBytes(spin::colourMessage(3, green), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x01, 0x03, 0x00, 0x7f, 0x00, 0xf7}));
	// From the firmware document: "Make top left knob velocity sensitive, capped at 3 steps".
	CHECK(sameBytes(spin::inputModeMessage(0, true, 3), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x02, 0x00, 0x01, 0x00, 0x03, 0xf7}));
	CHECK(sameBytes(spin::inputModeMessage(0, false, 0), {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0xf7}));
	// Ring position on channel 4.
	CHECK(sameBytes(spin::ringPositionMessage(3, 3, 127), {0xb3, 0x43, 0x7f}));
	CHECK(sameBytes(spin::ringPositionMessage(3, 0, 0), {0xb3, 0x40, 0x00}));
	CHECK(sameBytes(spin::identityRequestMessage(), {0xf0, 0x7e, 0x7f, 0x06, 0x01, 0xf7}));
	// Values out of range do not make a bad message.
	CHECK(spin::ringPositionMessage(3, 99, 300).bytes[1] == 0x4f);
	CHECK(spin::ringPositionMessage(3, 99, 300).bytes[2] == 0x7f);
}

static void testDecode() {
	std::printf("decode\n");
	// These are messages that a real Twister sent.
	const uint8_t right[3] = {0xb3, 0x40, 0x41};
	spin::Event e = spin::decode(right, 3);
	CHECK(e.type == spin::EVENT_TURN && e.index == 0 && e.value == 1 && e.channel == 3);
	const uint8_t fastLeft[3] = {0xb3, 0x40, 0x3e};
	e = spin::decode(fastLeft, 3);
	CHECK(e.type == spin::EVENT_TURN && e.index == 0 && e.value == -2);
	const uint8_t push[3] = {0xb3, 0x5f, 0x7f};
	e = spin::decode(push, 3);
	CHECK(e.type == spin::EVENT_PUSH && e.index == 15 && e.value == 1);
	const uint8_t release[3] = {0xb3, 0x5c, 0x00};
	e = spin::decode(release, 3);
	CHECK(e.type == spin::EVENT_PUSH && e.index == 12 && e.value == 0);
	const uint8_t side[3] = {0xb3, 0x62, 0x7f};
	e = spin::decode(side, 3);
	CHECK(e.type == spin::EVENT_SIDE && e.index == 2 && e.value == 1);
	// Not native mode messages.
	const uint8_t normal[3] = {0xb0, 0x05, 0x40};
	CHECK(spin::decode(normal, 3).type == spin::EVENT_NONE);
	const uint8_t above[3] = {0xb3, 0x66, 0x7f};
	CHECK(spin::decode(above, 3).type == spin::EVENT_NONE);
	const uint8_t note[3] = {0x93, 0x40, 0x7f};
	CHECK(spin::decode(note, 3).type == spin::EVENT_NONE);

	const uint8_t identity[17] = {0xf0, 0x7e, 0x7f, 0x06, 0x02, 0x00, 0x01, 0x79, 0x05, 0x00, 0x01, 0x00, 0x20, 0x26, 0x11, 0x20, 0xf7};
	CHECK(spin::identityDate(identity, 17) == 20261120);
	CHECK(spin::identityDate(identity, 17) >= spin::MINIMUM_FIRMWARE_DATE);
	CHECK(spin::identityDate(identity, 10) == 0);
	uint8_t other[17];
	std::memcpy(other, identity, 17);
	other[7] = 0x10;  // a different manufacturer
	CHECK(spin::identityDate(other, 17) == 0);
}

static void testRings() {
	std::printf("rings\n");
	// The five patterns of the hardware test. The Twister showed each of them as written here.
	// Dot at 127: one LED, fully right.
	Lit l = lit(spin::ringPattern(127, spin::DOT, false, 0));
	CHECK(l.count == 1 && l.first == 10);
	// Bar at 127: all LEDs.
	l = lit(spin::ringPattern(127, spin::BAR, false, 0));
	CHECK(l.count == 11 && l.first == 0 && l.last == 10);
	// Blended bar at 64: the left half.
	spin::Ring ring = spin::ringPattern(64, spin::BLENDED_BAR, false, 0);
	l = lit(ring);
	CHECK(l.first == 0 && l.last == 5 && l.count == 6);
	CHECK(ring.led[5] > 0.5f && ring.led[5] < 1.f);  // the last LED is partly on
	CHECK(ring.led[6] == 0.f);
	// Bar with detent at 127: from the top to fully right.
	l = lit(spin::ringPattern(127, spin::BAR, true, 127));
	CHECK(l.count == 6 && l.first == 5 && l.last == 10);
	// Bar with detent at 0: from fully left to the top.
	l = lit(spin::ringPattern(0, spin::BAR, true, 127));
	CHECK(l.count == 6 && l.first == 0 && l.last == 5);

	// In the detent, only the detent LED is on.
	ring = spin::ringPattern(64, spin::BAR, true, 127);
	CHECK(lit(ring).count == 0);
	CHECK(closeTo(ring.detentBlue, 1.f) && closeTo(ring.detentRed, 0.f));
	ring = spin::ringPattern(63, spin::DOT, true, 0);
	CHECK(lit(ring).count == 0);
	CHECK(closeTo(ring.detentRed, 1.f) && closeTo(ring.detentBlue, 0.f));
	// Out of the detent, the detent LED is off.
	ring = spin::ringPattern(80, spin::BAR, true, 127);
	CHECK(ring.detentBlue == 0.f && ring.detentRed == 0.f);

	// No detent, position 0: all LEDs are off.
	for (int style = 0; style < spin::STYLE_COUNT; ++style)
		CHECK(lit(spin::ringPattern(0, style, false, 0)).count == 0);
	// Dot: one LED, and it moves to the right when the position increases.
	int previous = -1;
	for (int position = 1; position <= 127; ++position) {
		l = lit(spin::ringPattern(position, spin::DOT, false, 0));
		CHECK(l.count == 1);
		CHECK(l.first >= previous);
		previous = l.first;
	}
	CHECK(previous == 10);
	// Bar: always from LED 0, and it gets longer.
	previous = 0;
	for (int position = 1; position <= 127; ++position) {
		l = lit(spin::ringPattern(position, spin::BAR, false, 0));
		CHECK(l.first == 0 && l.count == l.last + 1);
		CHECK(l.count >= previous);
		previous = l.count;
	}
	// Dot with detent: one LED, left of the top below the centre, right of the top above it.
	l = lit(spin::ringPattern(20, spin::DOT, true, 0));
	CHECK(l.count == 1 && l.first < 5);
	l = lit(spin::ringPattern(110, spin::DOT, true, 0));
	CHECK(l.count == 1 && l.first > 5);
	// Blended bar with detent: from the top to the two ends.
	l = lit(spin::ringPattern(127, spin::BLENDED_BAR, true, 0));
	CHECK(l.first == 5 && l.last == 10);
	l = lit(spin::ringPattern(0, spin::BLENDED_BAR, true, 0));
	CHECK(l.first == 0 && l.last == 5);
	// Spread bar: symmetrical about the top. At 127 all LEDs are on.
	for (int position = 1; position <= 127; ++position) {
		ring = spin::ringPattern(position, spin::SPREAD_BAR, false, 0);
		for (int i = 0; i < 5; ++i)
			CHECK(closeTo(ring.led[i], ring.led[10 - i]));
		CHECK(ring.led[5] > 0.f);
	}
	CHECK(lit(spin::ringPattern(127, spin::SPREAD_BAR, false, 0)).count == 11);
	CHECK(lit(spin::ringPattern(1, spin::SPREAD_BAR, false, 0)).count == 1);
	// All levels are 0 to 1, for all positions and styles.
	for (int style = 0; style < spin::STYLE_COUNT; ++style)
		for (int detent = 0; detent < 2; ++detent)
			for (int position = -5; position <= 140; ++position) {
				ring = spin::ringPattern(position, style, detent != 0, 64);
				for (int i = 0; i < spin::RING_LEDS; ++i)
					CHECK(ring.led[i] >= 0.f && ring.led[i] <= 1.f);
			}
}

static void testRanges() {
	std::printf("ranges\n");
	CHECK(closeTo(spin::toVolts(0.f, 0), 0.f) && closeTo(spin::toVolts(1.f, 0), 10.f));
	CHECK(closeTo(spin::toVolts(0.5f, 3), 0.f) && closeTo(spin::toVolts(0.f, 3), -5.f) && closeTo(spin::toVolts(1.f, 3), 5.f));
	CHECK(closeTo(spin::toVolts(2.f, 1), 5.f));  // clamped
	for (int range = 0; range < spin::RANGE_COUNT; ++range) {
		CHECK(closeTo(spin::fromVolts(spin::toVolts(0.3f, range), range), 0.3f));
		CHECK(spin::defaultPosition(range) == (spin::RANGES[range].bipolar ? 0.5f : 0.f));
		// The default gives 0 V on each range.
		CHECK(closeTo(spin::toVolts(spin::defaultPosition(range), range), 0.f));
	}
	CHECK(spin::ringPosition(0.f) == 0 && spin::ringPosition(1.f) == 127);
	CHECK(spin::ringPosition(0.5f) == 64);  // the detent position
	CHECK(spin::ringPosition(-1.f) == 0 && spin::ringPosition(3.f) == 127);

	spin::Rgb c = spin::fromHsv(0.f, 1.f, 1.f);
	CHECK(c.r == 127 && c.g == 0 && c.b == 0);
	c = spin::fromHsv(1.f / 3.f, 1.f, 1.f);
	CHECK(c.r == 0 && c.g == 127 && c.b == 0);
	c = spin::fromHsv(0.2f, 0.f, 1.f);
	CHECK(c.r == 127 && c.g == 127 && c.b == 127);

	spin::KnobSettings settings;
	settings.setName("A VERY LONG NAME");
	CHECK(std::strlen(settings.name) == (size_t) spin::NAME_LENGTH);
	settings.setName(nullptr);
	CHECK(settings.name[0] == 0);
}

static void testBanks() {
	std::printf("banks\n");
	bool present[spin::BANKS] = {true, false, true, false};
	CHECK(spin::nextBank(present, 0, 1) == 2);
	CHECK(spin::nextBank(present, 2, 1) == 0);
	CHECK(spin::nextBank(present, 0, -1) == 2);
	bool one[spin::BANKS] = {false, true, false, false};
	CHECK(spin::nextBank(one, 1, 1) == 1);
	CHECK(spin::nextBank(one, 1, -1) == 1);
	bool none[spin::BANKS] = {false, false, false, false};
	CHECK(spin::nextBank(none, 3, 1) == 3);
	CHECK(spin::freeBank(present, 1) == 1);
	CHECK(spin::freeBank(present, 0) == 1);
	CHECK(spin::freeBank(present, -1) == 1);
	bool all[spin::BANKS] = {true, true, true, true};
	CHECK(spin::freeBank(all, 2) == -1);
}

static void testCache() {
	std::printf("cache\n");
	std::vector<spin::Message> sent;
	auto send = [&](const spin::Message& m) { sent.push_back(m); };
	spin::Cache cache;
	spin::Show want;
	want.style = spin::BAR;
	want.detent = 0;
	want.detentColour = 127;
	want.colour = spin::BANK_COLOURS[0];
	want.speed = 1;
	want.maxStep = 0;
	want.position = 100;

	// The first time: ring configuration, colour, input mode, position.
	int budget = 10;
	CHECK(cache.sync(2, want, 3, send, budget));
	CHECK(sent.size() == 4 && budget == 6);
	CHECK(sameBytes(sent[0], {0xf0, 0x00, 0x01, 0x79, 0x06, 0x01, 0x00, 0x02, 0x01, 0x00, 0x7f, 0xf7}));
	CHECK(sameBytes(sent[3], {0xb3, 0x42, 100}));
	// No change: no message.
	sent.clear();
	CHECK(cache.sync(2, want, 3, send, budget));
	CHECK(sent.empty());
	// Only the position changes: one message.
	want.position = 101;
	CHECK(cache.sync(2, want, 3, send, budget));
	CHECK(sent.size() == 1 && sameBytes(sent[0], {0xb3, 0x42, 101}));
	// Only the colour changes.
	sent.clear();
	want.colour = spin::COLOUR_WHITE;
	CHECK(cache.sync(2, want, 3, send, budget));
	CHECK(sent.size() == 1 && sent[0].bytes[6] == 0x01);
	// A budget that is too small: the remaining messages go in the next call.
	sent.clear();
	cache.forget(2);
	budget = 2;
	CHECK(!cache.sync(2, want, 3, send, budget));
	CHECK(sent.size() == 2 && budget == 0);
	budget = 10;
	CHECK(cache.sync(2, want, 3, send, budget));
	CHECK(sent.size() == 4);
	// A different knob has its own record.
	sent.clear();
	CHECK(cache.sync(7, want, 3, send, budget));
	CHECK(sent.size() == 4 && sent[0].bytes[7] == 7);
	// forgetAll() makes each knob send all again.
	sent.clear();
	cache.forgetAll();
	budget = 100;
	for (int i = 0; i < spin::KNOBS; ++i)
		CHECK(cache.sync(i, want, 3, send, budget));
	CHECK(sent.size() == 4 * spin::KNOBS);
}

int main() {
	testMessages();
	testDecode();
	testRings();
	testRanges();
	testBanks();
	testCache();
	if (failures == 0)
		std::printf("spin core: all tests passed\n");
	else
		std::printf("spin core: %d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
