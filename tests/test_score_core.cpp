// Tests of the score reader, the timeline, the clock follower, the player and the report.
// No Rack code is necessary. Run with: make test

#include "ScoreFacts.hpp"
#include "ScoreMidi.hpp"
#include "ScoreMidiIn.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <map>
#include <string>

using namespace score;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(double a, double b, double epsilon = 1e-6) {
	return std::fabs(a - b) <= epsilon;
}

static const Lane& lane(const Score& s, const char* name) {
	int index = s.findLane(name);
	if (index < 0) {
		std::printf("FAIL: no lane %s\n", name);
		failures++;
		static Lane empty;
		return empty;
	}
	return s.lanes[index];
}

// The text of the first error, or "".
static std::string firstError(const Score& s) {
	for (size_t i = 0; i < s.messages.size(); ++i)
		if (s.messages[i].error)
			return "line " + std::to_string(s.messages[i].line) + ": " + s.messages[i].text;
	return "";
}

static int warnings(const Score& s) {
	return (int) s.messages.size() - s.errorCount();
}

static bool has(const std::string& text, const char* part) {
	return text.find(part) != std::string::npos;
}

static int hitsIn(const Lane& l, double a, double b) {
	int n = 0;
	for (size_t i = 0; i < l.hits.size(); ++i)
		n += (l.hits[i].t >= a - EPS && l.hits[i].t < b - EPS) ? 1 : 0;
	return n;
}

static float cvAt(const Lane& l, double t) {
	float v = (float) l.start;
	for (size_t i = 0; i < l.segs.size() && l.segs[i].t <= t + EPS; ++i)
		v = l.segs[i].value(t);
	return v;
}

static bool gateAt(const Lane& l, double t) {
	for (size_t i = 0; i < l.gates.size(); ++i)
		if (t >= l.gates[i].on - EPS && t < l.gates[i].off - EPS)
			return true;
	return false;
}

static const char* BASE =
	"tempo 120\n"
	"section intro 2 bars snap 1\n"
	"section verse 4 bars snap 2\n"
	"section chorus 4 bars snap 3\n"
	"form intro verse chorus verse chorus\n";

static void testHeaderAndForm() {
	Score s = compile(std::string("title My Song\ntempo 96\nmeter 3/4\nclock 2\nkey Eb minor pentatonic\n") + "section a 4 bars\nsection b 6 beats\nform a b a\n");
	CHECK(s.ok());
	CHECK(s.title == "My Song");
	CHECK(s.tempo == 96.0 && s.tempoGiven);
	CHECK(s.meterN == 3 && s.meterD == 4 && s.clock == 2);
	CHECK(s.root == 3 && s.scale == 8);
	CHECK(closeTo(s.barBeats(), 3.0));
	CHECK(s.form.size() == 3);
	CHECK(closeTo(s.form[1].start, 12.0) && closeTo(s.form[1].end, 18.0));
	CHECK(s.form[2].occurrence == 2 && closeTo(s.form[2].start, 18.0));
	CHECK(closeTo(s.length, 30.0) && s.bars() == 10);
	CHECK(closeTo(s.seconds(), 30.0 * 60.0 / 96.0));
	CHECK(s.entryAt(0.0) == 0 && s.entryAt(11.99) == 0 && s.entryAt(12.0) == 1 && s.entryAt(29.9) == 2 && s.entryAt(30.0) == -1);
	CHECK(s.entryName(0) == "a#1" && s.entryName(1) == "b" && s.entryName(2) == "a#2");

	// 6/8: a beat is an eighth note.
	Score six = compile("tempo 120\nmeter 6/8\nsection a 2 bars\n");
	CHECK(six.ok() && closeTo(six.length, 12.0) && closeTo(six.secondsPerBeat(), 0.25));

	// With no form line, each section plays one time, in the order of the file.
	Score plain = compile("section a 1 bar\nsection b 2 bars\n");
	CHECK(plain.ok() && plain.form.size() == 2 && closeTo(plain.length, 12.0));
	CHECK(plain.entryName(1) == "b");

	// Defaults.
	CHECK(plain.tempo == 120.0 && !plain.tempoGiven && plain.clock == 4 && plain.root == 0 && plain.scale == 0);

	// Comments, empty lines, capital letters, and a Windows line end.
	Score comments = compile("# a comment\n\n  TEMPO 100   # at the end\r\nSection A 2 Bars\n");
	CHECK(comments.ok() && comments.tempo == 100.0 && comments.sections[0].name == "a");

	// Errors name the line.
	CHECK(has(firstError(compile("tempo fast\nsection a 1 bar\n")), "line 1: tempo"));
	CHECK(has(firstError(compile("section a 1 bar\nmeter 3/4\n")), "line 2: put the meter line before"));
	CHECK(has(firstError(compile("meter 4/5\nsection a 1 bar\n")), "line 1: meter"));
	CHECK(has(firstError(compile("key H major\nsection a 1 bar\n")), "unknown root note"));
	CHECK(has(firstError(compile("key C blues\nsection a 1 bar\n")), "unknown scale"));
	CHECK(has(firstError(compile("section a 1 bar\nform a b\n")), "there is no section \"b\""));
	CHECK(has(firstError(compile("section a 1 bar\nsection a 2 bars\n")), "two sections"));
	CHECK(has(firstError(compile("section bar 1 bar\n")), "cannot be a section name"));
	CHECK(has(firstError(compile("tempo 120\n")), "no sections"));
	CHECK(has(firstError(compile("section a 1 bar\nsectoin b 2 bars\n")), "line 2: there is no lane \"sectoin\""));
	Score unused = compile("section a 1 bar\nsection b 1 bar\nform a\n");
	CHECK(unused.ok() && warnings(unused) == 1);
}

static void testLanes() {
	Score s = compile(std::string(BASE) +
		"drum kick out 1\nnote bass out 3 octave 1 len 50%\ncv filter out 5 start 2.5\ngate pad out 6 invert\ntrig crash out 24 shift -5ms\nref pluck octave 4\n");
	CHECK(s.ok());
	CHECK(s.lanes.size() == 6);
	CHECK(lane(s, "kick").kind == LANE_DRUM && lane(s, "kick").out == 0 && lane(s, "kick").jacks() == 2);
	CHECK(lane(s, "bass").octave == 1 && closeTo(lane(s, "bass").len, 0.5));
	CHECK(closeTo(lane(s, "filter").start, 2.5));
	CHECK(lane(s, "pad").invert);
	CHECK(closeTo(lane(s, "crash").shiftMs, -5.0));
	CHECK(lane(s, "pluck").out == -1 && lane(s, "pluck").jacks() == 0);
	CHECK(s.jacks[0].role == ROLE_TRIG && s.jacks[1].role == ROLE_LEVEL && s.jacks[2].role == ROLE_PITCH && s.jacks[3].role == ROLE_GATE);
	CHECK(s.jacks[4].role == ROLE_CV && s.jacks[5].role == ROLE_GATE && s.jacks[5].invert && s.jacks[23].role == ROLE_TRIG);
	CHECK(s.jacks[6].role == ROLE_NONE);
	CHECK(closeTo(s.jacks[4].initial, 2.5));

	CHECK(has(firstError(compile(std::string(BASE) + "drum kick out 1\ncv x out 2\n")), "output 2 is already in use by the lane \"kick\""));
	CHECK(has(firstError(compile(std::string(BASE) + "drum kick out 48\n")), "cannot start at output 48"));
	CHECK(has(firstError(compile(std::string(BASE) + "cv x out 49\n")), "cannot read \"out 49\""));
	CHECK(has(firstError(compile(std::string(BASE) + "cv x\n")), "needs an output number"));
	CHECK(has(firstError(compile(std::string(BASE) + "cv x out 1\ntrig x out 2\n")), "two lanes"));
	CHECK(has(firstError(compile(std::string(BASE) + "cv verse out 1\n")), "the name of a lane and of a section"));
	CHECK(has(firstError(compile(std::string(BASE) + "cv play out 1\n")), "cannot be a lane name"));
	CHECK(has(firstError(compile(std::string(BASE) + "trig x out 1 invert\n")), "cannot read \"invert\""));
	CHECK(has(firstError(compile(std::string(BASE) + "ref x out 1\n")), "cannot read \"out 1\""));
	CHECK(has(firstError(compile(std::string(BASE) + "cv f out 1\nsection x 1 bar play f\n")), "is a cv lane"));
	CHECK(has(firstError(compile(std::string(BASE) + "section x 1 bar play nolane\n")), "there is no lane \"nolane\""));
	// A shift needs the tempo.
	Score noTempo = compile("section a 1 bar\ntrig x out 1 shift 10\n");
	CHECK(noTempo.ok() && warnings(noTempo) == 1);
}

static void testDrumsAndLayers() {
	// The main pattern plays only where the lane is in a play list. Bars are 4 beats.
	// intro 0-8, verse 8-24, chorus 24-40, verse 40-56, chorus 56-72.
	Score s = compile(
		"tempo 120\n"
		"drum kick out 1\n"
		"drum snare out 3\n"
		"section intro 2 bars\n"
		"section verse 4 bars play kick snare\n"
		"section chorus 4 bars play kick snare\n"
		"form intro verse chorus verse chorus\n"
		"kick = | X . . . o . . . g . . . 127 . . . |\n"
		"snare = |....X.......X...|\n"
		"kick chorus = | X X |\n"
		"snare before chorus 1 bar = | x x x x x x x x |\n"
		"snare chorus#2 bar 2 = off\n"
		"kick verse#2 bar -1 beat 4.5 = 90\n");
	CHECK(s.ok());
	CHECK(warnings(s) == 0);
	const Lane& kick = lane(s, "kick");
	const Lane& snare = lane(s, "snare");
	// Intro: silent. Verse 1: 4 hits in each bar, with the 4 velocities.
	CHECK(hitsIn(kick, 0, 8) == 0);
	CHECK(hitsIn(kick, 8, 24) == 16);
	CHECK(kick.hits.size() > 4 && closeTo(kick.hits[0].t, 8.0) && kick.hits[0].velocity == 100);
	CHECK(closeTo(kick.hits[1].t, 9.0) && kick.hits[1].velocity == 70);
	CHECK(closeTo(kick.hits[2].t, 10.0) && kick.hits[2].velocity == 32);
	CHECK(closeTo(kick.hits[3].t, 11.0) && kick.hits[3].velocity == 127);
	// Chorus: the pattern of the section replaces the main pattern (2 hits in each bar).
	CHECK(hitsIn(kick, 24, 40) == 8 && hitsIn(kick, 56, 72) == 8);
	// Verse 2: the main pattern, and one more hit at the last bar, beat 4.5. It does not silence the bar.
	CHECK(hitsIn(kick, 40, 56) == 17);
	bool extra = false;
	for (size_t i = 0; i < kick.hits.size(); ++i)
		extra = extra || (closeTo(kick.hits[i].t, 55.5) && kick.hits[i].velocity == 90);
	CHECK(extra);
	// Snare: 2 hits in each bar, but the bar before each chorus has the fill of 8 hits.
	CHECK(hitsIn(snare, 8, 20) == 6);
	CHECK(hitsIn(snare, 20, 24) == 8 && hitsIn(snare, 52, 56) == 8);
	// Chorus 2, bar 2 is silent. The other bars play.
	CHECK(hitsIn(snare, 24, 40) == 8);
	CHECK(hitsIn(snare, 56, 60) == 2 && hitsIn(snare, 60, 64) == 0 && hitsIn(snare, 64, 72) == 4);
	// The level output keeps the velocity until the next hit.
	CHECK(s.jacks[1].role == ROLE_LEVEL);
	CHECK(closeTo(s.jacks[1].initial, 100 * 10.0 / 127.0, 1e-4));
	CHECK(s.jacks[1].channels[0].segs.size() == kick.hits.size());
	CHECK(closeTo(s.jacks[1].channels[0].segs[3].v1, 10.0, 1e-4));
	CHECK(s.jacks[0].channels[0].trigs.size() == kick.hits.size());

	// A later line wins where two lines overlap.
	Score order = compile(std::string(BASE) + "drum d out 1\nd verse = | x x x x |\nd verse bar 2..3 = | x |\nd verse bar 3 = | x x |\n");
	CHECK(order.ok());
	const Lane& d = lane(order, "d");
	CHECK(hitsIn(d, 8, 12) == 4 && hitsIn(d, 12, 16) == 1 && hitsIn(d, 16, 20) == 2 && hitsIn(d, 20, 24) == 4);

	// A pattern with more bars than the place: a warning, and the end does not play.
	Score longer = compile(std::string(BASE) + "drum d out 1\nd intro = | x | x | x x |\n");
	CHECK(longer.ok() && warnings(longer) == 1 && lane(longer, "d").hits.size() == 2);

	// A pattern repeats. A bar with 12 steps gives triplets.
	Score triplets = compile(std::string(BASE) + "drum d out 1\nd intro = | x x x x x x x x x x x x |\n");
	CHECK(lane(triplets, "d").hits.size() == 24 && closeTo(lane(triplets, "d").hits[1].t, 1.0 / 3.0));

	// Steps for each beat: the pattern of 3 steps repeats across the bar lines.
	Score steps = compile(std::string(BASE) + "drum d out 1\nd intro = /4 x . .\n");
	CHECK(lane(steps, "d").hits.size() == 11 && closeTo(lane(steps, "d").hits[10].t, 7.5));

	// No | and no /: the steps divide the place.
	Score divide = compile(std::string(BASE) + "drum d out 1\nd before verse 2 beats = x x x x\n");
	// "before verse" is before each time that the verse plays.
	CHECK(lane(divide, "d").hits.size() == 8 && closeTo(lane(divide, "d").hits[0].t, 6.0) && closeTo(lane(divide, "d").hits[3].t, 7.5) && closeTo(lane(divide, "d").hits[4].t, 38.0));

	// A main pattern that no section plays: a warning.
	Score never = compile(std::string(BASE) + "drum d out 1\nd = | x |\n");
	CHECK(never.ok() && warnings(never) == 1 && lane(never, "d").hits.empty());

	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse = | x y |\n")), "cannot read the step \"y\""));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse = | 128 |\n")), "cannot read the step \"128\""));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse = | x || x |\n")), "empty bar"));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse\n")), "needs = and then what to play"));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse = on\n")), "\"on\" is not possible here"));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd = | x |\nd = | x x |\n")), "already has a main pattern on line 7"));
	CHECK(has(firstError(compile(std::string(BASE) + "drum d out 1\nd verse = x | x\n")), "must start with |"));
}

static void testPlaces() {
	const std::string head = std::string(BASE) + "trig t out 1\n";
	// intro 0-8, verse 8-24, chorus 24-40, verse 40-56, chorus 56-72.
	Score s = compile(head +
		"t verse\n"
		"t chorus#2 bar 3\n"
		"t verse bar -1 beat 2.5\n"
		"t song bar 2 beat 4\n"
		"t before chorus 2 beats\n"
		"t before chorus#1 1 bar\n");
	CHECK(s.ok());
	const Lane& t = lane(s, "t");
	double expected[] = {7.0, 8.0, 20.0, 21.5, 22.0, 40.0, 53.5, 54.0, 64.0};
	CHECK(t.hits.size() == 9);
	for (size_t i = 0; i < t.hits.size() && i < 9; ++i)
		CHECK(closeTo(t.hits[i].t, expected[i]));
	// The places for the report: a plain trigger is one moment.
	CHECK(s.occurrences.size() == 9);
	CHECK(s.occurrences[0].total == 2 && closeTo(s.occurrences[0].b, s.occurrences[0].a));

	// A range of bars, with negative numbers, and a range of beats.
	Score g = compile(std::string(BASE) + "gate g out 1\ng verse#1 bar -2..-1\ng chorus#1 bar 1 beat 3..4 = on\n");
	CHECK(g.ok());
	CHECK(lane(g, "g").gates.size() == 2);
	CHECK(closeTo(lane(g, "g").gates[0].on, 16.0) && closeTo(lane(g, "g").gates[0].off, 24.0));
	CHECK(closeTo(lane(g, "g").gates[1].on, 26.0) && closeTo(lane(g, "g").gates[1].off, 28.0));
	Score g2 = compile(std::string(BASE) + "gate g out 1\ng chorus#1 bar 2 beat 3..4 = on\n");
	CHECK(closeTo(lane(g2, "g").gates[0].on, 30.0) && closeTo(lane(g2, "g").gates[0].off, 32.0));

	CHECK(has(firstError(compile(head + "t nosuch\n")), "there is no section \"nosuch\""));
	CHECK(has(firstError(compile(head + "t verse#3\n")), "does not play 3 times"));
	CHECK(has(firstError(compile(head + "t verse bar 5\n")), "has 4 bars"));
	CHECK(has(firstError(compile(head + "t verse bar 0\n")), "cannot read \"bar 0\""));
	CHECK(has(firstError(compile(head + "t verse bar 1 beat 5\n")), "the beat is not in the bar"));
	CHECK(has(firstError(compile(head + "t verse bar 1..2 beat 2\n")), "a beat goes with one bar"));
	CHECK(has(firstError(compile(head + "t before chorus\n")), "before needs a length"));
	CHECK(has(firstError(compile(head + "t verse bar\n")), "at the end of the place"));
	CHECK(has(firstError(compile(head + "t verse#x\n")), "Use a number after #"));
	// Before the first section: nothing is there. A warning, no error.
	Score first = compile(head + "t before intro 1 bar\n");
	CHECK(first.ok() && warnings(first) == 1 && lane(first, "t").hits.empty());
	// A span that starts before the song is cut.
	Score cut = compile("section a 1 bar\nsection b 1 bar\ngate g out 1\ng before b 2 bars\n");
	CHECK(cut.ok() && warnings(cut) == 1 && closeTo(lane(cut, "g").gates[0].on, 0.0) && closeTo(lane(cut, "g").gates[0].off, 4.0));
}

static void testNotes() {
	const std::string head = "tempo 120\nkey D dorian\nsection a 2 bars play n\nnote n out 1 octave 3\n";
	// D dorian: D E F G A B C. Octave 3: D3 = MIDI 50.
	Score s = compile(head + "n = | 1 2 3b 4# 5, 1' 8 C4 | F#2+A2+1 - . Bb1 |\n");
	CHECK(s.ok());
	const Lane& n = lane(s, "n");
	CHECK(n.notes.size() == 10);
	int expected[] = {50, 52, 52, 56, 45, 62, 62, 60};
	for (int i = 0; i < 8; ++i)
		CHECK(n.notes[i].midi.size() == 1 && n.notes[i].midi[0] == expected[i]);
	// Each of the 8 steps is half a beat. The gate is 80% of the step.
	CHECK(closeTo(n.notes[1].on, 0.5) && closeTo(n.notes[1].off, 0.9));
	// The chord, with a tie: the gate is one step and 80% of the next step. A step is one beat here.
	CHECK(n.notes[8].midi.size() == 3 && n.notes[8].midi[0] == 42 && n.notes[8].midi[1] == 45 && n.notes[8].midi[2] == 50);
	CHECK(closeTo(n.notes[8].on, 4.0) && closeTo(n.notes[8].off, 5.8));
	CHECK(n.notes[9].midi[0] == 34 && closeTo(n.notes[9].on, 7.0));
	CHECK(n.channels == 3);
	// Pitch and gate outputs: 3 channels. 1 V/oct with C4 = 0 V.
	CHECK(s.jacks[0].role == ROLE_PITCH && s.jacks[0].channels.size() == 3 && s.jacks[1].channels.size() == 3);
	CHECK(closeTo(s.jacks[0].channels[0].segs[0].v1, (50 - 60) / 12.0, 1e-5));
	CHECK(s.jacks[1].channels[0].gates.size() == 10 && s.jacks[1].channels[1].gates.size() == 1 && s.jacks[1].channels[2].gates.size() == 1);
	CHECK(closeTo(s.jacks[0].channels[2].segs[0].v1, (50 - 60) / 12.0, 1e-5));

	// A pentatonic scale has 5 degrees: degree 6 is the root of the next octave.
	Score penta = compile("key A minor pentatonic\nsection a 1 bar\nnote n out 1\nn a = | 1 5 6 7 |\n");
	CHECK(penta.ok());
	CHECK(lane(penta, "n").notes[0].midi[0] == 57 && lane(penta, "n").notes[1].midi[0] == 67 && lane(penta, "n").notes[2].midi[0] == 69 && lane(penta, "n").notes[3].midi[0] == 72);

	// The tie of the first step continues the last note of the repeat before it.
	Score wrap = compile("section a 2 bars\nnote n out 1 len 100%\nn a = | - 3 . 1 |\n");
	CHECK(wrap.ok());
	const Lane& w = lane(wrap, "n");
	CHECK(w.notes.size() == 4);
	CHECK(closeTo(w.notes[1].on, 3.0) && closeTo(w.notes[1].off, 5.0));
	// The last note stops at the end of the place.
	CHECK(closeTo(w.notes[3].on, 7.0) && closeTo(w.notes[3].off, 8.0));

	// A line for one bar cuts a long note of the main pattern, and the pattern continues after it.
	Score cutNote = compile("section a 3 bars play n\nnote n out 1 len 100%\nn = | 1 - - - |\nn a bar 2 = | 5 . . . |\n");
	CHECK(cutNote.ok());
	const Lane& c = lane(cutNote, "n");
	CHECK(c.notes.size() == 3 && closeTo(c.notes[0].off, 4.0) && closeTo(c.notes[1].on, 4.0) && closeTo(c.notes[1].off, 5.0) && closeTo(c.notes[2].on, 8.0));

	// off silences a lane for a span.
	Score off = compile("section a 2 bars play n\nnote n out 1\nn = | 1 1 1 1 |\nn a bar 2 = off\n");
	CHECK(off.ok() && lane(off, "n").notes.size() == 4);

	// A ref lane has notes but no output.
	Score ref = compile("section a 1 bar play r\nref r\nr = /4 1 . 3 5\n");
	CHECK(ref.ok() && lane(ref, "r").notes.size() == 12);
	for (int j = 0; j < OUTPUTS; ++j)
		CHECK(ref.jacks[j].role == ROLE_NONE);

	CHECK(has(firstError(compile(head + "n a = | b3 |\n")), "write note names with a capital letter"));
	CHECK(has(firstError(compile(head + "n a = | C |\n")), "needs an octave number"));
	CHECK(has(firstError(compile(head + "n a = | 0 |\n")), "a degree starts at 1"));
	CHECK(has(firstError(compile(head + "n a = | 1+ |\n")), "a chord looks like this"));
	CHECK(has(firstError(compile(head + "n a = | 3x |\n")), "a degree looks like this"));
	CHECK(has(firstError(compile(head + "n a = | x |\n")), "a note is a degree"));
	CHECK(has(firstError(compile(head + "n a bar 1 beat 2 = 1\n")), "a pattern needs a span"));
}

static void testGates() {
	// intro 0-8, verse 8-24, chorus 24-40, verse 40-56, chorus 56-72.
	Score s = compile(
		"section intro 2 bars play pad\n"
		"section verse 4 bars play pad lead\n"
		"section chorus 4 bars play lead\n"
		"form intro verse chorus verse chorus\n"
		"gate pad out 1\n"
		"gate lead out 2\n"
		"pad before chorus 2 beats = off\n"
		"pad chorus#1 bar 1 beat 1..2 = on\n"
		"lead verse bar 1 = off\n");
	CHECK(s.ok());
	const Lane& pad = lane(s, "pad");
	// Intro and verse 1 are one gate, to 2 beats before the chorus. Then 2 beats in the chorus.
	CHECK(pad.gates.size() == 3);
	CHECK(closeTo(pad.gates[0].on, 0.0) && closeTo(pad.gates[0].off, 22.0) && !pad.gates[0].retrigger);
	CHECK(closeTo(pad.gates[1].on, 24.0) && closeTo(pad.gates[1].off, 26.0));
	CHECK(closeTo(pad.gates[2].on, 40.0) && closeTo(pad.gates[2].off, 54.0));
	const Lane& lead = lane(s, "lead");
	CHECK(!gateAt(lead, 8.0) && gateAt(lead, 12.0) && gateAt(lead, 39.9) && !gateAt(lead, 40.0) && gateAt(lead, 44.0) && gateAt(lead, 71.9));

	// A pattern: x is a new gate, - continues it, . is low.
	Score p = compile("section a 1 bar\ngate g out 1\ng a = | x x - . |\n");
	CHECK(p.ok());
	const Lane& g = lane(p, "g");
	CHECK(g.gates.size() == 2);
	CHECK(closeTo(g.gates[0].off, 1.0) && closeTo(g.gates[1].on, 1.0) && closeTo(g.gates[1].off, 3.0) && g.gates[1].retrigger);

	CHECK(has(firstError(compile("section a 1 bar\ngate g out 1\ng a bar 1 beat 2\n")), "a gate needs a span"));
	CHECK(has(firstError(compile("section a 1 bar\ngate g out 1\ng = on\n")), "a line with no place"));
}

static void testCv() {
	// intro 0-8, verse 8-24, chorus 24-40, verse 40-56, chorus 56-72.
	const std::string head = std::string(BASE) + "cv f out 1 start 1\n";
	Score s = compile(head +
		"f verse#1 = ramp 2 6\n"
		"f chorus#1 = set 50%\n"
		"f chorus#1 bar 2 = hold 9\n"
		"f verse#2 = ramp 0 exp\n"
		"f chorus#2 bar 1 = ramp 0 8 log\n"
		"f chorus#2 bar 3 beat 1 = set s3\n"
		"f chorus#2 bar 4 = | 1 . -2 - |\n");
	CHECK(s.ok());
	const Lane& f = lane(s, "f");
	CHECK(closeTo(cvAt(f, 0.0), 1.0) && closeTo(cvAt(f, 7.9), 1.0));
	CHECK(closeTo(cvAt(f, 8.0), 2.0) && closeTo(cvAt(f, 16.0), 4.0) && closeTo(cvAt(f, 23.999), 6.0, 1e-3));
	// set, then a hold for one bar, then the value before the hold.
	CHECK(closeTo(cvAt(f, 24.0), 5.0) && closeTo(cvAt(f, 28.0), 9.0) && closeTo(cvAt(f, 31.9), 9.0) && closeTo(cvAt(f, 32.0), 5.0));
	// A ramp with one value starts from the value at that moment. exp is slow at the start.
	CHECK(closeTo(cvAt(f, 40.0), 5.0) && closeTo(cvAt(f, 48.0), 5.0 - 5.0 * 0.125, 1e-5) && closeTo(cvAt(f, 55.999), 0.0, 1e-2));
	// log is fast at the start. After the ramp the value stays.
	CHECK(closeTo(cvAt(f, 58.0), 8.0 * 0.875, 1e-5) && closeTo(cvAt(f, 60.0), 8.0) && closeTo(cvAt(f, 63.9), 8.0));
	CHECK(closeTo(cvAt(f, 64.0), slotVolts(3)) && closeTo(slotVolts(3), 3.125) && closeTo(slotVolts(1), 0.625) && closeTo(slotVolts(8), 9.375));
	CHECK(closeTo(cvAt(f, 68.0), 1.0) && closeTo(cvAt(f, 69.0), 1.0) && closeTo(cvAt(f, 70.0), -2.0) && closeTo(cvAt(f, 71.9), -2.0));

	// A hold on top of a ramp: after the hold, the ramp continues where it is at that moment.
	Score h = compile(head + "f verse#1 = ramp 0 8\nf verse#1 bar 2 = hold 10\n");
	const Lane& hf = lane(h, "f");
	CHECK(closeTo(cvAt(hf, 11.0), 1.5) && closeTo(cvAt(hf, 12.0), 10.0) && closeTo(cvAt(hf, 16.0), 4.0) && closeTo(cvAt(hf, 20.0), 6.0));

	// The curves.
	CHECK(closeTo(shape(CURVE_LIN, 0.5), 0.5) && closeTo(shape(CURVE_SMOOTH, 0.5), 0.5) && closeTo(shape(CURVE_EXP, 0.5), 0.125) && closeTo(shape(CURVE_LOG, 0.5), 0.875));
	CHECK(shape(CURVE_EXP, -1.0) == 0.0 && shape(CURVE_LOG, 2.0) == 1.0);

	// Arrows and "to" are optional words in a ramp.
	Score arrows = compile(head + "f verse#1 = ramp 2 -> 6 smooth\nf chorus#1 = ramp 1 to 3\n");
	CHECK(arrows.ok() && closeTo(cvAt(lane(arrows, "f"), 16.0), 4.0));

	CHECK(has(firstError(compile(head + "f = set 5\n")), "a cv event needs a place"));
	CHECK(has(firstError(compile(head + "f verse = set 11\n")), "cannot read \"11\""));
	CHECK(has(firstError(compile(head + "f verse = ramp\n")), "ramp needs one or two values"));
	CHECK(has(firstError(compile(head + "f verse bar 1 beat 2 = ramp 0 5\n")), "ramp needs a span"));
	CHECK(has(firstError(compile(head + "f verse bar 1 beat 2 = hold 5\n")), "hold needs a span"));
	CHECK(has(firstError(compile(head + "f verse = on\n")), "\"on\" is not possible here"));
	CHECK(has(firstError(compile(head + "f verse = | 1 z |\n")), "cannot read the step \"z\""));
	CHECK(has(firstError(compile(std::string(BASE) + "trig t out 1\nt verse = set 5\n")), "is for cv lanes"));
}

static void testSlotAndShift() {
	Score s = compile(std::string(BASE));
	CHECK(s.slot.channels[0].segs.size() == 5);
	CHECK(closeTo(s.slot.initial, 0.625) && closeTo(s.slot.channels[0].segs[1].v1, 1.875) && closeTo(s.slot.channels[0].segs[2].v1, 3.125));
	CHECK(closeTo(s.slot.channels[0].segs[2].t, 24.0));
	Score none = compile("section a 1 bar\n");
	CHECK(none.slot.channels[0].segs.empty() && none.slot.initial == 0.f);

	// 120 BPM: 10 ms = 0.02 beats. A shift before the start of the song stops at the start.
	Score shifted = compile(std::string(BASE) + "drum late out 1 shift 10\ndrum early out 3 shift -10\nlate intro = | x x |\nearly intro = | x x |\n");
	CHECK(shifted.ok());
	// The lane keeps the times as written. The output jacks play them shifted.
	CHECK(closeTo(lane(shifted, "late").hits[0].t, 0.0) && closeTo(lane(shifted, "late").hits[1].t, 2.0));
	CHECK(closeTo(shifted.jacks[0].channels[0].trigs[0], 0.02) && closeTo(shifted.jacks[0].channels[0].trigs[1], 2.02));
	CHECK(closeTo(shifted.jacks[1].channels[0].segs[1].t, 2.02));
	CHECK(closeTo(shifted.jacks[2].channels[0].trigs[0], 0.0) && closeTo(shifted.jacks[2].channels[0].trigs[1], 1.98));
	// Notes, gates and voltages shift too.
	Score more = compile(std::string(BASE) + "note n out 1 shift 10 len 100%\ngate g out 3 shift 10\ncv f out 4 shift 10\nn intro = | 1 . . . |\ng verse#1 bar 1\nf verse#1 = ramp 0 8\n");
	CHECK(more.ok());
	CHECK(closeTo(lane(more, "n").notes[0].on, 0.0) && closeTo(more.jacks[1].channels[0].gates[0].on, 0.02) && closeTo(more.jacks[1].channels[0].gates[0].off, 1.02));
	CHECK(closeTo(more.jacks[0].channels[0].segs[0].t, 0.02));
	CHECK(closeTo(more.jacks[2].channels[0].gates[0].on, 8.02) && closeTo(more.jacks[2].channels[0].gates[0].off, 12.02));
	CHECK(closeTo(lane(more, "f").segs[0].t, 8.0) && closeTo(more.jacks[3].channels[0].segs[0].t, 8.02) && closeTo(more.jacks[3].channels[0].segs[0].r1, 24.02));
}

// Plays a score with a clock, as the module does. Calls `each` for each sample.
struct Rig {
	Score s;
	Transport transport;
	Player player;
	double rate = 48000.0;
	int samplesPerPulse = 6000;  // 120 BPM, 4 pulses for each beat
	long sample = 0;
	bool ended = false;

	explicit Rig(const std::string& text) : s(compile(text)) {
		transport.reset(0.0, s.length, s.clock, s.secondsPerBeat() / s.clock);
		player.attach(&s, 0.0);
	}

	// One sample. `clock`: a clock pulse starts on this sample.
	void step(bool clock) {
		transport.time(1.0 / rate);
		if (clock && transport.pulse())
			ended = true;
		if (clock && transport.wrapped)
			player.jump(transport.position());
		double position = std::min(transport.position(), s.length);
		if (transport.playing())
			player.play(position, 1.0 / rate);
		else
			player.idle(position);
		sample++;
	}

	void run(long samples) {
		for (long i = 0; i < samples; ++i)
			step(sample % samplesPerPulse == 0);
	}
};

static void testTransport() {
	Transport t;
	t.reset(0.0, 8.0, 4, 0.125);
	CHECK(t.state == Transport::ARMED && closeTo(t.position(), 0.0) && !t.playing());
	// Time before the first pulse does not move the song.
	t.time(1.0);
	CHECK(closeTo(t.position(), 0.0));
	CHECK(!t.pulse());
	CHECK(t.state == Transport::RUNNING && closeTo(t.position(), 0.0) && t.playing());
	// Between two pulses the position moves at the speed of the estimate.
	t.time(0.0625);
	CHECK(closeTo(t.position(), 0.125));
	// It waits just before the next pulse, also when that pulse is late.
	t.time(0.1);
	CHECK(t.position() < 0.25 && t.position() > 0.2499);
	CHECK(!t.pulse());
	CHECK(closeTo(t.position(), 0.25));
	// The new speed is the time between the last two pulses (0.1625 s).
	t.time(0.08125);
	CHECK(closeTo(t.position(), 0.375));
	// The clock stops: more than two periods with no pulse.
	t.time(0.5);
	CHECK(t.stalled && !t.playing() && t.position() < 0.5);
	// The next pulse continues. The long pause does not become the speed.
	CHECK(!t.pulse());
	CHECK(!t.stalled && closeTo(t.position(), 0.5) && closeTo(t.period, 0.1625));
	// The song ends on the pulse that reaches the end: 8 beats = 32 pulses, so pulse 33.
	bool end = false;
	int pulses = 3;
	while (!end && pulses < 100) {
		t.time(0.1);
		end = t.pulse();
		pulses++;
	}
	CHECK(end && pulses == 33 && t.state == Transport::ENDED);
	// After the end, pulses do nothing.
	CHECK(!t.pulse() && t.state == Transport::ENDED && !t.playing());
	// A reset goes to a start bar.
	t.reset(4.0, 8.0, 4, 0.0);
	CHECK(t.state == Transport::ARMED && closeTo(t.position(), 4.0) && closeTo(t.period, 0.1));
	t.pulse();
	CHECK(closeTo(t.position(), 4.0));
}

static void testPlayer() {
	// 120 BPM, clock 4: a pulse each 6000 samples at 48 kHz. One beat = 24000 samples.
	Rig rig(
		"tempo 120\n"
		"section a 1 bar snap 2\n"
		"section b 1 bar snap 5\n"
		"drum d out 1\n"
		"note n out 3 len 100%\n"
		"cv f out 5 start 1\n"
		"gate g out 6 invert\n"
		"trig t out 7\n"
		"d a = | 127 . 64 . |\n"
		"n a = | 1 3+5 . . |\n"
		"f a = ramp 0 8\n"
		"g a bar 1 beat 2..3 = on\n"
		"t a bar 1 beat 1.125\n"
		"t b bar 1\n");
	CHECK(rig.s.ok());
	// Before the first clock pulse: voltages have their start value, gates and triggers are low,
	// an inverted gate is high, and SLOT has the slot of the first section.
	rig.player.idle(0.0);
	CHECK(rig.player.out[0][0] == 0.f && closeTo(rig.player.out[1][0], 10.0));
	CHECK(rig.player.out[3][0] == 0.f && closeTo(rig.player.out[4][0], 0.0) && closeTo(rig.player.out[5][0], 10.0));
	CHECK(closeTo(rig.player.slot, 1.875));
	// The first sample has the first clock pulse: the song starts.
	rig.run(1);
	CHECK(closeTo(rig.player.out[0][0], 10.0));   // drum trigger
	CHECK(closeTo(rig.player.out[1][0], 10.0));   // level 127
	CHECK(closeTo(rig.player.out[2][0], -1.0));   // C3
	CHECK(closeTo(rig.player.out[3][0], 10.0));   // note gate
	CHECK(rig.player.channels[2] == 2 && rig.player.channels[3] == 2);
	CHECK(rig.player.out[3][1] == 0.f);
	CHECK(rig.player.out[6][0] == 0.f);
	// The trigger is 1 ms long (48 samples).
	rig.run(46);
	CHECK(closeTo(rig.player.out[0][0], 10.0));
	rig.run(3);
	CHECK(rig.player.out[0][0] == 0.f);
	// The trigger at beat 1.125 is between two clock pulses (half of a sixteenth = 3000 samples).
	rig.run(2948);
	CHECK(rig.player.out[6][0] == 0.f);
	rig.run(4);
	CHECK(closeTo(rig.player.out[6][0], 10.0));
	// Beat 2 (sample 24000): the chord starts. The first channel gets a new gate, so it goes low for 1 ms.
	rig.run(24000 - rig.sample - 1);
	CHECK(closeTo(rig.player.out[3][0], 10.0) && rig.player.out[3][1] == 0.f);
	CHECK(closeTo(rig.player.out[5][0], 10.0));
	rig.run(2);
	CHECK(rig.player.out[3][0] == 0.f && closeTo(rig.player.out[3][1], 10.0));
	CHECK(closeTo(rig.player.out[2][0], (52 - 60) / 12.0, 1e-5) && closeTo(rig.player.out[2][1], (55 - 60) / 12.0, 1e-5));
	CHECK(rig.player.out[5][0] == 0.f);  // the inverted gate is low while the gate is on
	CHECK(closeTo(rig.player.out[4][0], 2.0, 1e-3));  // the ramp: 0 to 8 V in 4 beats
	rig.run(60);
	CHECK(closeTo(rig.player.out[3][0], 10.0));
	// Beat 3 (sample 48000): the second drum hit has a lower level. The notes stopped.
	rig.run(48000 - rig.sample + 1);
	CHECK(closeTo(rig.player.out[0][0], 10.0) && closeTo(rig.player.out[1][0], 64 * 10.0 / 127.0, 1e-4));
	CHECK(rig.player.out[3][0] == 0.f && rig.player.out[3][1] == 0.f);
	CHECK(closeTo(rig.player.out[4][0], 4.0, 1e-3));
	// Section b (sample 96000): the slot changes on the clock pulse, and the trigger plays.
	rig.run(96000 - rig.sample);
	CHECK(closeTo(rig.player.slot, 1.875) && rig.player.out[6][0] == 0.f);
	rig.run(1);
	CHECK(closeTo(rig.player.slot, 5.625) && closeTo(rig.player.out[6][0], 10.0));
	CHECK(closeTo(rig.player.out[4][0], 8.0, 1e-3));
	// The end (sample 192000): the pulse there ends the song.
	rig.run(192000 - rig.sample);
	CHECK(!rig.ended);
	rig.run(1);
	CHECK(rig.ended && rig.transport.state == Transport::ENDED);
	CHECK(rig.player.out[0][0] == 0.f && closeTo(rig.player.out[4][0], 8.0, 1e-3) && closeTo(rig.player.slot, 5.625));

	// Go to a place in the song: no old trigger plays, and voltages have the value of that place.
	rig.player.seek(5.0);
	CHECK(rig.player.out[6][0] == 0.f && closeTo(rig.player.out[4][0], 8.0, 1e-3) && closeTo(rig.player.slot, 5.625));
	rig.player.seek(2.0);
	CHECK(closeTo(rig.player.out[4][0], 4.0, 1e-3) && closeTo(rig.player.out[1][0], 64 * 10.0 / 127.0, 1e-4));
	rig.player.play(2.0, 1.0 / 48000.0);
	CHECK(closeTo(rig.player.out[0][0], 10.0));  // the hit at exactly that place plays

	// The clock stops in a note: the gate goes low. It goes high again when the clock continues.
	Rig stop("tempo 120\nsection a 2 bars\nnote n out 1 len 100%\nn a = | 1 - - - |\n");
	stop.run(12001);
	CHECK(closeTo(stop.player.out[1][0], 10.0));
	for (int i = 0; i < 30000; ++i)
		stop.step(false);
	CHECK(stop.transport.stalled && stop.player.out[1][0] == 0.f);
	stop.step(true);
	CHECK(closeTo(stop.player.out[1][0], 10.0) && closeTo(stop.transport.position(), 0.75));

	// A pattern of gate steps: a new step makes the gate go low for 1 ms.
	Rig gates("tempo 120\nsection a 1 bar\ngate g out 1\ng a = | x x - . |\n");
	gates.run(23999);
	CHECK(closeTo(gates.player.out[0][0], 10.0));
	gates.run(3);
	CHECK(gates.player.out[0][0] == 0.f);
	gates.run(60);
	CHECK(closeTo(gates.player.out[0][0], 10.0));
	gates.run(48000);
	CHECK(gates.player.out[0][0] == 0.f);
}

static void testLoopAndMute() {
	// Outputs 25 to 48. Their Rack ports are after the four ports SLOT, CLK, RUN and END.
	Score wide = compile(std::string(BASE) + "drum kick out 24\nnote lead out 47\ncv f out 26\n");
	CHECK(wide.ok());
	CHECK(wide.jacks[23].role == ROLE_TRIG && wide.jacks[24].role == ROLE_LEVEL && wide.jacks[25].role == ROLE_CV);
	CHECK(wide.jacks[46].role == ROLE_PITCH && wide.jacks[47].role == ROLE_GATE);
	CHECK(rackPort(0) == 0 && rackPort(23) == 23 && rackPort(24) == 28 && rackPort(47) == 51);
	CHECK(has(Report::check(wide), "out 47") && has(Report::check(wide), "out 25 = port 28"));
	CHECK(!has(Report::check(compile(exampleText())), "RackMCP: the port"));

	// A loop: the pulse at the end of the loop goes back to its start, and the song does not end.
	Transport t;
	t.reset(4.0, 16.0, 4, 0.125);
	t.loop = true;
	t.loopA = 4.0;
	t.loopB = 8.0;
	int wraps = 0;
	bool ended = false;
	for (int i = 0; i < 17; ++i) {
		t.time(0.125);
		ended = t.pulse() || ended;
		wraps += t.wrapped ? 1 : 0;
		CHECK(t.wrapped == (i == 16));
	}
	CHECK(wraps == 1 && !ended && closeTo(t.position(), 4.0) && t.playing());
	t.time(0.125);
	t.pulse();
	CHECK(closeTo(t.position(), 4.25) && !t.wrapped);
	// With the loop off, the song continues to its end.
	t.loop = false;
	int pulses = 0;
	while (!ended && pulses < 200) {
		t.time(0.125);
		ended = t.pulse();
		pulses++;
	}
	CHECK(ended && pulses == 47 && t.state == Transport::ENDED);
	// The loop of the last section: no end.
	t.reset(12.0, 16.0, 4, 0.125);
	t.loop = true;
	t.loopA = 12.0;
	t.loopB = 16.0;
	ended = false;
	wraps = 0;
	for (int i = 0; i < 81; ++i) {
		t.time(0.125);
		ended = t.pulse() || ended;
		wraps += t.wrapped ? 1 : 0;
	}
	CHECK(!ended && wraps == 5 && closeTo(t.position(), 12.0));

	const char* song =
		"tempo 120\n"
		"section a 1 bar\n"
		"section b 1 bar\n"
		"drum d out 1\n"
		"note n out 3 len 100%\n"
		"gate g out 5\n"
		"cv f out 6\n"
		"trig t out 7\n"
		"gate gi out 8 invert\n"
		"d a = | 127 . . . |\n"
		"d b = | . 100 . . |\n"
		"n a = | 1 - - - |\n"
		"n b = | 2 - - - |\n"
		"g a = | x - - - |\n"
		"gi a = | x - - - |\n"
		"f a = ramp 0 8\n"
		"t a bar 1\n";
	// The loop of section a in the player. One bar = 96000 samples.
	Rig loop(song);
	CHECK(loop.s.ok());
	loop.transport.loop = true;
	loop.transport.loopA = 0.0;
	loop.transport.loopB = 4.0;
	loop.run(96000);
	CHECK(closeTo(loop.player.out[3][0], 10.0) && closeTo(loop.player.out[4][0], 10.0) && loop.player.out[0][0] == 0.f);
	CHECK(closeTo(loop.player.out[5][0], 8.0, 1e-2));
	// The pulse at the end of the section: the song is at the start of the section again.
	loop.run(1);
	CHECK(!loop.ended && closeTo(loop.transport.position(), 0.0));
	CHECK(closeTo(loop.player.out[0][0], 10.0) && closeTo(loop.player.out[1][0], 10.0));  // the first hit plays again
	CHECK(closeTo(loop.player.out[6][0], 10.0));                                          // and the trigger
	CHECK(loop.player.out[3][0] == 0.f);             // the gate of the note goes low for 1 ms: the envelope starts again
	CHECK(closeTo(loop.player.out[4][0], 10.0));     // a gate lane stays high: no gap in the voice
	CHECK(closeTo(loop.player.out[5][0], 0.0, 1e-2));
	loop.run(60);
	CHECK(closeTo(loop.player.out[3][0], 10.0) && closeTo(loop.player.out[2][0], -1.0));
	// The loop goes off: section b plays next, and then the song ends.
	loop.transport.loop = false;
	loop.run(2 * 96000 + 24000 - loop.sample + 1);
	CHECK(closeTo(loop.player.out[0][0], 10.0) && closeTo(loop.player.out[1][0], 100 * 10.0 / 127.0, 1e-4));
	loop.run(3 * 96000 - loop.sample + 1);
	CHECK(loop.ended);

	// Mute and solo. A lane with events can be muted. A cv lane is a control: it continues.
	Score s = compile(song);
	std::vector<int> can = muteLanes(s);
	CHECK(can.size() == 5 && s.lanes[can[0]].name == "d" && s.lanes[can[1]].name == "n" && s.lanes[can[2]].name == "g"
		&& s.lanes[can[3]].name == "t" && s.lanes[can[4]].name == "gi");
	CHECK(!laneCanMute(lane(s, "f")) && laneCanMute(lane(s, "d")));
	bool silent[OUTPUTS];
	laneSilence(s, 0, 0, silent);
	for (int j = 0; j < OUTPUTS; ++j)
		CHECK(!silent[j]);
	// Mute of the drum (its first output is 1 = bit 0): its two outputs.
	laneSilence(s, 1, 0, silent);
	CHECK(silent[0] && silent[1] && !silent[2] && !silent[3] && !silent[4] && !silent[5] && !silent[6] && !silent[7]);
	// Solo of the note (output 3 = bit 2): each other lane with events is silent. The cv lane is not.
	laneSilence(s, 0, 4, silent);
	CHECK(silent[0] && silent[1] && !silent[2] && !silent[3] && silent[4] && !silent[5] && silent[6] && silent[7]);
	// Two solos.
	laneSilence(s, 0, 4 | 1, silent);
	CHECK(!silent[0] && !silent[2] && silent[4] && silent[6]);
	// A mute is stronger than a solo.
	laneSilence(s, 4, 4, silent);
	CHECK(silent[2] && silent[3] && silent[0]);
	// A bit that is not the first output of a lane with events does nothing.
	laneSilence(s, 32 | 2, 32 | 8, silent);
	for (int j = 0; j < OUTPUTS; ++j)
		CHECK(!silent[j]);

	// The player with a mute: no trigger, no gate. The level and the pitch stay.
	Rig mute(song);
	laneSilence(mute.s, 1 | 4 | 16 | 128, 0, mute.player.silent);
	mute.run(1);
	CHECK(mute.player.out[0][0] == 0.f && closeTo(mute.player.out[1][0], 10.0));       // drum: no trigger
	CHECK(mute.player.out[3][0] == 0.f && closeTo(mute.player.out[2][0], -1.0));       // note: no gate
	CHECK(mute.player.out[4][0] == 0.f);                                               // gate lane: low
	CHECK(closeTo(mute.player.out[7][0], 10.0));                                       // inverted gate: as a lane with no events
	CHECK(closeTo(mute.player.out[6][0], 10.0));                                       // the trigger lane has no mute
	mute.run(24000);
	CHECK(closeTo(mute.player.out[5][0], 2.0, 1e-2));                                  // the cv lane continues
	// The mute goes off in the note: the gate is high at once.
	laneSilence(mute.s, 0, 0, mute.player.silent);
	mute.run(1);
	CHECK(closeTo(mute.player.out[3][0], 10.0) && closeTo(mute.player.out[4][0], 10.0) && mute.player.out[7][0] == 0.f);
	CHECK(mute.player.out[0][0] == 0.f);                                               // no late trigger
}

static void testReport() {
	Score s = compile(exampleText());
	CHECK(s.ok());
	CHECK(warnings(s) == 0);
	CHECK(firstError(s).empty());
	CHECK(s.bars() == 88 && s.form.size() == 8);
	std::string report = Report::check(s);
	CHECK(has(report, "SCORE  Night Drive"));
	CHECK(has(report, "88 bars, 3:40"));
	CHECK(has(report, "out 2  kick      level"));
	CHECK(has(report, "29-44    chorus#1      16 bars  3     7: kick snare hat bass bell pad lead"));
	CHECK(has(report, "Most voices: chorus#1 (7). The section before it has 4."));
	CHECK(has(report, "early:       snare pattern (the last 1 bar); bass off (the last 2 beats); pad off (the last 2 beats)"));
	CHECK(has(report, "late:        lead off (the first 2 beats)"));
	CHECK(has(report, "hard cut: each change is on the line: voices +kick +bass; slot 1>2"));
	CHECK(has(report, "blip hit"));
	CHECK(has(report, "[away from a section change]"));
	CHECK(has(report, "2 events, 1 away from a section change."));
	CHECK(has(report, "LINE kick + bass"));
	CHECK(has(report, "verse#1     0 of 80 starts"));
	CHECK(has(report, "COUNTER bell + pluck"));
	CHECK(!has(report, "changes nothing"));
	CHECK(has(report, "[near a section change]"));

	// A line that changes nothing gets a warning, and it is not an event in the report.
	// (The lead is in the play list of b, so `on` there changes nothing. The kick does not play in a.)
	{
		const std::string head = "gate lead out 1\ndrum kick out 2\ntrig blip out 4\nsection a 4 bars\nsection b 4 bars play lead kick\nkick = | x . . . |\n";
		std::string idle = Report::check(compile(head + "lead b bar 1 beat 1..2 = on\nkick a bar -1 beat 3..4 = off\n"));
		CHECK(has(idle, "WARN  line 7: this line changes nothing"));
		CHECK(has(idle, "WARN  line 8: this line changes nothing"));
		CHECK(has(idle, "hard cut"));
		CHECK(!has(idle, "late:"));
		// The same lines with an effect: no warning, and the report shows them.
		std::string live = Report::check(compile(head + "lead b bar 1 beat 1..2 = off\nkick a bar -1 beat 3..4 = | x x |\n"));
		CHECK(!has(live, "changes nothing"));
		CHECK(has(live, "late:        lead off (the first 2 beats)"));
		CHECK(has(live, "early:       kick pattern (the last 2 beats)"));
		// An event that is half a beat before a section change is near it, as in the BOUNDARIES block.
		std::string close = Report::check(compile(head + "blip a bar -1 beat 4.5\nblip b bar 3 beat 2\n"));
		CHECK(has(close, "bar 4 beat 4.5    a bar 4 beat 4.5  [near a section change]"));
		CHECK(has(close, "b bar 3 beat 2  [away from a section change]"));
		CHECK(has(close, "2 events, 1 away from a section change."));
	}

	// One beat is a range from a beat to the same beat. One beat number is a moment, and `off` there is an error with the correct form.
	{
		const std::string head = "drum kick out 1\nsection a 2 bars play kick\nkick = | x x x x |\n";
		Score oneBeat = compile(head + "kick a bar 2 beat 3..3 = off\n");
		CHECK(firstError(oneBeat).empty());
		CHECK(oneBeat.lanes[0].hits.size() == 7);
		CHECK(has(firstError(compile(head + "kick a bar 2 beat 3 = off\n")), "for one beat: bar 4 beat 3..3"));
	}

	// A section that plays again is in the LINE block only if its numbers are different.
	{
		const std::string head = "drum kick out 1\nnote bass out 3\nsection a 2 bars play kick bass\nform a a a\nkick = | x . x . |\nbass = | . 1 . 1 |\nline kick bass\n";
		std::string same = Report::check(compile(head));
		same = same.substr(same.find("LINE kick + bass"));
		CHECK(has(same, "a#1         0 of 4 starts"));
		CHECK(!has(same, "a#2  ") && !has(same, "a#3  "));
		std::string other = Report::check(compile(head + "bass a#3 bar 1 = | 1 . . . |\n"));
		other = other.substr(other.find("LINE kick + bass"));
		CHECK(has(other, "a#1         0 of 4 starts"));
		CHECK(!has(other, "a#2  "));
		CHECK(has(other, "a#3         1 of 3 starts: beat 1 (1 time)"));
	}
	CHECK(has(report, "parallel fifths or octaves: 0"));

	// Two lanes that start together.
	Score clash = compile("section a 2 bars play kick bass\ndrum kick out 1\nnote bass out 3\nkick = | x . x . |\nbass = | 1 1 . 1 |\nline kick bass\n");
	std::string clashReport = Report::check(clash);
	CHECK(has(clashReport, "a           2 of 6 starts: beat 1 (2 times)"));

	// Parallel octaves: two lanes one octave apart that move together.
	Score parallel = compile("section a 1 bar\nnote hi out 1 octave 4\nnote lo out 3 octave 3\nhi a = | 1 2 3 4 |\nlo a = | 1 2 3 4 |\ncounter hi lo\n");
	std::string parallelReport = Report::check(parallel);
	CHECK(has(parallelReport, "contrary 0, oblique (one holds) 0, similar 0, parallel 3"));
	CHECK(has(parallelReport, "parallel fifths or octaves: 3 (bar 1 beat 2, bar 1 beat 3, bar 1 beat 4)"));
	// Contrary motion.
	Score contrary = compile("section a 1 bar\nnote hi out 1 octave 4\nnote lo out 3 octave 3\nhi a = | 5 4 3 2 |\nlo a = | 1 2 3 4 |\ncounter hi lo\n");
	CHECK(has(Report::check(contrary), "contrary 3, oblique (one holds) 0, similar 0, parallel 0"));

	// A score with an error: the report shows the error and stops.
	Score bad = compile("section a 1 bar\ndrum d out 1\nd a = | q |\n");
	std::string badReport = Report::check(bad);
	CHECK(has(badReport, "ERROR line 3: cannot read the step \"q\""));
	CHECK(has(badReport, "The module does not load it"));
	CHECK(!has(badReport, "FORM"));

	// The bars report: equal bars are one line.
	std::string bars = Report::bars(s, 9, 12);
	CHECK(has(bars, "bar 9  (verse#1 bar 1)"));
	CHECK(has(bars, "kick      100 . . . . . 70 . . . 100 . . . . ."));
	CHECK(has(bars, "bass      . D2 . D2 . A1 . . . F2 . . . . D3 ."));
	CHECK(has(bars, "hat       90 30 70 20"));
	CHECK(has(bars, "bars 10-12  same as bar 9"));
	std::string build = Report::bars(s, 27, 28);
	CHECK(has(build, "filter    2.88 V > 4.95 V"));
	CHECK(has(build, "pad       on from beat 1 to 3"));
	CHECK(has(Report::bars(s, 29, 29), "bell      F5 - D5 - C5 - D5 - F5 - E5 - F5 - A5 -"));
}

// The picture: one page with the data of the song in it.
static void testView() {
	Score s = compile(exampleText());
	std::string page = Report::view(s);
	CHECK(has(page, "<!DOCTYPE html>") && has(page, "<title>Night Drive - score</title>"));
	CHECK(!has(page, "@@"));
	CHECK(has(page, "\"title\":\"Night Drive\"") && has(page, "\"bar\":4,\"length\":352,"));
	CHECK(has(page, "{\"name\":\"verse#1\",\"section\":1,\"a\":32,\"b\":96,\"slot\":2,"));
	CHECK(has(page, "{\"name\":\"kick\",\"kind\":\"drum\",\"hits\":[[32,100],"));
	CHECK(has(page, "\"kind\":\"cv\"") && has(page, "\"kind\":\"ref\""));
	// The one-time events are the same as in the text report.
	std::string report = Report::check(s);
	CHECK(has(report, "2 events, 1 away from a section change."));
	size_t events = page.find("\"events\":[");
	CHECK(events != std::string::npos);
	std::string list = page.substr(events, page.find("]}", events) - events);
	int count = 0;
	for (size_t pos = list.find("\"line\":"); pos != std::string::npos; pos = list.find("\"line\":", pos + 1))
		count++;
	CHECK(count == 2);
	CHECK(has(list, "\"near\":true") && has(list, "\"near\":false"));
	// The text report is in the page also.
	CHECK(has(page, "ONE-TIME EVENTS"));

	// Text from the score cannot end the script element or start a tag.
	Score sharp = compile("title A</script><b>&\"x\"\nsection a 2 bars\ncv c out 1\nc a = ramp 0 5\n");
	CHECK(sharp.ok());
	std::string safe = Report::view(sharp);
	CHECK(has(safe, "<title>A&lt;/script&gt;&lt;b&gt;&amp;\"x\" - score</title>"));
	CHECK(has(safe, "\"title\":\"A\\u003c/script\\u003e\\u003cb\\u003e\\u0026\\\"x\\\"\""));
	CHECK(!has(safe, "A</script>"));
	// The range of a cv lane is the range that plays.
	CHECK(has(safe, "\"cv\":[[0,0],") && has(safe, "\"min\":0,\"max\":5}"));

	// A score with errors has no picture.
	CHECK(Report::view(compile("section a 2 bars\nkick a = 100\n")).empty());
}

// ----- themes, chords, counter-melodies -----

// The notes of the lane "lead" (octave 4, full length) for one line of a score in C major.
static std::vector<Note> themeNotes(const char* line, const char* more = "") {
	std::string text = std::string("key C major\nnote lead out 1 octave 4 len 100%\ntheme m = /2 1 2 3 . 5 - . .\nsection a 1 bar play lead\n")
		+ more + "lead = " + line + "\n";
	Score s = compile(text);
	if (!s.ok()) {
		std::printf("FAIL: %s -> %s\n", line, firstError(s).c_str());
		failures++;
		return std::vector<Note>();
	}
	return lane(s, "lead").notes;
}

// "0:60 0.5:62": the start and the pitch of each note.
static std::string brief(const std::vector<Note>& notes) {
	std::string out;
	for (size_t i = 0; i < notes.size(); ++i) {
		out += (i ? " " : "") + number(notes[i].on) + ":";
		for (size_t c = 0; c < notes[i].midi.size(); ++c)
			out += (c ? "+" : "") + std::to_string(notes[i].midi[c]);
	}
	return out;
}

static void testThemes() {
	// A written theme: four notes in four beats, and the last one is tied.
	Score s = compile("key C major\nnote lead out 1 octave 4 len 100%\ntheme m = /2 1 2 3 . 5 - . .\nsection a 2 bars play lead\nlead = m\n");
	CHECK(s.ok() && s.themes.size() == 1);
	CHECK(s.themes[0].name == "m" && s.themes[0].source == "written");
	CHECK(closeTo(s.themes[0].phrase.length, 4.0) && closeTo(s.themes[0].phrase.grid, 0.5) && s.themes[0].phrase.notes.size() == 4);
	CHECK(brief(lane(s, "lead").notes) == "0:60 0.5:62 1:64 2:67 4:60 4.5:62 5:64 6:67");
	CHECK(closeTo(lane(s, "lead").notes[3].off, 3.0) && closeTo(lane(s, "lead").notes[0].off, 0.5));
	CHECK(s.themeUses.size() == 1 && s.themeUses[0].notes == 8 && s.themeUses[0].sameStarts == 8 && s.themeUses[0].sameNotes == 8);

	// A theme in bars. The gate length of the lane makes each note shorter.
	Score bars = compile("key A dorian\nnote lead out 1 octave 3 len 50%\ntheme m = | 1 . 3 5 | 4 - 2 . |\nsection a 2 bars play lead\nlead = m\n");
	CHECK(bars.ok() && closeTo(bars.themes[0].phrase.length, 8.0));
	CHECK(brief(lane(bars, "lead").notes) == "0:57 2:60 3:64 4:62 6:59");
	CHECK(closeTo(lane(bars, "lead").notes[3].off, 5.0));

	// Each word changes the theme in one way.
	CHECK(brief(themeNotes("m up 2")) == "0:64 0.5:65 1:67 2:71");
	CHECK(brief(themeNotes("m down 1")) == "0:59 0.5:60 1:62 2:65");
	CHECK(brief(themeNotes("m octave -1")) == "0:48 0.5:50 1:52 2:55");
	CHECK(brief(themeNotes("m invert")) == "0:60 0.5:59 1:57 2:53");
	CHECK(brief(themeNotes("m reverse")) == "1:67 2.5:64 3:62 3.5:60");
	CHECK(brief(themeNotes("m shift 1")) == "0.5:60 1:62 1.5:64 2.5:67");
	CHECK(brief(themeNotes("m shift -1")) == "0:62 0.5:64 1.5:67 3.5:60");
	CHECK(brief(themeNotes("m slow 2")) == "0:60 1:62 2:64");
	CHECK(brief(themeNotes("m fast 2")) == "0:60 0.25:62 0.5:64 1:67 2:60 2.25:62 2.5:64 3:67");
	CHECK(brief(themeNotes("m head 1")) == "0:60 0.5:62 1:60 1.5:62 2:60 2.5:62 3:60 3.5:62");
	CHECK(brief(themeNotes("m head 1 loop 2")) == "0:60 0.5:62 2:60 2.5:62");
	CHECK(brief(themeNotes("m head 2 beats loop 1 bar")) == "0:60 0.5:62 1:64");
	CHECK(brief(themeNotes("m tail 2")) == "0:67 2:67");
	CHECK(brief(themeNotes("m thin 50")) == "0:60 2:67");
	CHECK(brief(themeNotes("m end 1")) == "0:60 0.5:62 1:64 2:72");
	CHECK(brief(themeNotes("m delay 1")) == "1:60 1.5:62 2:64 3:67");
	CHECK(brief(themeNotes("m delay 2 beats up 7")) == "2:72 2.5:74 3:76");
	// The words go from left to right.
	CHECK(brief(themeNotes("m invert up 7")) == "0:72 0.5:71 1:69 2:65");
	// vary: one note moves one scale step, and the first note stays. The same seed gives the same notes.
	std::vector<Note> plain = themeNotes("m");
	std::vector<Note> varied = themeNotes("m vary 1 seed 4");
	CHECK(varied.size() == 4 && varied[0].midi == plain[0].midi);
	int changed = 0;
	for (size_t i = 0; i < varied.size() && i < plain.size(); ++i) {
		int move = std::abs(varied[i].midi[0] - plain[i].midi[0]);
		changed += move ? 1 : 0;
		CHECK(move <= 2);
	}
	CHECK(changed == 1);
	CHECK(brief(varied) == brief(themeNotes("m vary 1 seed 4")));
	CHECK(brief(themeNotes("m vary 3 seed 4")) != brief(plain));

	// With chords: follow moves the theme to the chord, roots keeps only the rhythm, fit moves strong notes to the chord.
	CHECK(brief(themeNotes("m follow", "chords song = | 4 |\n")) == "0:65 0.5:67 1:69 2:72");
	CHECK(brief(themeNotes("m follow", "chords song = | 6 |\n")) == "0:57 0.5:59 1:60 2:64");
	CHECK(brief(themeNotes("m roots", "chords song = | 4 |\n")) == "0:65 0.5:65 1:65 2:65");
	CHECK(brief(themeNotes("m fit", "chords song = | 4 |\n")) == "0:60 0.5:62 1:65 2:65");
	// With no chords, these words change nothing, and roots gives the root note of the key.
	CHECK(brief(themeNotes("m follow fit")) == brief(plain));
	CHECK(brief(themeNotes("m roots")) == "0:60 0.5:60 1:60 2:60");

	// A later line covers a form of the theme, the same as it covers a pattern.
	Score layered = compile("key C major\nnote lead out 1 octave 4 len 100%\ntheme m = /2 1 2 3 . 5 - . .\nsection a 2 bars play lead\n"
		"lead = m\nlead a bar 2 = m up 2\nlead a bar 1 beat 2..2 = off\n");
	CHECK(layered.ok());
	CHECK(brief(lane(layered, "lead").notes) == "0:60 0.5:62 2:67 4:64 4.5:65 5:67 6:71");
	CHECK(layered.themeUses.size() == 2);
	// The report counts only the part of a line that plays: bar 1 of the plain theme without the note that is off.
	// The lines with a place come first in the list.
	CHECK(layered.themeUses[1].notes == 3 && closeTo(layered.themeUses[1].a, 0.0) && closeTo(layered.themeUses[1].b, 4.0));
	CHECK(layered.themeUses[0].notes == 4 && closeTo(layered.themeUses[0].a, 4.0));
	// A line that a later line replaces fully is not in the report.
	Score replaced = compile("key C major\nnote lead out 1 octave 4\ntheme m = /2 1 2 3 . 5 - . .\nsection a 2 bars play lead\nsection b 2 bars play lead\n"
		"lead = m\nlead b = m invert\n");
	CHECK(replaced.ok() && replaced.themeUses.size() == 2);
	CHECK(replaced.themeUses[1].form == "m" && closeTo(replaced.themeUses[1].b, 8.0) && replaced.themeUses[0].form == "m invert");

	// A Hosking theme has the notes of the Hosking engine for the same numbers.
	Score h = compile("key D dorian\nnote lead out 1 octave 3\ntheme m = hosking seed 4242 steps 16 dens 12 diff 8 ar 4 disp 10\nsection a 1 bar play lead\nlead = m\n");
	CHECK(h.ok());
	hosking::GlobalSettings global;
	global.root = 2;
	global.scaleIndex = 1;
	hosking::TrackSettings track;
	track.seed = 4242;
	track.steps = 16;
	track.density = 0.6;
	track.difference = 0.4;
	track.ar = 0.2;
	track.dispersion = 0.5;
	hosking::Sequence sequence = hosking::generateSequence(global, track, 0);
	std::string expected;
	for (int k = 0; k < 16; ++k)
		if (sequence[k].gate)
			expected += (expected.empty() ? "" : " ") + number(k * 0.25) + ":" + std::to_string(hosking::midiNoteForDegree(global, sequence[k].degree));
	CHECK(!expected.empty() && brief(lane(h, "lead").notes) == expected);

	// A generated theme has the notes of the generator for the same seed, in each key.
	Score g = compile("key E dorian\nnote lead out 1 octave 3\ntheme m = gen seed 241778283 bars 2\nsection a 2 bars play lead\nlead = m\n");
	CHECK(g.ok() && g.messages.empty());
	const GeneratedTheme made = generateTheme(241778283, 2);
	CHECK(made.ok && lane(g, "lead").notes.size() == made.phrase.notes.size());
	Score written = compile("key E dorian\nnote lead out 1 octave 3\ntheme m = " + phraseText(made.phrase, g.scaleOf()) + "\nsection a 2 bars play lead\nlead = m\n");
	CHECK(written.ok() && brief(lane(written, "lead").notes) == brief(lane(g, "lead").notes));
	CHECK(g.themes.size() == 1 && g.themes[0].source == "gen seed 241778283 bars 2, form " + made.form + ", ending " + made.ending);
	Score g1 = compile("key C major\nnote lead out 1\ntheme m = gen seed 9 bars 1\nsection a 1 bar play lead\nlead = m\n");
	CHECK(g1.ok() && closeTo(g1.themes[0].phrase.length, 4.0));
	Score gDefault = compile("key C major\nnote lead out 1\ntheme m = gen\nsection a 2 bars play lead\nlead = m\n");
	CHECK(gDefault.ok() && closeTo(gDefault.themes[0].phrase.length, 8.0));
	// A scale with a different number of notes, or a bar that is not 4 beats: a warning.
	Score gPenta = compile("key C minor pentatonic\nnote lead out 1\ntheme m = gen seed 3\nsection a 2 bars play lead\nlead = m\n");
	CHECK(gPenta.ok() && gPenta.messages.size() == 1 && has(gPenta.messages[0].text, "scale of seven notes"));
	Score gThree = compile("key C major\nmeter 3/4\nnote lead out 1\ntheme m = gen seed 3\nsection a 2 bars play lead\nlead = m\n");
	CHECK(gThree.ok() && gThree.messages.size() == 1 && has(gThree.messages[0].text, "bars of 4 beats"));

	// Errors.
	const char* base = "key C major\nnote lead out 1\nsection a 1 bar play lead\n";
	CHECK(has(firstError(compile(std::string(base) + "theme m = 1 2 3\n")), "a theme needs its length"));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 1+3 2\n")), "a theme is one melody"));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 . . .\n")), "has no notes"));
	CHECK(has(firstError(compile(std::string(base) + "theme lead = /4 1 2\n")), "already in use"));
	CHECK(has(firstError(compile(std::string(base) + "theme a3 = /4 1 2\n")), "cannot be a theme name"));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 1 2\nlead = m sideways\n")), "cannot read \"sideways\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 1 2\nlead = m up 0\n")), "cannot read \"up 0\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = hosking seed 5 steps 99\n")), "cannot read \"steps 99\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = gen seed 5 bars 3\n")), "cannot read \"bars 3\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = gen seed -1\n")), "cannot read \"seed -1\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = gen seed\n")), "cannot read \"seed\""));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 1 2\ndrum kick out 3\nkick a = m\n")), "play on a note lane"));
	CHECK(has(firstError(compile(std::string(base) + "theme m = /4 1 2\nlead a bar 1 beat 2 = m\n")), "needs a span"));
	// A form with no notes is a warning, not an error.
	Score empty = compile(std::string(base) + "theme m = /1 . . 1 .\nlead = m head 1\n");
	CHECK(empty.ok() && warnings(empty) == 1 && lane(empty, "lead").notes.empty());

	// The report.
	std::string report = Report::check(s);
	CHECK(has(report, "THEME m  (1 bar, 4 notes, written)"));
	CHECK(has(report, "notes: /2 1 2 3 . 5 - . ."));
	CHECK(has(report, "Largest move: 2 scale steps."));
	CHECK(has(report, "Last note: 5 (a note of the root chord: stable)"));
	CHECK(has(report, "8 notes, start 100%, same 100%"));
	CHECK(has(report, "Each section has a form of a theme."));
}

static void testChords() {
	const char* base = "key C major\nnote pad out 1 octave 3 len 100%\nnote bass out 3 octave 1 len 100%\nnote keys out 5 octave 4 len 50%\nsection a 2 bars play pad bass keys\n";
	Score s = compile(std::string(base) + "chords song = | 1 | 4 5 |\npad = chords\nbass = roots\nkeys = chords | x . x - |\n");
	CHECK(s.ok() && s.chords.size() == 3);
	CHECK(s.chords[0].name == "C" && s.chords[1].name == "F" && s.chords[2].name == "G");
	CHECK(closeTo(s.chords[0].a, 0.0) && closeTo(s.chords[0].b, 4.0) && closeTo(s.chords[1].b, 6.0) && closeTo(s.chords[2].b, 8.0));
	CHECK(s.chords[1].root == 3 && s.chordAt(5.0) == &s.chords[1] && s.chordAt(8.0) == NULL);
	// A chord from one number has all its notes in the octave above the root note of the key.
	CHECK(brief(lane(s, "pad").notes) == "0:48+52+55 4:48+53+57 6:50+55+59");
	CHECK(closeTo(lane(s, "pad").notes[0].off, 4.0) && lane(s, "pad").channels == 3);
	// The roots stay near the root note of the key: G goes below it.
	CHECK(brief(lane(s, "bass").notes) == "0:24 4:29 6:19");
	// A rhythm: x starts the chord of that moment, - holds it.
	CHECK(brief(lane(s, "keys").notes) == "0:60+64+67 2:60+64+67 4:60+65+69 6:62+67+71");
	CHECK(closeTo(lane(s, "keys").notes[0].off, 0.5) && closeTo(lane(s, "keys").notes[1].off, 3.5));

	// Written chords keep their notes. A step with . or - continues the chord.
	Score w = compile(std::string(base) + "chords a = | 1+3+5+7 . 2+4+6 . | 5+7+2'+4' - 1+5 - |\npad = chords\n");
	CHECK(w.ok() && w.chords.size() == 4);
	CHECK(w.chords[0].name == "Cmaj7" && w.chords[1].name == "Dm" && w.chords[2].name == "G7" && w.chords[3].name == "C5");
	CHECK(closeTo(w.chords[0].b, 2.0) && closeTo(w.chords[2].a, 4.0) && closeTo(w.chords[2].b, 6.0));
	CHECK(brief(lane(w, "pad").notes) == "0:48+52+55+59 2:50+53+57 4:55+59+62+65 6:48+55");
	// A later chords line covers an earlier one.
	Score over = compile(std::string(base) + "chords song = | 1 |\nchords a bar 2 = | 6 |\n");
	CHECK(over.ok() && over.chords.size() == 2 && over.chords[0].name == "C" && closeTo(over.chords[0].b, 4.0) && over.chords[1].name == "Am");

	// Generated chords: the same seed gives the same chords, and the first chord is the chord on the root.
	const char* dorian = "key A dorian\nnote pad out 1\nsection a 4 bars play pad\npad = chords\n";
	Score g = compile(std::string(dorian) + "chords song = gen seed 1 count 4\n");
	CHECK(g.ok() && g.chords.size() == 4);
	CHECK(g.chords[0].name == "Am" && g.chords[1].name == "D" && g.chords[2].name == "G" && g.chords[3].name == "C");
	Score g2 = compile(std::string(dorian) + "chords song = gen seed 1 count 4\n");
	Score g3 = compile(std::string(dorian) + "chords song = gen seed 2 count 4\n");
	CHECK(brief(lane(g, "pad").notes) == brief(lane(g2, "pad").notes) && brief(lane(g, "pad").notes) != brief(lane(g3, "pad").notes));
	Score two = compile(std::string(dorian) + "chords song = gen seed 1 count 2 bars 2 start 4\n");
	CHECK(two.ok() && two.chords.size() == 2 && two.chords[0].name == "D" && closeTo(two.chords[0].b, 8.0));
	// No chord comes two times in a row, and the last chord is not the first chord.
	for (int seed = 1; seed <= 40; ++seed) {
		Scale scale;
		scale.root = 9;
		scale.index = seed % 7;
		std::vector<int> roots = generateChords(scale, seed, 4, 0);
		CHECK(roots.size() == 4 && roots[0] == 0 && roots[3] != 0);
		for (size_t i = 1; i < roots.size(); ++i)
			CHECK(roots[i] != roots[i - 1]);
	}

	// Errors.
	CHECK(has(firstError(compile(std::string(base) + "pad = chords\n")), "the score has no chords"));
	CHECK(has(firstError(compile(std::string(base) + "chords = | 1 |\n")), "needs a place"));
	CHECK(has(firstError(compile(std::string(base) + "chords song = | 8 |\n")), "from 1 to 7"));
	CHECK(has(firstError(compile(std::string(base) + "chords song = | H |\n")), "cannot read the chord"));
	CHECK(has(firstError(compile(std::string(base) + "chords song = gen seed 1 loud 3\n")), "cannot read \"loud 3\""));
	CHECK(has(firstError(compile(std::string(base) + "chords song = | 1 |\npad = chords x . x .\n")), "you can give a rhythm"));
	const char* penta = "key C minor pentatonic\nnote pad out 1\nsection a 1 bar play pad\n";
	CHECK(has(firstError(compile(std::string(penta) + "chords song = | 1 |\n")), "needs a scale with seven notes"));
	CHECK(has(firstError(compile(std::string(penta) + "chords song = gen seed 1\n")), "need a scale with seven notes"));
	CHECK(compile(std::string(penta) + "chords song = | 1+2+4 |\npad = chords\n").ok());

	// The report and the picture.
	std::string report = Report::check(s);
	CHECK(has(report, "CHORDS"));
	CHECK(has(report, "bars 1-2     a           C | F G"));
	CHECK(has(report, "pad       3 of 3 notes that start on a beat are notes of the chord (100%)"));
	CHECK(has(Report::view(s), "\"chords\":[{\"a\":0,\"b\":4,\"name\":\"C\"},"));
}

// The theme generator: each theme obeys the rules that make it a theme and not a random row of steps.
// ----- MIDI files -----

struct ReadTrack {
	std::string name;
	std::vector<long> onTick;
	std::vector<int> onPitch;
	std::vector<int> onVelocity;
	std::vector<int> onChannel;
	std::vector<long> offTick;
	std::vector<std::string> markers;
	long tempo = 0;
	std::vector<long> tempos;     // each tempo event
	std::vector<long> tempoTick;
	int meterN = 0;
	int meterPower = 0;
	long end = -1;
	bool good = true;
};

struct ReadMidi {
	int format = -1;
	int ppq = 0;
	std::vector<ReadTrack> tracks;
	bool good = false;
};

static unsigned long readBig(const std::string& b, size_t at, int n) {
	unsigned long v = 0;
	for (int i = 0; i < n; ++i)
		v = (v << 8) | (unsigned char) b[at + i];
	return v;
}

static ReadMidi readMidi(const std::string& b) {
	ReadMidi m;
	if (b.size() < 14 || b.substr(0, 4) != "MThd" || readBig(b, 4, 4) != 6)
		return m;
	m.format = (int) readBig(b, 8, 2);
	const int count = (int) readBig(b, 10, 2);
	m.ppq = (int) readBig(b, 12, 2);
	size_t at = 14;
	for (int t = 0; t < count; ++t) {
		if (at + 8 > b.size() || b.substr(at, 4) != "MTrk")
			return m;
		const size_t stop = at + 8 + readBig(b, at + 4, 4);
		if (stop > b.size())
			return m;
		at += 8;
		ReadTrack track;
		long tick = 0;
		while (at < stop) {
			unsigned long delta = 0;
			while (true) {
				const unsigned char c = (unsigned char) b[at++];
				delta = (delta << 7) | (c & 0x7f);
				if (!(c & 0x80))
					break;
			}
			tick += (long) delta;
			const unsigned char status = (unsigned char) b[at++];
			if (status == 0xff) {
				const int type = (unsigned char) b[at++];
				const size_t len = (unsigned char) b[at++];  // the test files have short meta events
				const std::string data = b.substr(at, len);
				at += len;
				if (type == 0x03)
					track.name = data;
				else if (type == 0x06)
					track.markers.push_back(data);
				else if (type == 0x51) {
					track.tempo = (long) readBig(data, 0, 3);
					track.tempos.push_back(track.tempo);
					track.tempoTick.push_back(tick);
				}
				else if (type == 0x58) {
					track.meterN = (unsigned char) data[0];
					track.meterPower = (unsigned char) data[1];
				}
				else if (type == 0x2f)
					track.end = tick;
			}
			else if ((status & 0xf0) == 0x90) {
				track.onTick.push_back(tick);
				track.onPitch.push_back((unsigned char) b[at]);
				track.onVelocity.push_back((unsigned char) b[at + 1]);
				track.onChannel.push_back(status & 0x0f);
				at += 2;
			}
			else if ((status & 0xf0) == 0x80) {
				track.offTick.push_back(tick);
				at += 2;
			}
			else {
				track.good = false;
				break;
			}
		}
		track.good = track.good && at == stop && track.end >= 0 && track.onTick.size() == track.offTick.size();
		at = stop;
		m.tracks.push_back(track);
	}
	m.good = at == b.size();
	return m;
}

static const MidiFile* midiNamed(const std::vector<MidiFile>& files, const char* name) {
	for (size_t i = 0; i < files.size(); ++i)
		if (files[i].name == name)
			return &files[i];
	return NULL;
}

static void testMidi() {
	Score s = compile("title Midi Test\ntempo 100\nkey C major\n"
		"drum kick out 1\ndrum snare out 3 shift 10\ndrum zap out 5\nnote lead out 7 octave 4 len 50%\nnote pad out 9\ngate open out 11\ntrig blip out 12\ncv filter out 13\n"
		"section a 2 bars play kick snare zap lead pad open\nsection b 1 bar play kick lead\nform a b\n"
		"kick = | 100 . . . 80 . . . 100 . . . 80 . . . |\nsnare = | . . . . 90 . . . . . . . 90 . . . |\nzap = | . . . . . . . 64 |\n"
		"lead = | 1 . 3 - 5 . . . |\npad = | 1+3+5 |\nblip b bar 1 beat 3\nfilter a = ramp 0 5\n");
	CHECK(s.ok());
	const std::vector<MidiFile> files = midiFiles(s, "My Song");
	// One file with all lanes, one for each of the 7 lanes with notes (the cv lane has none), one with all drums.
	CHECK(files.size() == 9);
	CHECK(midiNamed(files, "My Song.mid") && midiNamed(files, "My Song - lead.mid") && midiNamed(files, "My Song - all drums.mid"));
	CHECK(!midiNamed(files, "My Song - filter.mid"));

	const ReadMidi all = readMidi(files[0].bytes);
	CHECK(all.good && all.format == 1 && all.ppq == 480 && all.tracks.size() == 8);
	for (size_t t = 0; t < all.tracks.size(); ++t)
		CHECK(all.tracks[t].good && all.tracks[t].end == 3 * 4 * 480);
	// The first track: the title, the tempo, the meter and the sections.
	const ReadTrack& head = all.tracks[0];
	CHECK(head.name == "Midi Test" && head.tempo == 600000 && head.meterN == 4 && head.meterPower == 2);
	CHECK(head.markers.size() == 2 && head.markers[0] == "a" && head.markers[1] == "b" && head.onTick.empty());
	// The kick: 4 hits in each bar, note 36, on the drum channel, with its velocities.
	const ReadTrack& kick = all.tracks[1];
	CHECK(kick.name == "kick" && kick.onTick.size() == 12 && kick.onPitch[0] == 36 && kick.onChannel[0] == 9);
	CHECK(kick.onVelocity[0] == 100 && kick.onVelocity[1] == 80 && kick.onTick[1] == 480 && kick.offTick[0] == 120);
	// The snare is 10 ms late: at 100 BPM that is 8 ticks.
	const ReadTrack& snare = all.tracks[2];
	CHECK(snare.name == "snare" && snare.onPitch[0] == 38 && snare.onTick[0] == 480 + 8);
	// A drum with a name that gives no drum gets a free note.
	CHECK(all.tracks[3].name == "zap" && all.tracks[3].onPitch[0] == 60 && all.tracks[3].onChannel[0] == 9);
	// The lead: C4, then E4 with a tie, then G4. The gate length is in the note length.
	const ReadTrack& lead = all.tracks[4];
	CHECK(lead.name == "lead" && lead.onTick.size() == 9 && lead.onChannel[0] == 0);
	CHECK(lead.onPitch[0] == 60 && lead.onPitch[1] == 64 && lead.onPitch[2] == 67);
	CHECK(lead.onTick[1] == 480 && lead.offTick[0] == 120 && lead.offTick[1] == 480 + 240 + 120);
	// The pad: a chord of three notes in each of its two bars, on its own channel.
	const ReadTrack& pad = all.tracks[5];
	CHECK(pad.name == "pad" && pad.onTick.size() == 6 && pad.onChannel[0] == 1 && pad.onPitch[0] == 48 && pad.onPitch[2] == 55);
	// The gate lane: one long note for the section. The trig lane: one short note.
	CHECK(all.tracks[6].name == "open" && all.tracks[6].onTick.size() == 1 && all.tracks[6].offTick[0] == 2 * 4 * 480);
	CHECK(all.tracks[7].name == "blip" && all.tracks[7].onTick.size() == 1 && all.tracks[7].onTick[0] == (8 + 2) * 480);
	CHECK(all.tracks[6].onPitch[0] != all.tracks[7].onPitch[0] && all.tracks[6].onPitch[0] != 60);

	// The file of one lane has the same notes as its track in the full file.
	const ReadMidi one = readMidi(midiNamed(files, "My Song - lead.mid")->bytes);
	CHECK(one.good && one.tracks.size() == 2 && one.tracks[1].onTick == lead.onTick && one.tracks[1].onPitch == lead.onPitch);
	CHECK(one.tracks[0].tempo == 600000);
	// The drum file has all drum lanes in one track.
	const ReadMidi kit = readMidi(midiNamed(files, "My Song - all drums.mid")->bytes);
	CHECK(kit.good && kit.tracks.size() == 2 && kit.tracks[1].onTick.size() == 12 + 4 + 2);
	for (size_t i = 1; i < kit.tracks[1].onTick.size(); ++i)
		CHECK(kit.tracks[1].onTick[i] >= kit.tracks[1].onTick[i - 1]);

	// 6/8: a beat is an eighth note, so a bar is 6 * 240 ticks.
	Score six = compile("tempo 120\nmeter 6/8\ndrum kick out 1\nsection a 2 bars play kick\nkick = | x . . x . . |\n");
	CHECK(six.ok());
	const ReadMidi sixRead = readMidi(midiFiles(six, "six")[0].bytes);
	CHECK(sixRead.good && sixRead.tracks[0].meterN == 6 && sixRead.tracks[0].meterPower == 3);
	CHECK(sixRead.tracks[1].end == 2 * 6 * 240 && sixRead.tracks[1].onTick[1] == 3 * 240);
	// A score with no notes gives no files. A name with a slash is safe.
	Score none = compile("cv filter out 1\nsection a 2 bars\nfilter a = set 3\n");
	CHECK(none.ok() && midiFiles(none, "x").empty());
	CHECK(midiFiles(six, "a/b")[0].name == "a_b.mid");
}

// A section can have its own tempo. The own clock of the module, the times of the report and the MIDI files use it.
static void testSectionTempo() {
	const char* text = "title Two Tempos\ntempo 100\nkey C major\nnote lead out 1 octave 4\n"
		"section a 4 bars play lead\nsection b 4 bars tempo 60 play lead\nsection c 2 bars play lead\nform a b a c\nlead = | 1 . 3 5 |\n";
	Score s = compile(text);
	CHECK(s.ok() && closeTo(s.sections[0].tempo, 0.0) && closeTo(s.sections[1].tempo, 60.0));
	CHECK(s.hasSectionTempo());
	CHECK(closeTo(s.tempoOfEntry(0), 100.0) && closeTo(s.tempoOfEntry(1), 60.0) && closeTo(s.tempoOfEntry(2), 100.0));
	CHECK(closeTo(s.tempoAt(0.0), 100.0) && closeTo(s.tempoAt(15.99), 100.0) && closeTo(s.tempoAt(16.0), 60.0) && closeTo(s.tempoAt(31.9), 60.0));
	CHECK(closeTo(s.tempoAt(32.0), 100.0) && closeTo(s.tempoAt(1000.0), 100.0));
	// 16 beats at 100 = 9.6 s. 16 beats at 60 = 16 s. Then 24 beats at 100 = 14.4 s.
	CHECK(closeTo(s.secondsAt(0.0), 0.0) && closeTo(s.secondsAt(16.0), 9.6) && closeTo(s.secondsAt(24.0), 17.6) && closeTo(s.secondsAt(32.0), 25.6));
	CHECK(closeTo(s.seconds(), 40.0) && closeTo(s.secondsAt(s.length), 40.0));
	CHECK(closeTo(s.secondsPerBeat(), 0.6));
	const std::string report = Report::check(s);
	CHECK(has(report, "section tempos: a#1 100, b 60, a#2 100") && has(report, "own clock") && has(report, "0:40"));
	CHECK(has(Report::view(s), "\"tmap\":[["));
	// The MIDI file has one tempo event at each change.
	const ReadMidi all = readMidi(midiFiles(s, "t")[0].bytes);
	CHECK(all.good && all.tracks[0].tempos.size() == 3);
	if (all.tracks[0].tempos.size() == 3) {
		CHECK(all.tracks[0].tempos[0] == 600000 && all.tracks[0].tempos[1] == 1000000 && all.tracks[0].tempos[2] == 600000);
		CHECK(all.tracks[0].tempoTick[0] == 0 && all.tracks[0].tempoTick[1] == 16 * 480 && all.tracks[0].tempoTick[2] == 32 * 480);
	}
	// A score with one tempo: no change.
	Score plain = compile("tempo 100\nkey C major\nnote lead out 1\nsection a 4 bars play lead\nsection b 4 bars play lead\nform a b\nlead = | 1 . 3 5 |\n");
	CHECK(plain.ok() && !plain.hasSectionTempo() && closeTo(plain.seconds(), 19.2) && closeTo(plain.secondsAt(16.0), 9.6));
	CHECK(!has(Report::check(plain), "section tempos") && !has(Report::view(plain), "\"tmap\""));
	CHECK(readMidi(midiFiles(plain, "t")[0].bytes).tracks[0].tempos.size() == 1);
	// A section with the tempo of the score is not a change.
	Score same = compile("tempo 100\nnote lead out 1\nsection a 4 bars tempo 100 play lead\nlead = | 1 . 3 5 |\n");
	CHECK(same.ok() && !same.hasSectionTempo());
	// 6/8 at 120: a beat is an eighth note = 0.25 s. Six bars at 120, six bars at 60.
	Score six = compile("tempo 120\nmeter 6/8\ndrum kick out 1\nsection a 6 bars play kick\nsection b 6 bars tempo 60 play kick\nform a b\nkick = | x . . x . . |\n");
	CHECK(six.ok() && closeTo(six.secondsAt(36.0), 9.0) && closeTo(six.seconds(), 27.0));
	// Errors.
	const char* base = "note lead out 1\nlead = | 1 |\n";
	CHECK(has(firstError(compile(std::string(base) + "section a 4 bars tempo 5 play lead\n")), "tempo"));
	CHECK(has(firstError(compile(std::string(base) + "section a 4 bars tempo fast play lead\n")), "tempo"));
	CHECK(has(firstError(compile(std::string(base) + "section a 4 bars tempo\n")), "tempo"));
}

// Seed control: other seeds for the generated themes and chords, with no change of the other text.
static void testSeedShift() {
	const std::string text = "key D dorian\nnote lead out 1 octave 4\nnote pad out 3\n"
		"theme one = gen seed 7 bars 2   # the main theme, seed 7\n"
		"theme two = gen\n"
		"theme three = | 1 . 3 5 |\n"
		"Theme four =  GEN  bars 1  Seed  40\n"
		"chords song = gen seed 3 count 4\n"
		"chords verse = | 1 | 4 |\n"
		"section verse 4 bars play lead pad\nsection chorus 4 bars play lead pad\nform verse chorus\n"
		"lead = one\nlead chorus = two\npad = chords";
	CHECK(compile(text).ok());
	CHECK(shiftSeeds(text, 0, 0) == text);
	int themes = 0;
	int chords = 0;
	countSeedLines(text, themes, chords);
	CHECK(themes == 3 && chords == 1);
	int changed = 0;
	const std::string shifted = shiftSeeds(text, 2, 0, &changed);
	CHECK(changed == 3);
	CHECK(has(shifted, "theme one = gen seed 9 bars 2   # the main theme, seed 7\n"));
	CHECK(has(shifted, "theme two = gen seed 3\n"));
	CHECK(has(shifted, "theme three = | 1 . 3 5 |\n"));
	CHECK(has(shifted, "Theme four =  GEN  bars 1  Seed  42\n"));
	CHECK(has(shifted, "chords song = gen seed 3 count 4\n") && has(shifted, "pad = chords") && shifted[shifted.size() - 1] == 's');
	const std::string both = shiftSeeds(text, 1, 5, &changed);
	CHECK(changed == 4 && has(both, "theme one = gen seed 8 ") && has(both, "chords song = gen seed 8 count 4\n") && has(both, "chords verse = | 1 | 4 |\n"));
	// The same number of lines, so the line numbers of the errors stay correct.
	CHECK(std::count(shifted.begin(), shifted.end(), '\n') == std::count(text.begin(), text.end(), '\n'));
	// The score with the shift is the score with those seeds in the file.
	Score a = compile(shifted);
	Score b = compile("key D dorian\nnote lead out 1 octave 4\ntheme one = gen seed 9 bars 2\nsection verse 4 bars play lead\nlead = one\n");
	Score c = compile(text);
	CHECK(a.ok() && b.ok() && c.ok());
	CHECK(brief(lane(a, "lead").notes).substr(0, 40) == brief(lane(b, "lead").notes).substr(0, 40));
	CHECK(brief(lane(a, "lead").notes) != brief(lane(c, "lead").notes));
	CHECK(brief(lane(a, "pad").notes) == brief(lane(c, "pad").notes));
	CHECK(brief(lane(compile(both), "pad").notes) != brief(lane(c, "pad").notes));
	// A shift 2 times is the sum of the shifts. Windows line ends stay.
	CHECK(shiftSeeds(shiftSeeds(text, 2, 1), 3, 4) == shiftSeeds(text, 5, 5));
	CHECK(shiftSeeds("theme m = gen seed 4\r\nlead = m\r\n", 1, 0) == "theme m = gen seed 5\r\nlead = m\r\n");
	CHECK(shiftSeeds("theme m = gen\r\n", 1, 0) == "theme m = gen seed 2\r\n");
}

// A small MIDI file (format 0) for the tests. Each note: start tick, end tick, pitch, channel.
struct TestNote {
	long on;
	long off;
	int pitch;
	int channel;
};

static void putVar(std::string& out, unsigned long value) {
	char bytes[5];
	int n = 0;
	bytes[n++] = (char) (value & 0x7f);
	while (value >>= 7)
		bytes[n++] = (char) ((value & 0x7f) | 0x80);
	while (n)
		out += bytes[--n];
}

static std::string testMidiBytes(int ppq, const std::vector<TestNote>& notes, bool running = false) {
	// Events in the order of time. An end comes before a start at the same tick.
	std::vector<std::pair<std::pair<long, int>, std::pair<int, int> > > events;
	for (size_t i = 0; i < notes.size(); ++i) {
		events.push_back(std::make_pair(std::make_pair(notes[i].on, 1), std::make_pair(notes[i].pitch, notes[i].channel)));
		events.push_back(std::make_pair(std::make_pair(notes[i].off, 0), std::make_pair(notes[i].pitch, notes[i].channel)));
	}
	std::sort(events.begin(), events.end());
	std::string track;
	// A tempo event and a name with a long length first: the reader must go across them.
	track += std::string("\x00\xff\x51\x03\x07\xa1\x20", 7);
	track += std::string("\x00\xff\x03", 3);
	putVar(track, 200);
	track += std::string(200, 'n');
	long tick = 0;
	int status = 0;
	for (size_t i = 0; i < events.size(); ++i) {
		putVar(track, (unsigned long) (events[i].first.first - tick));
		tick = events[i].first.first;
		// With `running`, an end is a start with velocity 0, and the status byte is there only when it changes.
		const int now = (events[i].first.second || running ? 0x90 : 0x80) | events[i].second.second;
		if (!running || now != status)
			track += (char) now;
		status = now;
		track += (char) events[i].second.first;
		track += (char) (events[i].first.second ? 100 : (running ? 0 : 64));
	}
	track += std::string("\x00\xff\x2f\x00", 4);
	std::string out = std::string("MThd\x00\x00\x00\x06\x00\x00\x00\x01", 12);
	out += (char) (ppq >> 8);
	out += (char) (ppq & 0xff);
	out += "MTrk";
	for (int shift = 24; shift >= 0; shift -= 8)
		out += (char) ((track.size() >> shift) & 0xff);
	return out + track;
}

// A melody from a MIDI file becomes a theme line.
static void testMidiImport() {
	// From a score to a MIDI file, and back: the same line.
	const char* line = "| 1 . 3 5 | 4 - - 2 | 5' . 7, 1 | 3# - 2 - |";
	Score s = compile(std::string("tempo 100\nkey D dorian\nnote lead out 1 octave 4 len 100%\nsection a 4 bars play lead\nlead = ") + line + "\n");
	CHECK(s.ok());
	const std::vector<MidiFile> files = midiFiles(s, "x");
	const MidiFile* leadFile = midiNamed(files, "x - lead.mid");
	CHECK(leadFile != NULL);
	if (leadFile) {
		const MidiTheme back = themeFromMidi(leadFile->bytes, "back", s.root, s.scale, s.meterN, s.meterD);
		CHECK(back.ok && back.line == std::string("theme back = ") + line);
		CHECK(back.count == 10 && back.bars == 4 && back.perBeat == 1);
		// One note is not in the scale: the importer says so.
		CHECK(back.notes.size() == 1 && has(back.notes[0], "not in the scale"));
		// The line is good in a score, and it gives the same notes (the octave of the lane gives the octave).
		Score again = compile("tempo 100\nkey D dorian\nnote lead out 1 octave 4 len 100%\n" + back.line + "\nsection a 4 bars play lead\nlead = back\n");
		CHECK(again.ok() && brief(lane(again, "lead").notes) == brief(lane(s, "lead").notes));
		// In a different key, the same notes have other numbers.
		const MidiTheme inC = themeFromMidi(leadFile->bytes, "back", 0, 0);
		CHECK(inC.ok && has(inC.line, "| 2 . 4 6 | 5 - - 3 |"));
	}

	// Sixteenth notes in C major, low on the keyboard: the line has no octave marks.
	std::vector<TestNote> notes;
	const int pitches[] = {36, 38, 40, 43, 45};
	for (int i = 0; i < 5; ++i) {
		TestNote n = {i * 120L, i * 120L + 100, pitches[i], 0};
		notes.push_back(n);
	}
	MidiTheme t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.perBeat == 4 && t.bars == 1 && t.count == 5);
	CHECK(t.line == "theme m = | 1 2 3 5 6 . . . . . . . . . . . |");
	// The same file with running status.
	CHECK(themeFromMidi(testMidiBytes(480, notes, true), "m", 0, 0).line == t.line);
	// A different resolution: 96 ticks for each quarter note.
	for (size_t i = 0; i < notes.size(); ++i) {
		notes[i].on /= 5;
		notes[i].off /= 5;
	}
	CHECK(themeFromMidi(testMidiBytes(96, notes), "m", 0, 0).line == t.line);

	// Triplets: three steps for each beat. Notes that are a small time early or late go to the grid.
	notes.clear();
	const long triplet[] = {0, 162, 318, 480, 960 + 320};
	for (int i = 0; i < 5; ++i) {
		TestNote n = {triplet[i], triplet[i] + 150, 60 + 2 * i, 0};
		notes.push_back(n);
	}
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.perBeat == 3 && t.line == "theme m = | 1 2 3 4# . . . . 5# . . . |");
	// A long note has ties. A note that stops when the next one starts has no rest after it.
	notes.clear();
	TestNote longNote = {0, 960, 60, 0};
	TestNote next = {960, 1440, 64, 0};
	notes.push_back(longNote);
	notes.push_back(next);
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.perBeat == 1 && t.line == "theme m = | 1 - 3 . |");
	// A chord: the highest note stays. A note on the drum channel is not used.
	TestNote under = {0, 960, 52, 0};
	TestNote drum = {480, 600, 36, 9};
	notes.push_back(under);
	notes.push_back(drum);
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.line == "theme m = | 1 - 3 . |" && t.notes.size() == 2 && has(t.notes[0], "drum channel") && has(t.notes[1], "started together"));
	// A second note that starts while the first one sounds: the first one stops there.
	notes.clear();
	TestNote first = {0, 1920, 60, 0};
	TestNote second = {480, 960, 67, 0};
	notes.push_back(first);
	notes.push_back(second);
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.line == "theme m = | 1 5 . . |");
	// Notes that are not on a grid: sixteenth notes, with a note for the person.
	notes.clear();
	const long loose[] = {0, 200, 530, 1000};
	for (int i = 0; i < 4; ++i) {
		TestNote n = {loose[i], loose[i] + 60, 60, 0};
		notes.push_back(n);
	}
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.perBeat == 4 && t.notes.size() == 1 && has(t.notes[0], "not on a grid"));
	CHECK(t.line == "theme m = | 1 . 1 . 1 . . . 1 . . . . . . . |");
	// Five bars: the importer says that this length is unusual. 3/4: three beats in a bar.
	notes.clear();
	TestNote late = {4 * 4 * 480L, 4 * 4 * 480L + 480, 60, 0};
	TestNote start = {0, 480, 60, 0};
	notes.push_back(start);
	notes.push_back(late);
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0);
	CHECK(t.ok && t.bars == 5 && t.notes.size() == 1 && has(t.notes[0], "5 bars"));
	t = themeFromMidi(testMidiBytes(480, notes), "m", 0, 0, 3, 4);
	CHECK(t.ok && t.bars == 6 && has(t.line, "theme m = | 1 . . | . . . |"));

	// Files that are not good.
	CHECK(!themeFromMidi("", "m", 0, 0).ok && has(themeFromMidi("hello, this is text", "m", 0, 0).error, "not a MIDI file"));
	CHECK(has(themeFromMidi(testMidiBytes(480, std::vector<TestNote>()), "m", 0, 0).error, "no notes"));
	notes.clear();
	notes.push_back(drum);
	CHECK(has(themeFromMidi(testMidiBytes(480, notes), "m", 0, 0).error, "only drum notes"));
	const std::string cut = testMidiBytes(480, std::vector<TestNote>(1, start));
	for (size_t n = 0; n < cut.size(); ++n)
		themeFromMidi(cut.substr(0, n), "m", 0, 0);  // no crash with a file that stops early

	// The name of the theme from the name of the file.
	CHECK(themeNameFor("My Melody 1") == "my_melody_1" && themeNameFor("") == "midi" && themeNameFor("c3") == "midi_c3");
	CHECK(themeNameFor("1st try") == "midi_1st_try" && themeNameFor("--Lead--") == "lead" && themeNameFor("a very long name of a file") == "a_very_long_name");
}

static void testGeneratedThemes() {
	std::map<std::string, int> forms;
	int closed = 0;
	for (int bars = 1; bars <= 4; bars *= 2) {
		for (int seed = 1; seed <= 400; ++seed) {
			const GeneratedTheme g = generateTheme(seed, bars);
			CHECK(g.ok);
			if (!g.ok)
				continue;
			const Phrase& p = g.phrase;
			forms[g.form]++;
			closed += g.ending == "closed" ? 1 : 0;
			CHECK(closeTo(p.length, bars * 4.0) && closeTo(p.grid, 0.25));
			// It starts on beat 1, on a note of the root chord.
			CHECK(closeTo(p.notes[0].t, 0.0));
			const int first = hosking::positiveModulo(p.notes[0].degree, 7);
			CHECK(first == 0 || first == 2 || first == 4);
			// The notes are in order, on the grid, inside the theme, and do not overlap.
			std::set<int> lengths;
			std::set<int> pitches;
			int low = 100;
			int high = -100;
			for (size_t i = 0; i < p.notes.size(); ++i) {
				const PNote& note = p.notes[i];
				CHECK(onGrid(note.t, 0.25) && onGrid(note.dur, 0.25) && note.dur > 0.2 && note.dur < 2.01);
				CHECK(note.t + note.dur < p.length + 1e-6 && note.accidental == 0);
				if (i > 0)
					CHECK(note.t > p.notes[i - 1].t + p.notes[i - 1].dur - 1e-6);
				lengths.insert((int) std::floor(note.dur * 4.0 + 0.5));
				pitches.insert(note.degree);
				low = std::min(low, note.degree);
				high = std::max(high, note.degree);
			}
			// Notes of two lengths or more, three pitches or more, and a range that a voice can sing.
			CHECK(lengths.size() >= 2 && pitches.size() >= 3 && high - low <= 9);
			// The last note is long (one beat or more), and it is a note that ends a theme.
			const PNote& last = p.notes.back();
			const int end = hosking::positiveModulo(last.degree, 7);
			CHECK(last.dur > 0.99);
			CHECK(g.ending == "closed" ? end == 0 : (end == 4 || end == 1));
			// The same seed gives the same theme.
			const GeneratedTheme again = generateTheme(seed, bars);
			CHECK(again.form == g.form && again.phrase.notes.size() == p.notes.size());
			for (size_t i = 0; i < p.notes.size() && i < again.phrase.notes.size(); ++i)
				CHECK(again.phrase.notes[i].degree == p.notes[i].degree && closeTo(again.phrase.notes[i].t, p.notes[i].t));
			if (bars >= 2 && g.form != "answer") {
				// The bar after the idea has the rhythm of the idea: each of its notes starts where the idea has a note.
				for (size_t i = 0; i < p.notes.size(); ++i) {
					if (p.notes[i].t < 4.0 - 1e-6 || p.notes[i].t > 8.0 - 1e-6)
						continue;
					bool found = false;
					for (size_t k = 0; k < p.notes.size() && !found; ++k)
						found = closeTo(p.notes[k].t, p.notes[i].t - 4.0);
					CHECK(found);
				}
			}
			if (bars == 4)
				CHECK(g.ending == "closed");
		}
	}
	// Each form occurs, and both endings.
	CHECK(forms["repeat"] > 50 && forms["sequence"] > 50 && forms["mirror"] > 20 && forms["answer"] > 30 && forms["half"] > 50 && forms["free"] > 50);
	CHECK(closed > 300 && closed < 1000);
	// A theme goes into a score through its text, with the same notes.
	const GeneratedTheme g = generateTheme(7, 2);
	Scale c;
	const std::string text = phraseText(g.phrase, c);
	Score s = compile("key C major\nnote lead out 1 octave 3 len 100%\ntheme m = " + text + "\nsection a 2 bars play lead\nlead = m\n");
	CHECK(s.ok() && lane(s, "lead").notes.size() == g.phrase.notes.size());
	for (size_t i = 0; s.ok() && i < g.phrase.notes.size() && i < lane(s, "lead").notes.size(); ++i) {
		const Note& note = lane(s, "lead").notes[i];
		CHECK(closeTo(note.on, g.phrase.notes[i].t) && closeTo(note.off - note.on, g.phrase.notes[i].dur) && note.midi[0] == 48 + c.semis(g.phrase.notes[i].degree));
	}
}

static void testCounter() {
	const char* base = "key A dorian\nnote lead out 1 octave 4 len 80%\nnote alto out 3 octave 3 len 90%\nnote low out 5 octave 2\n"
		"theme m = | 1 . 3 5 . 4 - 2 | 3 . 5 6 . 5 - - |\nsection a 8 bars play lead alto\nlead = m\n";
	Score s = compile(std::string(base) + "alto = against lead seed 2\n");
	CHECK(s.ok());
	const Lane& alto = lane(s, "alto");
	const Lane& lead = lane(s, "lead");
	CHECK(!alto.notes.empty() && s.counterUses.size() == 1 && s.counterUses[0].notes == (int) alto.notes.size());
	// 40% of the eighth-note steps get a note.
	CHECK(alto.notes.size() == 24 || alto.notes.size() == 26);
	Scale scale = s.scaleOf();
	bool inScale = true, inRange = true, below = true, apart = true;
	for (size_t i = 0; i < alto.notes.size(); ++i) {
		const int midi = alto.notes[i].midi[0];
		inScale = inScale && scale.has(midi);
		inRange = inRange && midi >= 57 - 7 && midi <= 57 + 12;
		// The new melody starts its notes where the theme does not start a note.
		for (size_t k = 0; k < lead.notes.size(); ++k) {
			apart = apart && std::fabs(lead.notes[k].on - alto.notes[i].on) > 1e-6;
			if (lead.notes[k].on <= alto.notes[i].on && alto.notes[i].on < lead.notes[k].on + 0.4)
				below = below && midi < lead.notes[k].midi[0];
		}
	}
	CHECK(inScale && inRange && below && apart);
	// The theme comes again each two bars, so the counter-melody comes again each two bars.
	for (size_t i = 0; i < alto.notes.size(); ++i) {
		if (alto.notes[i].on >= 8.0 - 1e-6)
			break;
		bool again = false;
		for (size_t k = 0; k < alto.notes.size(); ++k)
			again = again || (std::fabs(alto.notes[k].on - alto.notes[i].on - 8.0) < 1e-6 && alto.notes[k].midi == alto.notes[i].midi);
		CHECK(again);
	}
	// The same seed gives the same melody. A different seed gives a different one.
	Score same = compile(std::string(base) + "alto = against lead seed 2\n");
	Score other = compile(std::string(base) + "alto = against lead seed 3\n");
	CHECK(brief(alto.notes) == brief(lane(same, "alto").notes));
	CHECK(brief(alto.notes) != brief(lane(other, "alto").notes));
	// The options.
	Score dense = compile(std::string(base) + "alto = against lead seed 2 density 100 per 1\n");
	CHECK(dense.ok() && lane(dense, "alto").notes.size() == 32);
	Score loose = compile(std::string(base) + "alto = against lead seed 2 rules 0\n");
	CHECK(loose.ok() && !lane(loose, "alto").notes.empty());
	// The report compares the two lanes with no counter line in the score.
	std::string report = Report::check(s);
	CHECK(has(report, "COUNTER alto + lead"));
	CHECK(has(report, "parallel fifths or octaves: 0"));

	// A third lane can go with the counter-melody. Two lanes cannot each wait for the other.
	Score chain = compile(std::string(base) + "section b 2 bars play lead alto low\nalto = against lead seed 2\nlow b = against alto seed 1\n");
	CHECK(chain.ok() && !lane(chain, "low").notes.empty());
	Score loop = compile(std::string(base) + "alto = against low\nlow a = against alto\n");
	CHECK(has(firstError(loop), "waits for the lane"));
	// The other lane has no notes: a warning, and no notes.
	Score none = compile(std::string(base) + "alto = against low\n");
	CHECK(none.ok() && warnings(none) == 1 && lane(none, "alto").notes.empty());
	CHECK(has(firstError(compile(std::string(base) + "alto = against alto\n")), "a different note lane"));
	CHECK(has(firstError(compile(std::string(base) + "alto = against lead fast 2\n")), "cannot read \"fast 2\""));
}

int main() {
	testHeaderAndForm();
	testLanes();
	testDrumsAndLayers();
	testPlaces();
	testNotes();
	testGates();
	testCv();
	testSlotAndShift();
	testTransport();
	testPlayer();
	testLoopAndMute();
	testReport();
	testView();
	testThemes();
	testChords();
	testGeneratedThemes();
	testMidi();
	testSectionTempo();
	testSeedShift();
	testMidiImport();
	testCounter();
	if (failures == 0)
		std::printf("Score core: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
