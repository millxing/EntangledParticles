#pragma once

// Score: reads a text score and makes a timeline from it. No Rack code is necessary.
// The Songz module (its slug and its code name are Score), the `score` command-line tool, and the tests all use this file,
// so they always agree about what a score file means.
//
// The language is in docs/SONGZ.md. In short:
//   header lines      title, tempo, meter, clock, key
//   lane lines        cv / trig / gate / drum / note / ref  <name> out <number> [options]
//   section lines     section <name> <length> bars [snap <slot>] [play <lane> ...]
//   form line         form <section> <section> ...
//   event lines       <lane> [<where>] [= <what>]
//   theme lines       theme <name> = <notes> | gen seed <n> [bars <n>] | hosking seed <n> ...
//   chord lines       chords <where> = <chords> | gen seed <n> ...
// A note lane can also play a form of a theme, the chords, or a counter-melody (ScoreMusic.hpp).
//
// Time is in beats from the start of the song (a double). One beat is the note of the
// lower number of the meter (a quarter note in 4/4).

#include "HoskingCore.hpp"
#include "ScoreMusic.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace score {

static const int OUTPUTS = 48;       // numbered output jacks
static const int OLD_OUTPUTS = 24;   // the outputs of the first version of the module
static const int MAX_CHANNELS = 16;  // channels of a note lane (chord size)
static const int SLOTS = 8;          // slots of a Hosking Snap
static const double EPS = 1e-7;      // two times nearer than this are the same time (beats)
static const double PULSE_SECONDS = 1e-3;
static const double MAX_VOLTS = 10.0;

enum LaneKind { LANE_CV, LANE_TRIG, LANE_GATE, LANE_DRUM, LANE_NOTE, LANE_REF };
enum Curve { CURVE_LIN, CURVE_EXP, CURVE_LOG, CURVE_SMOOTH };
enum Role { ROLE_NONE, ROLE_CV, ROLE_TRIG, ROLE_GATE, ROLE_PITCH, ROLE_LEVEL };

inline const char* laneKindName(LaneKind kind) {
	static const char* names[] = {"cv", "trig", "gate", "drum", "note", "ref"};
	return names[kind];
}

inline const char* roleName(Role role) {
	static const char* names[] = {"", "cv", "trigger", "gate", "pitch", "level"};
	return names[role];
}

// The Rack port number of output `j` (0-based). Outputs 25 to 48 came later, so their ports
// are after the four ports SLOT, CLK, RUN and END. Thus the old patches stay correct.
inline int rackPort(int j) {
	return j < OLD_OUTPUTS ? j : j + 4;
}

// Voltage of a Hosking Snap slot, with the menu item
// "NEXT, RST, and SLOT use only slots with data" off: eight bands of 1.25 V.
inline double slotVolts(int slot) {
	return (slot - 0.5) * (MAX_VOLTS / SLOTS);
}

// x from 0 to 1. `exp` starts slowly and ends fast (a riser). `log` is the opposite.
inline double shape(Curve curve, double x) {
	if (x <= 0.0)
		return 0.0;
	if (x >= 1.0)
		return 1.0;
	switch (curve) {
		case CURVE_EXP: return x * x * x;
		case CURVE_LOG: { double y = 1.0 - x; return 1.0 - y * y * y; }
		case CURVE_SMOOTH: return x * x * (3.0 - 2.0 * x);
		default: return x;
	}
}

// One part of a voltage timeline. It is in use from `t` to the `t` of the next segment.
// The voltage goes from v0 at r0 to v1 at r1, then stays at v1. A step has r0 = r1.
struct Segment {
	double t = 0.0;
	double r0 = 0.0;
	double r1 = 0.0;
	float v0 = 0.f;
	float v1 = 0.f;
	Curve curve = CURVE_LIN;

	float value(double p) const {
		if (r1 <= r0 || p >= r1)
			return v1;
		return v0 + (v1 - v0) * (float) shape(curve, (p - r0) / (r1 - r0));
	}
};

// A gate: high from `on` to `off`. `retrigger`: if the gate is already high at `on`,
// it goes low for 1 ms first, so that an envelope starts again.
struct Interval {
	double on = 0.0;
	double off = 0.0;
	bool retrigger = false;
};

struct Hit {
	double t = 0.0;
	int velocity = 127;
};

struct Note {
	double on = 0.0;
	double off = 0.0;
	std::vector<int> midi;  // one note, or the notes of a chord
	int root = -1;          // chord lines only: the degree of the root (0 = the root note of the key)
	bool folded = false;    // chord lines only: a lane can put the notes in one octave
};

struct Channel {
	std::vector<Segment> segs;
	std::vector<Interval> gates;
	std::vector<double> trigs;
};

struct Jack {
	Role role = ROLE_NONE;
	int lane = -1;
	bool invert = false;
	float initial = 0.f;  // voltage before the first segment
	std::vector<Channel> channels;
};

// One place where an event line plays. An event line that names a section which occurs
// three times in the form gives three of these.
struct Occurrence {
	int lane = -1;
	int line = 0;
	double a = 0.0;
	double b = 0.0;
	bool whole = false;  // the span is one full section of the form
	int total = 1;       // the number of places of this event line
	std::string label;
};

struct Lane {
	LaneKind kind = LANE_CV;
	std::string name;
	int out = -1;  // first output jack, 0-based. -1 for a ref lane.
	int line = 0;
	double shiftMs = 0.0;
	double start = 0.0;   // cv: voltage at the start of the song
	bool invert = false;  // gate: 0 V while it plays
	int octave = 3;       // note: octave of degree 1
	double len = 0.8;     // note: gate length as a part of the step
	int channels = 1;
	bool hasMain = false;

	// What the lane plays, after the layers are resolved.
	std::vector<Hit> hits;        // trig, drum
	std::vector<Note> notes;      // note, ref
	std::vector<Interval> gates;  // gate
	std::vector<Segment> segs;    // cv

	int jacks() const {
		if (kind == LANE_REF)
			return 0;
		return (kind == LANE_DRUM || kind == LANE_NOTE) ? 2 : 1;
	}
};

// A lane that makes events (hits, notes, a gate) can be muted. A cv lane is a control, and it continues.
inline bool laneCanMute(const Lane& lane) {
	return lane.out >= 0 && lane.kind != LANE_CV && lane.kind != LANE_REF;
}

struct Section {
	std::string name;
	double beats = 0.0;
	int snap = 0;  // 0 = this section does not set the slot
	double tempo = 0.0;  // 0 = the tempo of the score. Only the own clock of the module uses it.
	std::vector<std::string> playNames;
	std::vector<int> play;
	int line = 0;
};

// One section in the order of the song.
struct Entry {
	int section = -1;
	int occurrence = 1;  // 1 = the first time this section plays
	double start = 0.0;
	double end = 0.0;
};

// One melody that the song is made from. Each lane can play forms of it.
struct Theme {
	std::string name;
	int line = 0;
	Phrase phrase;
	std::string source;  // "written", or the Hosking numbers
};

// One chord of the song, from `a` to `b`.
struct Chord {
	double a = 0.0;
	double b = 0.0;
	int root = 0;           // degree, 0 = the root note of the key
	std::vector<int> midi;  // the notes as written, for a lane with octave 3. The first note is the root.
	bool folded = false;
	int mask = 0;           // the notes as a set of the 12 pitches (bit 0 = C)
	std::string name;
	int line = 0;
};

// One place where a lane plays a form of a theme.
struct ThemeUse {
	int lane = -1;
	int line = 0;
	int theme = -1;
	double a = 0.0;
	double b = 0.0;
	std::string form;     // the words of the score: "main up 2 invert"
	int notes = 0;        // notes of this form in the place
	int plain = 0;        // notes of the theme with no change in the same place
	int sameStarts = 0;   // notes that start at the same moment as a note of the plain theme
	int sameNotes = 0;    // ... and have the same pitch
};

// One place where a lane plays a counter-melody that the module made.
struct CounterUse {
	int lane = -1;
	int leader = -1;
	int line = 0;
	double a = 0.0;
	double b = 0.0;
	int notes = 0;
};

struct Message {
	int line = 0;
	bool error = false;
	std::string text;
};

struct Score {
	std::string title;
	double tempo = 120.0;
	bool tempoGiven = false;
	int meterN = 4;
	int meterD = 4;
	int clock = 4;  // clock pulses for each beat
	int root = 0;
	int scale = 0;
	double length = 0.0;  // beats

	std::vector<Lane> lanes;
	std::vector<Section> sections;
	std::vector<Entry> form;
	std::vector<Occurrence> occurrences;
	std::vector<Theme> themes;
	std::vector<Chord> chords;
	std::vector<ThemeUse> themeUses;
	std::vector<CounterUse> counterUses;
	std::vector<std::pair<int, int> > linePairs;     // `line a b`
	std::vector<std::pair<int, int> > counterPairs;  // `counter a b`
	Jack jacks[OUTPUTS];
	Jack slot;
	std::vector<Message> messages;
	std::string source;  // the text of the score. The report uses it to find lines that change nothing.

	double barBeats() const {
		return (double) meterN;
	}
	Scale scaleOf() const {
		Scale out;
		out.root = root;
		out.index = scale;
		return out;
	}
	int findTheme(const std::string& name) const {
		for (size_t i = 0; i < themes.size(); ++i)
			if (themes[i].name == name)
				return (int) i;
		return -1;
	}
	// The chord at beat `p`. NULL = none.
	const Chord* chordAt(double p) const {
		for (size_t i = 0; i < chords.size(); ++i)
			if (p >= chords[i].a - EPS && p < chords[i].b - EPS)
				return &chords[i];
		return NULL;
	}
	double secondsPerBeat() const {
		return 60.0 / tempo * 4.0 / meterD;
	}
	// The shift of a lane, in beats. The lane keeps the times as written; the jacks play them shifted.
	double shiftBeats(const Lane& lane) const {
		return lane.shiftMs / 1000.0 / secondsPerBeat();
	}
	// A section can have its own tempo. Only the own clock of the module uses it:
	// with a clock at CLK, that clock gives the tempo.
	double tempoOfEntry(int e) const {
		if (e < 0 || e >= (int) form.size())
			return tempo;
		const double own = sections[form[e].section].tempo;
		return own > 0.0 ? own : tempo;
	}
	double tempoAt(double p) const {
		for (size_t i = 0; i < form.size(); ++i)
			if (p < form[i].end - EPS)
				return tempoOfEntry((int) i);
		return tempoOfEntry((int) form.size() - 1);
	}
	bool hasSectionTempo() const {
		for (size_t i = 0; i < form.size(); ++i)
			if (std::fabs(tempoOfEntry((int) i) - tempo) > 1e-9)
				return true;
		return false;
	}
	// The time of beat `p` from the start of the song, with the tempo of each section.
	double secondsAt(double p) const {
		double seconds = 0.0;
		double from = 0.0;
		for (size_t i = 0; i < form.size() && from < p; ++i) {
			const double to = std::min(p, form[i].end);
			if (to > from)
				seconds += (to - from) * 60.0 / tempoOfEntry((int) i) * 4.0 / meterD;
			from = std::max(from, form[i].end);
		}
		if (p > from)
			seconds += (p - from) * secondsPerBeat();
		return seconds;
	}
	double seconds() const {
		return secondsAt(length);
	}
	int bars() const {
		return (int) std::ceil(length / barBeats() - EPS);
	}
	int errorCount() const {
		int n = 0;
		for (size_t i = 0; i < messages.size(); ++i)
			n += messages[i].error ? 1 : 0;
		return n;
	}
	bool ok() const {
		return errorCount() == 0 && !form.empty();
	}
	int findLane(const std::string& name) const {
		for (size_t i = 0; i < lanes.size(); ++i)
			if (lanes[i].name == name)
				return (int) i;
		return -1;
	}
	int findSection(const std::string& name) const {
		for (size_t i = 0; i < sections.size(); ++i)
			if (sections[i].name == name)
				return (int) i;
		return -1;
	}
	// The section of the form that plays at beat `p`. -1 = none.
	int entryAt(double p) const {
		for (size_t i = 0; i < form.size(); ++i)
			if (p < form[i].end - EPS)
				return p >= form[i].start - EPS ? (int) i : -1;
		return -1;
	}
	std::string entryName(int e) const {
		if (e < 0 || e >= (int) form.size())
			return "";
		const Section& s = sections[form[e].section];
		int count = 0;
		for (size_t i = 0; i < form.size(); ++i)
			count += form[i].section == form[e].section ? 1 : 0;
		if (count < 2)
			return s.name;
		char number[16];
		std::snprintf(number, sizeof(number), "#%d", form[e].occurrence);
		return s.name + number;
	}
};

inline std::string noteName(int midi) {
	return hosking::rootNames()[hosking::positiveModulo(midi, 12)] + std::to_string(hosking::floorDiv(midi, 12) - 1);
}

// ---------------------------------------------------------------------------
// Text helpers
// ---------------------------------------------------------------------------

inline std::string lower(std::string s) {
	for (size_t i = 0; i < s.size(); ++i)
		s[i] = (char) std::tolower((unsigned char) s[i]);
	return s;
}

inline std::string trim(const std::string& s) {
	size_t a = 0;
	size_t b = s.size();
	while (a < b && std::isspace((unsigned char) s[a]))
		a++;
	while (b > a && std::isspace((unsigned char) s[b - 1]))
		b--;
	return s.substr(a, b - a);
}

inline std::vector<std::string> words(const std::string& s) {
	std::vector<std::string> out;
	size_t i = 0;
	while (i < s.size()) {
		while (i < s.size() && std::isspace((unsigned char) s[i]))
			i++;
		size_t start = i;
		while (i < s.size() && !std::isspace((unsigned char) s[i]))
			i++;
		if (i > start)
			out.push_back(s.substr(start, i - start));
	}
	return out;
}

inline bool parseNumber(const std::string& s, double& value) {
	if (s.empty())
		return false;
	char* end = NULL;
	double v = std::strtod(s.c_str(), &end);
	if (end == s.c_str() || *end != '\0' || !std::isfinite(v))
		return false;
	value = v;
	return true;
}

inline bool parseInt(const std::string& s, int& value) {
	double v = 0.0;
	if (!parseNumber(s, v) || v != std::floor(v) || std::fabs(v) > 1e6)
		return false;
	value = (int) v;
	return true;
}

inline std::string number(double v) {
	char text[32];
	if (std::fabs(v - std::floor(v + 0.5)) < 1e-6)
		std::snprintf(text, sizeof(text), "%d", (int) std::floor(v + 0.5));
	else
		std::snprintf(text, sizeof(text), "%.3g", v);
	return text;
}

// ---------------------------------------------------------------------------
// Compiler
// ---------------------------------------------------------------------------

class Compiler {
public:
	static Score compile(const std::string& text) {
		Compiler c;
		c.run(text);
		return c.s;
	}

private:
	enum What { WHAT_PATTERN, WHAT_PLAIN, WHAT_ON, WHAT_OFF, WHAT_SET, WHAT_RAMP, WHAT_HOLD, WHAT_THEME, WHAT_CHORDS, WHAT_COUNTER };
	enum PatternMode { MODE_SPAN, MODE_BARS, MODE_STEPS };

	struct Where {
		bool none = true;    // no place: the main pattern of the lane
		bool song = false;
		bool before = false;
		int section = -1;
		int occurrence = 0;  // 0 = each time
		bool hasBar = false;
		int bar0 = 0;
		int bar1 = 0;
		bool hasBeat = false;
		bool beatRange = false;
		double beat0 = 0.0;
		double beat1 = 0.0;
		double amount = 0.0;
		bool amountBars = true;
	};

	struct Pattern {
		PatternMode mode = MODE_SPAN;
		int perBeat = 4;
		std::vector<std::vector<std::string> > groups;
	};

	struct Event {
		int lane = -1;
		int line = 0;
		Where where;
		What what = WHAT_PLAIN;
		Pattern pattern;
		double v0 = 0.0;
		double v1 = 0.0;
		bool fromCurrent = false;
		Curve curve = CURVE_LIN;
		std::string label;
		// A form of a theme.
		int theme = -1;
		std::vector<Op> ops;
		std::string form;
		double delay = 0.0;
		bool follow = false;  // the theme moves with the root of each chord
		bool fit = false;     // strong notes move to the nearest note of the chord
		bool roots = false;   // the rhythm of the theme, with the root of each chord as the note
		// The chords.
		bool rootsOnly = false;
		bool hasRhythm = false;
		// A counter-melody.
		int leader = -1;
		int seed = 1;
		double density = 0.4;
		double rules = 1.0;
		int perBeat = 2;
	};

	struct Span {
		double a = 0.0;
		double b = 0.0;
		bool whole = false;
	};

	struct Step {
		double t = 0.0;
		double dur = 0.0;
		std::string token;
	};

	// The content of one event line at one place, for the lanes that play patterns.
	struct Claim {
		int priority = 0;  // 0 = from `play`. A later line has a higher number.
		double a = 0.0;
		double b = 0.0;
		int line = 0;
		std::vector<Hit> hits;
		std::vector<Note> notes;
		std::vector<Interval> ons;
		// A theme, the chords, or a counter-melody: the notes are made later, when the chords
		// and the other lane are complete.
		bool late = false;
		Event event;
	};

	// One cv event at one place.
	struct CvEvent {
		double a = 0.0;
		double b = 0.0;
		What what = WHAT_SET;
		double v0 = 0.0;
		double v1 = 0.0;
		bool fromCurrent = false;
		Curve curve = CURVE_LIN;
		int order = 0;
	};

	struct RawLine {
		int line = 0;
		std::string text;
	};

	Score s;
	std::vector<RawLine> eventLines;
	std::vector<std::string> formNames;
	int formLine = 0;
	std::vector<std::vector<Claim> > claims;     // for each lane
	std::vector<std::vector<CvEvent> > cvEvents; // for each lane
	std::vector<int> mainLine;                   // for each lane: the line of its main pattern, 0 = none
	std::vector<Event> mainEvents;               // for each lane
	std::vector<RawLine> themeLines;
	std::vector<RawLine> chordLines;
	std::vector<Claim> chordClaims;
	int jackUser[OUTPUTS];

	void error(int line, const std::string& text) {
		Message m;
		m.line = line;
		m.error = true;
		m.text = text;
		s.messages.push_back(m);
	}
	void warn(int line, const std::string& text) {
		Message m;
		m.line = line;
		m.error = false;
		m.text = text;
		s.messages.push_back(m);
	}

	static bool isKeyword(const std::string& w) {
		static const char* list[] = {
			"title", "tempo", "meter", "clock", "key", "cv", "trig", "gate", "drum", "note", "ref",
			"section", "form", "line", "counter", "song", "before", "bar", "bars", "beat", "beats",
			"out", "play", "snap", "on", "off", "set", "ramp", "hold", "shift", "start", "invert",
			"octave", "len", "theme", "chords", "roots", "against", "gen", "hosking", NULL
		};
		for (int i = 0; list[i]; ++i)
			if (w == list[i])
				return true;
		return false;
	}

	static bool isName(const std::string& w) {
		if (w.empty() || !std::isalpha((unsigned char) w[0]))
			return false;
		for (size_t i = 0; i < w.size(); ++i)
			if (!std::isalnum((unsigned char) w[i]) && w[i] != '_')
				return false;
		return true;
	}

	std::string laneList() const {
		std::string list;
		for (size_t i = 0; i < s.lanes.size(); ++i)
			list += (i ? ", " : "") + s.lanes[i].name;
		return list.empty() ? "none" : list;
	}
	std::string sectionList() const {
		std::string list;
		for (size_t i = 0; i < s.sections.size(); ++i)
			list += (i ? ", " : "") + s.sections[i].name;
		return list.empty() ? "none" : list;
	}

	// ----- pass 1: definitions -----

	void run(const std::string& text) {
		s.source = text;
		for (int i = 0; i < OUTPUTS; ++i)
			jackUser[i] = -1;
		size_t pos = 0;
		int line = 0;
		while (pos <= text.size()) {
			size_t end = text.find('\n', pos);
			if (end == std::string::npos)
				end = text.size();
			std::string raw = text.substr(pos, end - pos);
			pos = end + 1;
			line++;
			// A comment starts with # at the start of the line or after a space.
			// (verse#2 and F#3 are not comments.)
			for (size_t i = 0; i < raw.size(); ++i) {
				if (raw[i] == '#' && (i == 0 || std::isspace((unsigned char) raw[i - 1]))) {
					raw = raw.substr(0, i);
					break;
				}
			}
			raw = trim(raw);
			if (raw.empty())
				continue;
			definition(line, raw);
		}
		finishDefinitions();
		for (size_t i = 0; i < chordLines.size(); ++i)
			chordLine(chordLines[i].line, chordLines[i].text);
		for (size_t i = 0; i < eventLines.size(); ++i)
			eventLine(eventLines[i].line, eventLines[i].text);
		build();
	}

	void definition(int line, const std::string& raw) {
		std::vector<std::string> w = words(raw);
		std::string first = lower(w[0]);
		if (first == "title") {
			s.title = trim(raw.substr(w[0].size()));
		}
		else if (first == "tempo") {
			double v = 0.0;
			if (w.size() != 2 || !parseNumber(w[1], v) || v < 20.0 || v > 400.0)
				error(line, "tempo needs one number from 20 to 400, for example: tempo 96");
			else {
				s.tempo = v;
				s.tempoGiven = true;
			}
		}
		else if (first == "meter") {
			int n = 0;
			int d = 4;
			bool good = w.size() == 2;
			if (good) {
				size_t slash = w[1].find('/');
				if (slash == std::string::npos)
					good = parseInt(w[1], n);
				else
					good = parseInt(w[1].substr(0, slash), n) && parseInt(w[1].substr(slash + 1), d);
			}
			if (!good || n < 1 || n > 32 || (d != 2 && d != 4 && d != 8 && d != 16))
				error(line, "meter needs the form 4/4, 3/4, 6/8, 7/8");
			else if (!s.sections.empty())
				error(line, "put the meter line before the first section line");
			else {
				s.meterN = n;
				s.meterD = d;
			}
		}
		else if (first == "clock") {
			int n = 0;
			if (w.size() != 2 || !parseInt(w[1], n) || n < 1 || n > 96)
				error(line, "clock needs the number of clock pulses for each beat (1 to 96), for example: clock 4");
			else
				s.clock = n;
		}
		else if (first == "key") {
			keyLine(line, w);
		}
		else if (first == "cv" || first == "trig" || first == "gate" || first == "drum" || first == "note" || first == "ref") {
			laneLine(line, w);
		}
		else if (first == "section") {
			sectionLine(line, w);
		}
		else if (first == "form") {
			formLine = line;
			for (size_t i = 1; i < w.size(); ++i)
				formNames.push_back(lower(w[i]));
		}
		else if (first == "line" || first == "counter") {
			RawLine r;
			r.line = line;
			r.text = raw;
			pairLines.push_back(r);
		}
		else if (first == "theme" || first == "chords") {
			RawLine r;
			r.line = line;
			r.text = raw;
			(first == "theme" ? themeLines : chordLines).push_back(r);
		}
		else {
			RawLine r;
			r.line = line;
			r.text = raw;
			eventLines.push_back(r);
		}
	}

	std::vector<RawLine> pairLines;

	void keyLine(int line, const std::vector<std::string>& w) {
		if (w.size() < 3) {
			error(line, "key needs a root note and a scale, for example: key D dorian");
			return;
		}
		static const char* letters = "CDEFGAB";
		static const int semis[] = {0, 2, 4, 5, 7, 9, 11};
		std::string rootText = w[1];
		const char* found = rootText.empty() ? NULL : std::strchr(letters, std::toupper((unsigned char) rootText[0]));
		bool good = found && *found && rootText.size() <= 2;
		int root = good ? semis[found - letters] : 0;
		if (good && rootText.size() == 2) {
			if (rootText[1] == '#')
				root += 1;
			else if (rootText[1] == 'b')
				root -= 1;
			else
				good = false;
		}
		if (!good) {
			error(line, "unknown root note \"" + rootText + "\". Use C, C#, Db, D, ... B");
			return;
		}
		std::string scaleText;
		for (size_t i = 2; i < w.size(); ++i)
			scaleText += lower(w[i]);
		// The same scales, in the same order, as Hosking.
		static const char* names[][3] = {
			{"major", "ionian", ""}, {"dorian", "", ""}, {"phrygian", "", ""}, {"lydian", "", ""},
			{"mixolydian", "", ""}, {"minor", "aeolian", "naturalminor"}, {"locrian", "", ""},
			{"majorpentatonic", "pentatonicmajor", ""}, {"minorpentatonic", "pentatonicminor", ""},
			{"phrygiandominant", "", ""}, {"chromatic", "", ""}
		};
		int scale = -1;
		for (int i = 0; i < 11 && scale < 0; ++i)
			for (int k = 0; k < 3; ++k)
				if (names[i][k][0] && scaleText == names[i][k])
					scale = i;
		if (scale < 0) {
			error(line, "unknown scale. Use major, dorian, phrygian, lydian, mixolydian, minor, locrian, "
				"major pentatonic, minor pentatonic, phrygian dominant, chromatic");
			return;
		}
		s.root = hosking::positiveModulo(root, 12);
		s.scale = scale;
	}

	void laneLine(int line, const std::vector<std::string>& w) {
		Lane lane;
		std::string kind = lower(w[0]);
		lane.kind = kind == "cv" ? LANE_CV : kind == "trig" ? LANE_TRIG : kind == "gate" ? LANE_GATE
			: kind == "drum" ? LANE_DRUM : kind == "note" ? LANE_NOTE : LANE_REF;
		lane.line = line;
		if (w.size() < 2) {
			error(line, kind + " needs a name, for example: " + kind + " kick out 1");
			return;
		}
		lane.name = lower(w[1]);
		if (!isName(lane.name) || isKeyword(lane.name)) {
			error(line, "\"" + w[1] + "\" cannot be a lane name. Use letters, digits and _, start with a letter, and do not use a word of the language");
			return;
		}
		if (s.findLane(lane.name) >= 0) {
			error(line, "there are two lanes with the name \"" + lane.name + "\"");
			return;
		}
		bool hasOut = false;
		for (size_t i = 2; i < w.size(); ++i) {
			std::string key = lower(w[i]);
			std::string value = i + 1 < w.size() ? w[i + 1] : "";
			if (key == "invert" && lane.kind == LANE_GATE) {
				lane.invert = true;
				continue;
			}
			double v = 0.0;
			int n = 0;
			if (key == "out" && lane.kind != LANE_REF && parseInt(value, n) && n >= 1 && n <= OUTPUTS) {
				lane.out = n - 1;
				hasOut = true;
			}
			else if (key == "shift" && parseMs(value, v) && std::fabs(v) <= 500.0)
				lane.shiftMs = v;
			else if (key == "start" && lane.kind == LANE_CV && parseValue(value, v))
				lane.start = v;
			else if (key == "octave" && (lane.kind == LANE_NOTE || lane.kind == LANE_REF) && parseInt(value, n) && n >= -1 && n <= 8)
				lane.octave = n;
			else if (key == "len" && (lane.kind == LANE_NOTE || lane.kind == LANE_REF) && parsePercent(value, v) && v > 0.0 && v <= 1.0)
				lane.len = v;
			else {
				error(line, "cannot read \"" + w[i] + (value.empty() ? "" : " " + value) + "\" on a " + kind + " lane. " + laneHelp(lane.kind));
				return;
			}
			i++;
		}
		if (lane.kind != LANE_REF) {
			if (!hasOut) {
				error(line, "the lane needs an output number from 1 to " + std::to_string(OUTPUTS) + ", for example: " + kind + " " + lane.name + " out 1");
				return;
			}
			for (int k = 0; k < lane.jacks(); ++k) {
				int jack = lane.out + k;
				if (jack >= OUTPUTS) {
					error(line, "a " + kind + " lane uses two outputs, so it cannot start at output " + std::to_string(OUTPUTS));
					return;
				}
				if (jackUser[jack] >= 0) {
					error(line, "output " + std::to_string(jack + 1) + " is already in use by the lane \"" + s.lanes[jackUser[jack]].name
						+ "\"" + (s.lanes[jackUser[jack]].jacks() == 2 ? " (a drum or note lane uses two outputs)" : ""));
					return;
				}
			}
			for (int k = 0; k < lane.jacks(); ++k)
				jackUser[lane.out + k] = (int) s.lanes.size();
		}
		s.lanes.push_back(lane);
	}

	static std::string laneHelp(LaneKind kind) {
		switch (kind) {
			case LANE_CV: return "Options: out <1-48>, start <volts>, shift <ms>";
			case LANE_GATE: return "Options: out <1-48>, invert, shift <ms>";
			case LANE_NOTE: return "Options: out <1-23>, octave <-1 to 8>, len <1-100%>, shift <ms>";
			case LANE_REF: return "Options: octave <-1 to 8>, len <1-100%>. A ref lane has no output";
			case LANE_DRUM: return "Options: out <1-23>, shift <ms>";
			default: return "Options: out <1-48>, shift <ms>";
		}
	}

	static bool parseMs(std::string text, double& v) {
		text = lower(text);
		if (text.size() > 2 && text.substr(text.size() - 2) == "ms")
			text = text.substr(0, text.size() - 2);
		return parseNumber(text, v);
	}

	static bool parsePercent(std::string text, double& v) {
		if (text.empty())
			return false;
		bool percent = text[text.size() - 1] == '%';
		if (percent)
			text = text.substr(0, text.size() - 1);
		if (!parseNumber(text, v))
			return false;
		if (percent || v > 1.0)
			v /= 100.0;
		return true;
	}

	// A voltage: 3.5, -2, 50% (of 10 V), or s3 (the voltage of Snap slot 3).
	static bool parseValue(std::string text, double& v) {
		if (text.empty())
			return false;
		if ((text[0] == 's' || text[0] == 'S') && text.size() == 2 && text[1] >= '1' && text[1] <= '8') {
			v = slotVolts(text[1] - '0');
			return true;
		}
		bool percent = text[text.size() - 1] == '%';
		if (percent)
			text = text.substr(0, text.size() - 1);
		if (!parseNumber(text, v))
			return false;
		if (percent)
			v *= MAX_VOLTS / 100.0;
		return v >= -MAX_VOLTS - 1e-9 && v <= MAX_VOLTS + 1e-9;
	}

	void sectionLine(int line, const std::vector<std::string>& w) {
		Section section;
		section.line = line;
		const std::string help = "A section line looks like this: section verse 16 bars snap 2 play kick bass  (with its own tempo: section outro 8 bars tempo 80 play pad)";
		if (w.size() < 3) {
			error(line, help);
			return;
		}
		section.name = lower(w[1]);
		if (!isName(section.name) || isKeyword(section.name)) {
			error(line, "\"" + w[1] + "\" cannot be a section name. Use letters, digits and _, start with a letter, and do not use a word of the language");
			return;
		}
		if (s.findSection(section.name) >= 0) {
			error(line, "there are two sections with the name \"" + section.name + "\". To play a section again, name it again in the form line");
			return;
		}
		double amount = 0.0;
		if (!parseNumber(w[2], amount) || amount <= 0.0 || amount > 4096.0) {
			error(line, "cannot read the length \"" + w[2] + "\". " + help);
			return;
		}
		size_t i = 3;
		bool beats = false;
		if (i < w.size()) {
			std::string unit = lower(w[i]);
			if (unit == "bar" || unit == "bars")
				i++;
			else if (unit == "beat" || unit == "beats") {
				beats = true;
				i++;
			}
		}
		section.beats = beats ? amount : amount * s.barBeats();
		while (i < w.size()) {
			std::string key = lower(w[i]);
			if (key == "snap") {
				int n = 0;
				if (i + 1 >= w.size() || !parseInt(w[i + 1], n) || n < 1 || n > SLOTS) {
					error(line, "snap needs a slot number from 1 to 8");
					return;
				}
				section.snap = n;
				i += 2;
			}
			else if (key == "tempo") {
				double v = 0.0;
				if (i + 1 >= w.size() || !parseNumber(w[i + 1], v) || v < 20.0 || v > 400.0) {
					error(line, "the tempo of a section needs one number from 20 to 400, before the word play. For example: section outro 8 bars tempo 80 play pad");
					return;
				}
				section.tempo = v;
				i += 2;
			}
			else if (key == "play") {
				for (size_t k = i + 1; k < w.size(); ++k)
					section.playNames.push_back(lower(w[k]));
				i = w.size();
			}
			else {
				error(line, "cannot read \"" + w[i] + "\". " + help);
				return;
			}
		}
		s.sections.push_back(section);
	}

	void finishDefinitions() {
		// The themes. They are read here because the key line can be after a theme line.
		for (size_t i = 0; i < themeLines.size(); ++i)
			themeLine(themeLines[i].line, themeLines[i].text);
		// The lanes of each `play` list.
		for (size_t i = 0; i < s.sections.size(); ++i) {
			Section& section = s.sections[i];
			for (size_t k = 0; k < section.playNames.size(); ++k) {
				int lane = s.findLane(section.playNames[k]);
				if (lane < 0)
					error(section.line, "play: there is no lane \"" + section.playNames[k] + "\". Lanes: " + laneList());
				else if (s.lanes[lane].kind == LANE_CV)
					error(section.line, "play: \"" + section.playNames[k] + "\" is a cv lane. A play list is for gate, drum, note, trig and ref lanes");
				else if (std::find(section.play.begin(), section.play.end(), lane) == section.play.end())
					section.play.push_back(lane);
			}
			if (s.findLane(section.name) >= 0)
				error(section.line, "\"" + section.name + "\" is the name of a lane and of a section. Change one");
		}
		// The form. With no form line, each section plays one time, in the order of the file.
		std::vector<int> order;
		if (formNames.empty()) {
			for (size_t i = 0; i < s.sections.size(); ++i)
				order.push_back((int) i);
		}
		else {
			for (size_t i = 0; i < formNames.size(); ++i) {
				int section = s.findSection(formNames[i]);
				if (section < 0)
					error(formLine, "form: there is no section \"" + formNames[i] + "\". Sections: " + sectionList());
				else
					order.push_back(section);
			}
			for (size_t i = 0; i < s.sections.size(); ++i)
				if (std::find(order.begin(), order.end(), (int) i) == order.end())
					warn(s.sections[i].line, "the section \"" + s.sections[i].name + "\" is not in the form line, so it does not play");
		}
		double t = 0.0;
		std::vector<int> seen(s.sections.size(), 0);
		for (size_t i = 0; i < order.size(); ++i) {
			Entry entry;
			entry.section = order[i];
			entry.occurrence = ++seen[order[i]];
			entry.start = t;
			t += s.sections[order[i]].beats;
			entry.end = t;
			s.form.push_back(entry);
		}
		s.length = t;
		if (s.form.empty())
			error(0, "the score has no sections. Add a line such as: section intro 8 bars");

		claims.resize(s.lanes.size());
		cvEvents.resize(s.lanes.size());
		mainLine.assign(s.lanes.size(), 0);
		mainEvents.resize(s.lanes.size());

		for (size_t i = 0; i < pairLines.size(); ++i) {
			std::vector<std::string> w = words(pairLines[i].text);
			std::string kind = lower(w[0]);
			int a = w.size() == 3 ? s.findLane(lower(w[1])) : -1;
			int b = w.size() == 3 ? s.findLane(lower(w[2])) : -1;
			if (a < 0 || b < 0 || a == b) {
				error(pairLines[i].line, kind + " needs the names of two lanes, for example: " + kind + (kind == "line" ? " kick bass" : " lead bass") + ". Lanes: " + laneList());
				continue;
			}
			bool notes = (s.lanes[a].kind == LANE_NOTE || s.lanes[a].kind == LANE_REF) && (s.lanes[b].kind == LANE_NOTE || s.lanes[b].kind == LANE_REF);
			bool starts = s.lanes[a].kind != LANE_CV && s.lanes[a].kind != LANE_GATE && s.lanes[b].kind != LANE_CV && s.lanes[b].kind != LANE_GATE;
			if (kind == "counter" && !notes)
				error(pairLines[i].line, "counter compares two note or ref lanes");
			else if (kind == "line" && !starts)
				error(pairLines[i].line, "line compares drum, trig, note or ref lanes");
			else if (kind == "counter")
				s.counterPairs.push_back(std::make_pair(a, b));
			else
				s.linePairs.push_back(std::make_pair(a, b));
		}
	}

	// ----- pass 2: event lines -----

	void eventLine(int line, const std::string& raw) {
		size_t equals = raw.find('=');
		std::string left = trim(equals == std::string::npos ? raw : raw.substr(0, equals));
		std::string right = equals == std::string::npos ? "" : trim(raw.substr(equals + 1));
		std::vector<std::string> w = words(left);
		if (w.empty()) {
			error(line, "the line has no lane name before =");
			return;
		}
		Event event;
		event.line = line;
		event.lane = s.findLane(lower(w[0]));
		if (event.lane < 0) {
			error(line, "there is no lane \"" + w[0] + "\", and it is not a word of the language. Lanes: " + laneList());
			return;
		}
		if (s.form.empty())
			return;
		w.erase(w.begin());
		if (!parseWhere(line, w, event.where))
			return;
		if (!parseWhat(line, event, right, equals != std::string::npos))
			return;
		const Lane& lane = s.lanes[event.lane];
		if (event.where.none) {
			if (lane.kind == LANE_CV) {
				error(line, "a cv event needs a place, for example: " + lane.name + " song = set 5");
				return;
			}
			if (event.what != WHAT_PATTERN && event.what != WHAT_THEME && event.what != WHAT_CHORDS && event.what != WHAT_COUNTER) {
				error(line, "a line with no place gives the main pattern of the lane, so it needs a pattern after =. To give a place, name a section");
				return;
			}
			if (mainLine[event.lane]) {
				error(line, "the lane \"" + lane.name + "\" already has a main pattern on line " + std::to_string(mainLine[event.lane]));
				return;
			}
			mainLine[event.lane] = line;
			mainEvents[event.lane] = event;
			s.lanes[event.lane].hasMain = true;
			return;
		}
		std::vector<Span> spans;
		if (!resolve(line, event.where, spans))
			return;
		int order = line;
		for (size_t i = 0; i < spans.size(); ++i) {
			Occurrence occurrence;
			occurrence.lane = event.lane;
			occurrence.line = line;
			occurrence.a = spans[i].a;
			occurrence.b = spans[i].b;
			occurrence.whole = spans[i].whole;
			occurrence.total = (int) spans.size();
			occurrence.label = event.label;
			if (lane.kind == LANE_CV) {
				if (!addCv(event, spans[i], order))
					return;
			}
			else {
				Claim claim;
				claim.priority = order;
				claim.a = spans[i].a;
				claim.b = spans[i].b;
				claim.line = line;
				if (!fill(event, claim))
					return;
				occurrence.b = claim.b;
				claims[event.lane].push_back(claim);
			}
			s.occurrences.push_back(occurrence);
		}
	}

	bool parseRange(const std::string& text, double& from, double& to, bool& range) {
		size_t dots = text.find("..");
		range = dots != std::string::npos;
		if (!range) {
			if (!parseNumber(text, from))
				return false;
			to = from;
			return true;
		}
		return parseNumber(text.substr(0, dots), from) && parseNumber(text.substr(dots + 2), to);
	}

	bool parseWhere(int line, const std::vector<std::string>& w, Where& where) {
		const std::string help = "A place looks like this: verse | verse#2 | verse bar 3 | verse bar 3..4 | verse bar -1 | verse bar 2 beat 3.5 | before chorus 2 bars | song bar 17";
		if (w.empty())
			return true;
		where.none = false;
		size_t i = 0;
		std::string first = lower(w[0]);
		if (first == "before") {
			where.before = true;
			i = 1;
		}
		if (i >= w.size()) {
			error(line, "before needs a section, for example: before chorus 2 bars");
			return false;
		}
		std::string target = lower(w[i++]);
		size_t hash = target.find('#');
		if (hash != std::string::npos) {
			if (!parseInt(target.substr(hash + 1), where.occurrence) || where.occurrence < 1) {
				error(line, "cannot read \"" + target + "\". Use a number after #, for example: chorus#2");
				return false;
			}
			target = target.substr(0, hash);
		}
		if (target == "song" && !where.before && where.occurrence == 0)
			where.song = true;
		else {
			where.section = s.findSection(target);
			if (where.section < 0) {
				error(line, "there is no section \"" + target + "\". Sections: " + sectionList() + ". " + help);
				return false;
			}
		}
		if (where.before) {
			std::string unit = i + 1 < w.size() ? lower(w[i + 1]) : "";
			bool bars = unit == "bar" || unit == "bars";
			bool beats = unit == "beat" || unit == "beats";
			if (i + 2 != w.size() || !parseNumber(w[i], where.amount) || where.amount <= 0.0 || (!bars && !beats)) {
				error(line, "before needs a length, for example: before chorus 2 bars, or: before chorus 2 beats");
				return false;
			}
			where.amountBars = bars;
			return true;
		}
		while (i < w.size()) {
			std::string key = lower(w[i]);
			if (i + 1 >= w.size()) {
				error(line, "cannot read \"" + w[i] + "\" at the end of the place. " + help);
				return false;
			}
			double from = 0.0;
			double to = 0.0;
			bool range = false;
			if ((key == "bar" || key == "bars") && !where.hasBar && !where.hasBeat && parseRange(w[i + 1], from, to, range)
					&& from == std::floor(from) && to == std::floor(to) && from != 0.0 && to != 0.0) {
				where.hasBar = true;
				where.bar0 = (int) from;
				where.bar1 = (int) to;
			}
			else if ((key == "beat" || key == "beats") && !where.hasBeat && parseRange(w[i + 1], from, to, range) && from >= 1.0 && to >= from) {
				where.hasBeat = true;
				where.beatRange = range;
				where.beat0 = from;
				where.beat1 = to;
			}
			else {
				error(line, "cannot read \"" + w[i] + " " + w[i + 1] + "\". " + help);
				return false;
			}
			i += 2;
		}
		if (where.hasBeat && where.hasBar && where.bar0 != where.bar1) {
			error(line, "a beat goes with one bar, not with a range of bars. For example: verse bar 4 beat 3");
			return false;
		}
		return true;
	}

	// The spans of a place, one for each time that the section plays.
	bool resolve(int line, const Where& where, std::vector<Span>& spans) {
		const double bar = s.barBeats();
		std::vector<Entry> targets;
		if (where.song) {
			Entry all;
			all.start = 0.0;
			all.end = s.length;
			targets.push_back(all);
		}
		else {
			for (size_t i = 0; i < s.form.size(); ++i)
				if (s.form[i].section == where.section && (where.occurrence == 0 || where.occurrence == s.form[i].occurrence))
					targets.push_back(s.form[i]);
			if (targets.empty()) {
				const std::string name = s.sections[where.section].name;
				if (where.occurrence > 0)
					error(line, "the section \"" + name + "\" does not play " + std::to_string(where.occurrence) + " times in the form");
				else
					warn(line, "the section \"" + name + "\" is not in the form, so this line does nothing");
				return where.occurrence == 0;
			}
		}
		for (size_t i = 0; i < targets.size(); ++i) {
			const Entry& entry = targets[i];
			Span span;
			if (where.before) {
				span.b = entry.start;
				span.a = span.b - where.amount * (where.amountBars ? bar : 1.0);
				if (span.b <= EPS) {
					warn(line, "nothing is before the start of the song, so this line does nothing there");
					continue;
				}
				if (span.a < 0.0) {
					warn(line, "the span starts before the song. It is cut at the start of the song");
					span.a = 0.0;
				}
				spans.push_back(span);
				continue;
			}
			span.a = entry.start;
			span.b = entry.end;
			span.whole = !where.song && !where.hasBar && !where.hasBeat;
			int count = (int) std::ceil((entry.end - entry.start) / bar - EPS);
			if (where.hasBar) {
				int b0 = where.bar0 > 0 ? where.bar0 - 1 : count + where.bar0;
				int b1 = where.bar1 > 0 ? where.bar1 - 1 : count + where.bar1;
				if (b0 < 0 || b0 >= count || b1 < b0 || b1 >= count) {
					error(line, std::string(where.song ? "the song" : "the section \"" + s.sections[where.section].name + "\"")
						+ " has " + std::to_string(count) + " bars, so this bar or range is not in it");
					return false;
				}
				span.a = entry.start + b0 * bar;
				span.b = std::min(entry.end, entry.start + (b1 + 1) * bar);
				span.whole = span.whole || (!where.song && !where.hasBeat && b0 == 0 && b1 == count - 1);
			}
			if (where.hasBeat) {
				double barStart = span.a;
				double barEnd = std::min(entry.end, barStart + bar);
				span.a = barStart + where.beat0 - 1.0;
				span.b = where.beatRange ? barStart + where.beat1 : span.a;
				if (span.a >= barEnd - EPS || span.b > barEnd + EPS) {
					error(line, "the beat is not in the bar. A bar has " + number(barEnd - barStart) + " beats, and the last possible start is before beat "
						+ number(barEnd - barStart + 1.0));
					return false;
				}
			}
			spans.push_back(span);
		}
		return true;
	}

	bool parseWhat(int line, Event& event, const std::string& right, bool hasEquals) {
		const Lane& lane = s.lanes[event.lane];
		if (!hasEquals) {
			if (lane.kind != LANE_TRIG && lane.kind != LANE_GATE) {
				error(line, "this line needs = and then what to play. " + whatHelp(lane.kind));
				return false;
			}
			event.what = WHAT_PLAIN;
			event.label = lane.kind == LANE_TRIG ? "hit" : "on";
			return true;
		}
		std::vector<std::string> w = words(right);
		if (w.empty()) {
			error(line, "nothing is after =. " + whatHelp(lane.kind));
			return false;
		}
		std::string first = lower(w[0]);
		if (first == "on" || first == "off") {
			if (w.size() != 1 || lane.kind == LANE_CV || (first == "on" && lane.kind != LANE_GATE)) {
				error(line, "\"" + first + "\" is not possible here. " + whatHelp(lane.kind));
				return false;
			}
			event.what = first == "on" ? WHAT_ON : WHAT_OFF;
			event.label = first;
			return true;
		}
		if (first == "set" || first == "hold" || first == "ramp") {
			if (lane.kind != LANE_CV) {
				error(line, "\"" + first + "\" is for cv lanes. " + whatHelp(lane.kind));
				return false;
			}
			std::vector<double> values;
			bool curveGiven = false;
			for (size_t i = 1; i < w.size(); ++i) {
				std::string word = lower(w[i]);
				double v = 0.0;
				if (word == "->" || word == ">" || word == "to")
					continue;
				if (parseValue(w[i], v))
					values.push_back(v);
				else if (first == "ramp" && !curveGiven && (word == "lin" || word == "exp" || word == "log" || word == "smooth")) {
					event.curve = word == "exp" ? CURVE_EXP : word == "log" ? CURVE_LOG : word == "smooth" ? CURVE_SMOOTH : CURVE_LIN;
					curveGiven = true;
				}
				else {
					error(line, "cannot read \"" + w[i] + "\". A value is in volts from -10 to 10, or a percentage such as 50%, or a slot such as s3. " + whatHelp(LANE_CV));
					return false;
				}
			}
			if (first == "ramp") {
				if (values.size() != 1 && values.size() != 2) {
					error(line, "ramp needs one or two values, for example: ramp 0 8 exp (from 0 V to 8 V), or: ramp 8 (from the value at that moment to 8 V)");
					return false;
				}
				event.what = WHAT_RAMP;
				event.fromCurrent = values.size() == 1;
				event.v0 = values[0];
				event.v1 = values[values.size() - 1];
				event.label = event.fromCurrent ? "ramp to " + number(event.v1) + " V" : "ramp " + number(event.v0) + " to " + number(event.v1) + " V";
				return true;
			}
			if (values.size() != 1) {
				error(line, first + " needs one value, for example: " + first + " 5");
				return false;
			}
			event.what = first == "set" ? WHAT_SET : WHAT_HOLD;
			event.v0 = event.v1 = values[0];
			event.label = first + " " + number(values[0]) + " V";
			return true;
		}
		const bool melody = lane.kind == LANE_NOTE || lane.kind == LANE_REF;
		if (s.findTheme(first) >= 0 || first == "chords" || first == "roots" || first == "against") {
			if (!melody) {
				error(line, "a theme, the chords and a counter-melody play on a note lane or a ref lane. \"" + lane.name + "\" is not one of these");
				return false;
			}
			if (first == "against")
				return parseCounter(line, event, w);
			if (first == "chords" || first == "roots")
				return parseChordUse(line, event, w, right);
			return parseThemeUse(line, event, w);
		}
		event.what = WHAT_PATTERN;
		event.label = "pattern";
		return parsePattern(line, lane, right, event.pattern);
	}

	// ----- themes, chords, counter-melodies: reading -----

	static bool noteLike(const std::string& name) {
		// "a3", "c#2", "bb1": a note name in small letters. As a theme name it is easy to read it incorrectly.
		size_t i = 1;
		if (name.empty() || name[0] < 'a' || name[0] > 'g')
			return false;
		if (i < name.size() && (name[i] == '#' || name[i] == 'b'))
			i++;
		if (i >= name.size())
			return false;
		for (; i < name.size(); ++i)
			if (!std::isdigit((unsigned char) name[i]))
				return false;
		return true;
	}

	// A lane that reads the notes of a theme or a chord line: octave 3, the same as Hosking.
	static Lane readerLane(LaneKind kind) {
		Lane lane;
		lane.kind = kind;
		lane.octave = 3;
		lane.len = 1.0;
		return lane;
	}

	void themeLine(int line, const std::string& raw) {
		const std::string help = "A theme line looks like this: theme main = | 1 . 3 5 | 4 - 2 . |  or: theme main = /4 1 . 3 5 . 4 - 2  or: theme main = gen seed 7 bars 2  or: theme main = hosking seed 5000 steps 16 dens 12";
		size_t equals = raw.find('=');
		std::vector<std::string> left = words(equals == std::string::npos ? raw : raw.substr(0, equals));
		std::string right = equals == std::string::npos ? "" : trim(raw.substr(equals + 1));
		if (left.size() != 2 || right.empty()) {
			error(line, help);
			return;
		}
		Theme theme;
		theme.line = line;
		theme.name = lower(left[1]);
		if (!isName(theme.name) || isKeyword(theme.name) || noteLike(theme.name)) {
			error(line, "\"" + left[1] + "\" cannot be a theme name. Use letters, digits and _, start with a letter, and do not use a word of the language or a note name");
			return;
		}
		if (s.findTheme(theme.name) >= 0 || s.findLane(theme.name) >= 0 || s.findSection(theme.name) >= 0) {
			error(line, "the name \"" + theme.name + "\" is already in use by a theme, a lane or a section");
			return;
		}
		const Scale scale = s.scaleOf();
		std::vector<std::string> w = words(right);
		if (lower(w[0]) == "hosking") {
			hosking::TrackSettings track;
			track.variation = 0.0;
			int perBeat = 4;
			for (size_t i = 1; i < w.size(); i += 2) {
				const std::string key = lower(w[i]);
				double v = 0.0;
				const bool number = i + 1 < w.size() && parseNumber(w[i + 1], v);
				const bool whole = number && v == std::floor(v);
				if (key == "seed" && whole && v >= hosking::MIN_SEED && v <= hosking::MAX_SEED)
					track.seed = (int) v;
				else if (key == "steps" && whole && v >= 1 && v <= hosking::MAX_STEPS)
					track.steps = (int) v;
				else if (key == "dens" && number && v >= 0 && v <= 20)
					track.density = v / 20.0;
				else if (key == "diff" && number && v >= -20 && v <= 20)
					track.difference = v / 20.0;
				else if (key == "ar" && number && v >= -18 && v <= 18)
					track.ar = v / 20.0;
				else if (key == "disp" && number && v >= 0 && v <= 20)
					track.dispersion = v / 20.0;
				else if (key == "transpose" && whole && v >= hosking::MIN_TRANSPOSE && v <= hosking::MAX_TRANSPOSE)
					track.transpose = (int) v;
				else if (key == "shift" && whole && v >= hosking::MIN_SHIFT && v <= hosking::MAX_SHIFT)
					track.shift = (int) v;
				else if (key == "per" && whole && v >= 1 && v <= 48)
					perBeat = (int) v;
				else {
					error(line, "cannot read \"" + w[i] + (i + 1 < w.size() ? " " + w[i + 1] : "") + "\". A Hosking theme takes: seed 0-10000, steps 1-64, "
						"dens 0-20, diff -20 to 20, ar -18 to 18, disp 0-20, transpose -7 to 7, shift -8 to 8, per 1-48 (steps for each beat). "
						"The numbers are the Rack parameter values of a Hosking track");
					return;
				}
			}
			theme.phrase = hoskingPhrase(scale, track, perBeat);
			theme.source = lower(right);
		}
		else if (lower(w[0]) == "gen") {
			int seed = 1;
			int bars = 2;
			for (size_t i = 1; i < w.size(); i += 2) {
				const std::string key = lower(w[i]);
				int n = 0;
				double v = 0.0;
				if (i + 1 < w.size() && key == "seed" && parseNumber(w[i + 1], v) && v == std::floor(v) && v >= 0.0 && v <= 2000000000.0)
					seed = (int) v;
				else if (i + 1 < w.size() && key == "bars" && parseInt(w[i + 1], n) && (n == 1 || n == 2 || n == 4))
					bars = n;
				else {
					error(line, "cannot read \"" + w[i] + (i + 1 < w.size() ? " " + w[i + 1] : "") + "\". A generated theme takes: seed 0-2000000000, bars 1, 2 or 4. "
						"Example: theme main = gen seed 7 bars 2");
					return;
				}
			}
			const GeneratedTheme made = generateTheme(seed, bars);
			if (!made.ok) {
				error(line, "seed " + std::to_string(seed) + " gives no theme. Use a different seed");
				return;
			}
			if (scale.intervals().size() != 7)
				warn(line, "a generated theme is made for a scale of seven notes. In this scale its first note and its last note are not the notes that the generator planned. Listen to it, or use a scale of seven notes");
			if (std::fabs(s.barBeats() - 4.0) > 1e-9)
				warn(line, "a generated theme has bars of 4 beats. The bars of this song have a different length, so the theme does not agree with the bar lines");
			theme.phrase = made.phrase;
			theme.source = "gen seed " + std::to_string(seed) + " bars " + std::to_string(bars) + ", form " + made.form + ", ending " + made.ending;
		}
		else {
			Pattern pattern;
			const Lane reader = readerLane(LANE_NOTE);
			if (!parsePattern(line, reader, right, pattern))
				return;
			if (pattern.mode == MODE_SPAN) {
				error(line, "a theme needs its length. Start the notes with | for bars, or with /4 for four steps for each beat. " + help);
				return;
			}
			Phrase& p = theme.phrase;
			const double bar = s.barBeats();
			p.grid = pattern.mode == MODE_STEPS ? 1.0 / pattern.perBeat : bar;
			bool open = false;
			for (size_t g = 0; g < pattern.groups.size(); ++g) {
				const std::vector<std::string>& group = pattern.groups[g];
				const double d = pattern.mode == MODE_STEPS ? 1.0 / pattern.perBeat : bar / group.size();
				p.grid = std::min(p.grid, d);
				for (size_t k = 0; k < group.size(); ++k) {
					const std::string& token = group[k];
					const double at = p.length + k * d;
					if (token == "-") {
						if (open)
							p.notes.back().dur = at + d - p.notes.back().t;
						continue;
					}
					open = false;
					if (token == ".")
						continue;
					std::vector<int> midi;
					std::string reason;
					if (!noteToken(reader, token, midi, reason)) {
						error(line, "cannot read the step \"" + token + "\": " + reason);
						return;
					}
					if (midi.size() != 1) {
						error(line, "a theme is one melody, so a step cannot be a chord (\"" + token + "\"). For chords, use a chords line");
						return;
					}
					PNote note;
					note.t = at;
					note.dur = d;
					scale.degreeOf(midi[0] - (48 + s.root), note.degree, note.accidental);
					p.notes.push_back(note);
					open = true;
				}
				p.length += pattern.mode == MODE_STEPS ? group.size() * d : bar;
			}
			theme.source = "written";
		}
		if (theme.phrase.notes.empty()) {
			error(line, "the theme \"" + theme.name + "\" has no notes");
			return;
		}
		s.themes.push_back(theme);
	}

	// A length in beats: "2", "2 beats", "1 bar", "2 bars". `i` is at the number and goes to the last word of the length.
	bool parseLength(const std::vector<std::string>& w, size_t& i, double& beats) {
		if (i >= w.size() || !parseNumber(w[i], beats) || beats <= 0.0)
			return false;
		if (i + 1 < w.size()) {
			const std::string unit = lower(w[i + 1]);
			if (unit == "bar" || unit == "bars") {
				beats *= s.barBeats();
				i++;
			}
			else if (unit == "beat" || unit == "beats")
				i++;
		}
		return beats <= 4096.0;
	}

	static const char* formHelp() {
		return "After the name of the theme, these words change it: up 2 | down 3 | octave 1 | invert | reverse | shift 2 (steps later) | "
			"delay 2 beats | slow 2 | fast 2 | head 1 bar | tail 2 beats | loop 2 bars | thin 50 | end 1 | vary 2 seed 5 | follow | fit | roots";
	}

	bool parseThemeUse(int line, Event& event, const std::vector<std::string>& w) {
		event.what = WHAT_THEME;
		event.theme = s.findTheme(lower(w[0]));
		const int size = s.scaleOf().size();
		for (size_t i = 1; i < w.size(); ++i) {
			const std::string word = lower(w[i]);
			Op op;
			int n = 0;
			double v = 0.0;
			const bool hasInt = i + 1 < w.size() && parseInt(w[i + 1], n);
			bool good = true;
			if (word == "invert" || word == "reverse") {
				op.kind = word == "invert" ? OP_INVERT : OP_REVERSE;
				event.ops.push_back(op);
			}
			else if (word == "follow")
				event.follow = true;
			else if (word == "fit")
				event.fit = true;
			else if (word == "roots")
				event.roots = true;
			else if ((word == "up" || word == "down") && hasInt && n >= 1 && n <= 28) {
				op.kind = OP_UP;
				op.value = word == "up" ? n : -n;
				event.ops.push_back(op);
				i++;
			}
			else if (word == "octave" && hasInt && n != 0 && n >= -4 && n <= 4) {
				op.kind = OP_OCTAVE;
				op.value = n;
				event.ops.push_back(op);
				i++;
			}
			else if (word == "shift" && hasInt && n != 0 && n >= -64 && n <= 64) {
				op.kind = OP_SHIFT;
				op.value = n;
				event.ops.push_back(op);
				i++;
			}
			else if ((word == "slow" || word == "fast") && hasInt && n >= 2 && n <= 8) {
				op.kind = word == "slow" ? OP_SLOW : OP_FAST;
				op.value = n;
				event.ops.push_back(op);
				i++;
			}
			else if (word == "end" && hasInt && n >= 1 && n <= size) {
				op.kind = OP_END;
				op.value = n;
				event.ops.push_back(op);
				i++;
			}
			else if (word == "thin" && i + 1 < w.size() && parsePercent100(w[i + 1], v) && v >= 1.0 && v <= 95.0) {
				op.kind = OP_THIN;
				op.value = v;
				event.ops.push_back(op);
				i++;
			}
			else if (word == "vary" && hasInt && n >= 1 && n <= 32) {
				op.kind = OP_VARY;
				op.value = n;
				i++;
				if (i + 2 < w.size() && lower(w[i + 1]) == "seed" && parseInt(w[i + 2], n) && n >= 0 && n <= 100000) {
					op.seed = n;
					i += 2;
				}
				event.ops.push_back(op);
			}
			else if (word == "delay" || word == "head" || word == "tail" || word == "loop") {
				size_t at = i + 1;
				good = parseLength(w, at, v);
				if (good) {
					i = at;
					if (word == "delay")
						event.delay = v;
					else {
						op.kind = word == "head" ? OP_HEAD : word == "tail" ? OP_TAIL : OP_LOOP;
						op.value = v;
						event.ops.push_back(op);
					}
				}
			}
			else
				good = false;
			if (!good) {
				error(line, "cannot read \"" + w[i] + (i + 1 < w.size() ? " " + w[i + 1] : "") + "\". " + formHelp());
				return false;
			}
		}
		for (size_t i = 0; i < w.size(); ++i)
			event.form += (i ? " " : "") + lower(w[i]);
		event.label = "theme " + event.form;
		return true;
	}

	// A number of percent, with or without the % mark: "50" and "50%" are 50.
	static bool parsePercent100(std::string text, double& v) {
		if (!text.empty() && text[text.size() - 1] == '%')
			text = text.substr(0, text.size() - 1);
		return parseNumber(text, v);
	}

	bool parseChordUse(int line, Event& event, const std::vector<std::string>& w, const std::string& right) {
		event.what = WHAT_CHORDS;
		event.rootsOnly = lower(w[0]) == "roots";
		event.label = event.rootsOnly ? "chord roots" : "chords";
		const std::string rest = trim(right.substr(w[0].size()));
		if (rest.empty())
			return true;
		if (rest[0] != '|' && rest[0] != '/') {
			error(line, "after \"" + lower(w[0]) + "\" you can give a rhythm of x - and . steps, for example: " + lower(w[0]) + " | x . . x . . x . |  or: " + lower(w[0]) + " /4 x . . x");
			return false;
		}
		event.hasRhythm = true;
		event.label += " with a rhythm";
		const Lane reader = readerLane(LANE_GATE);
		return parsePattern(line, reader, rest, event.pattern);
	}

	bool parseCounter(int line, Event& event, const std::vector<std::string>& w) {
		const std::string help = "A counter-melody line looks like this: alto verse = against lead  with the options: seed 3 | density 40 | rules 1 | per 2";
		event.what = WHAT_COUNTER;
		event.leader = w.size() > 1 ? s.findLane(lower(w[1])) : -1;
		if (event.leader < 0 || event.leader == event.lane
				|| (s.lanes[event.leader].kind != LANE_NOTE && s.lanes[event.leader].kind != LANE_REF)) {
			error(line, "against needs the name of a different note lane or ref lane: the melody that the new melody goes with. " + help);
			return false;
		}
		for (size_t i = 2; i < w.size(); i += 2) {
			const std::string key = lower(w[i]);
			double v = 0.0;
			int n = 0;
			if (i + 1 < w.size() && key == "seed" && parseInt(w[i + 1], n) && n >= 0 && n <= 100000)
				event.seed = n;
			else if (i + 1 < w.size() && key == "density" && parsePercent100(w[i + 1], v) && v >= 5.0 && v <= 100.0)
				event.density = v / 100.0;
			else if (i + 1 < w.size() && key == "rules" && parseNumber(w[i + 1], v) && v >= 0.0 && v <= 3.0)
				event.rules = v;
			else if (i + 1 < w.size() && key == "per" && parseInt(w[i + 1], n) && n >= 1 && n <= 8)
				event.perBeat = n;
			else {
				error(line, "cannot read \"" + w[i] + (i + 1 < w.size() ? " " + w[i + 1] : "") + "\". Options: seed 0-100000, density 5-100 (percent of the steps "
					"that get a note), rules 0-3 (strength of the counterpoint preferences), per 1-8 (steps for each beat). " + help);
				return false;
			}
		}
		event.label = "counter-melody of " + s.lanes[event.leader].name;
		return true;
	}

	// A chord line: chords <where> = <chords>, or: chords <where> = gen seed 3 count 4 bars 1
	void chordLine(int line, const std::string& raw) {
		const std::string help = "A chords line looks like this: chords song = | 1 | 6 | 3 | 7 |  or: chords verse = | 1+3+5+7 . 4 . |  or: chords chorus = gen seed 3 count 4";
		if (s.form.empty())
			return;
		size_t equals = raw.find('=');
		std::vector<std::string> left = words(equals == std::string::npos ? raw : raw.substr(0, equals));
		const std::string right = equals == std::string::npos ? "" : trim(raw.substr(equals + 1));
		left.erase(left.begin());
		Where where;
		if (left.empty() || right.empty()) {
			error(line, "a chords line needs a place and the chords. Use \"song\" for all of the song. " + help);
			return;
		}
		if (!parseWhere(line, left, where))
			return;
		std::vector<Span> spans;
		if (!resolve(line, where, spans))
			return;
		for (size_t i = 0; i < spans.size(); ++i) {
			Claim claim;
			claim.priority = line;
			claim.a = spans[i].a;
			claim.b = spans[i].b;
			claim.line = line;
			if (claim.b - claim.a < EPS) {
				error(line, "chords need a span, but this place is one moment. Use a section, a bar, or a range");
				return;
			}
			if (!fillChords(line, right, claim))
				return;
			chordClaims.push_back(claim);
		}
	}

	// The triad on a degree: the degree, and the notes two and four scale steps above it.
	bool triad(int line, int root, Note& note) {
		const Scale scale = s.scaleOf();
		if (scale.size() != 7) {
			error(line, "a chord from one number needs a scale with seven notes. In this scale, write the notes of each chord, for example: 1+3+5");
			return false;
		}
		note.root = hosking::positiveModulo(root, 7);
		note.folded = true;
		note.midi.clear();
		for (int k = 0; k <= 4; k += 2)
			note.midi.push_back(48 + s.root + scale.semis(note.root + k));
		return true;
	}

	bool fillChords(int line, const std::string& right, Claim& claim) {
		const double bar = s.barBeats();
		const Scale scale = s.scaleOf();
		std::vector<std::string> w = words(right);
		if (lower(w[0]) == "gen") {
			int seed = 1;
			int count = 4;
			int start = 1;
			double length = bar;
			for (size_t i = 1; i < w.size(); i += 2) {
				const std::string key = lower(w[i]);
				int n = 0;
				double v = 0.0;
				if (i + 1 < w.size() && key == "seed" && parseInt(w[i + 1], n) && n >= 0 && n <= 100000)
					seed = n;
				else if (i + 1 < w.size() && key == "count" && parseInt(w[i + 1], n) && n >= 1 && n <= 16)
					count = n;
				else if (i + 1 < w.size() && key == "start" && parseInt(w[i + 1], n) && n >= 1 && n <= 7)
					start = n;
				else if (i + 1 < w.size() && key == "bars" && parseNumber(w[i + 1], v) && v > 0.0 && v <= 64.0)
					length = v * bar;
				else {
					error(line, "cannot read \"" + w[i] + (i + 1 < w.size() ? " " + w[i + 1] : "") + "\". Generated chords take: seed 0-100000, "
						"count 1-16 (the number of chords), bars (the length of each chord, 1 if not given), start 1-7 (the first chord)");
					return false;
				}
			}
			if (scale.size() != 7) {
				error(line, "generated chords need a scale with seven notes. In this scale, write the notes of each chord, for example: 1+3+5");
				return false;
			}
			const std::vector<int> roots = generateChords(scale, seed, count, start - 1);
			for (int k = 0; claim.a + k * length < claim.b - EPS; ++k) {
				Note note;
				if (!triad(line, roots[k % roots.size()], note))
					return false;
				note.on = claim.a + k * length;
				note.off = std::min(claim.b, note.on + length);
				claim.notes.push_back(note);
			}
			return true;
		}
		Pattern pattern;
		const Lane reader = readerLane(LANE_NOTE);
		if (!parsePattern(line, reader, right, pattern))
			return false;
		std::vector<Step> steps;
		if (!makeSteps(line, pattern, claim.a, claim.b, steps))
			return false;
		for (size_t i = 0; i < steps.size(); ++i) {
			const std::string& token = steps[i].token;
			// A chord continues until the next chord.
			if (isRest(token)) {
				if (!claim.notes.empty() && std::fabs(claim.notes.back().off - steps[i].t) < EPS)
					claim.notes.back().off = steps[i].t + steps[i].dur;
				continue;
			}
			Note note;
			int degree = 0;
			if (parseInt(token, degree)) {
				if (degree < 1 || degree > 7) {
					error(line, "a chord from one number is the triad on that degree of the scale, from 1 to 7. \"" + token + "\" is not possible");
					return false;
				}
				if (!triad(line, degree - 1, note))
					return false;
			}
			else {
				std::string reason;
				if (!noteToken(reader, token, note.midi, reason)) {
					error(line, "cannot read the chord \"" + token + "\": " + reason + ". A chord is one number (4 = the triad on degree 4) or its notes (1+3+5+7)");
					return false;
				}
				int accidental = 0;
				scale.degreeOf(note.midi[0] - (48 + s.root), degree, accidental);
				note.root = hosking::positiveModulo(degree, scale.size());
			}
			note.on = steps[i].t;
			note.off = steps[i].t + steps[i].dur;
			claim.notes.push_back(note);
		}
		return true;
	}

	static std::string whatHelp(LaneKind kind) {
		switch (kind) {
			case LANE_CV: return "A cv lane takes: set 5 | ramp 0 8 exp | ramp 8 | hold 10 | a pattern of values";
			case LANE_TRIG: return "A trig lane takes: nothing (one trigger) | a pattern of x and . | off";
			case LANE_GATE: return "A gate lane takes: on | off | a pattern of x - and .";
			case LANE_DRUM: return "A drum lane takes: a pattern of X o g . or velocities 1-127 | off";
			default: return "A note lane takes: a pattern of degrees (1 5, 3b 1'), note names (C3 F#2), chords (1+3+5), . for a rest and - for a tie | off | "
				"the name of a theme | chords | roots | against <lane>";
		}
	}

	// Splits "X.X.o.g." into single steps for drum, trig and gate lanes, and "...." or "--" for all lanes.
	static void addToken(LaneKind kind, const std::string& token, std::vector<std::string>& out) {
		bool compact = token.size() > 1;
		const char* allowed = (kind == LANE_DRUM || kind == LANE_TRIG || kind == LANE_GATE) ? "XxOoGg.-" : ".-";
		for (size_t i = 0; compact && i < token.size(); ++i)
			compact = std::strchr(allowed, token[i]) != NULL;
		if (!compact) {
			out.push_back(token);
			return;
		}
		for (size_t i = 0; i < token.size(); ++i)
			out.push_back(std::string(1, token[i]));
	}

	bool parsePattern(int line, const Lane& lane, const std::string& right, Pattern& pattern) {
		if (right[0] == '|') {
			pattern.mode = MODE_BARS;
			size_t pos = 1;
			while (pos <= right.size()) {
				size_t end = right.find('|', pos);
				bool last = end == std::string::npos;
				if (last)
					end = right.size();
				std::vector<std::string> w = words(right.substr(pos, end - pos));
				std::vector<std::string> group;
				for (size_t i = 0; i < w.size(); ++i)
					addToken(lane.kind, w[i], group);
				if (!group.empty())
					pattern.groups.push_back(group);
				else if (!last) {
					error(line, "there is an empty bar between two | marks. Write . for a silent bar");
					return false;
				}
				pos = end + 1;
			}
			if (pattern.groups.empty()) {
				error(line, "the pattern has no steps");
				return false;
			}
			return true;
		}
		std::vector<std::string> w = words(right);
		size_t first = 0;
		if (w[0][0] == '/') {
			int n = 0;
			if (!parseInt(w[0].substr(1), n) || n < 1 || n > 48) {
				error(line, "cannot read \"" + w[0] + "\". /4 means four steps for each beat");
				return false;
			}
			pattern.mode = MODE_STEPS;
			pattern.perBeat = n;
			first = 1;
		}
		std::vector<std::string> group;
		for (size_t i = first; i < w.size(); ++i) {
			if (w[i].find('|') != std::string::npos) {
				error(line, "a pattern with | marks must start with |");
				return false;
			}
			addToken(lane.kind, w[i], group);
		}
		if (group.empty()) {
			error(line, "the pattern has no steps");
			return false;
		}
		pattern.groups.push_back(group);
		return true;
	}

	// The steps of a pattern in a span.
	bool makeSteps(int line, const Pattern& pattern, double a, double b, std::vector<Step>& steps) {
		const double bar = s.barBeats();
		if (pattern.mode == MODE_SPAN) {
			const std::vector<std::string>& group = pattern.groups[0];
			if (b - a < EPS) {
				if (group.size() != 1) {
					error(line, "a pattern needs a span, but this place is one moment. Use a bar or a range, for example: bar 4, or: bar 4 beat 3..4");
					return false;
				}
				Step step;
				step.t = a;
				step.token = group[0];
				steps.push_back(step);
				return true;
			}
			double d = (b - a) / group.size();
			for (size_t i = 0; i < group.size(); ++i) {
				Step step;
				step.t = a + i * d;
				step.dur = d;
				step.token = group[i];
				steps.push_back(step);
			}
			return true;
		}
		if (b - a < EPS) {
			error(line, "a pattern needs a span, but this place is one moment. Use a bar or a range, for example: bar 4, or: bar 4 beat 3..4");
			return false;
		}
		if (pattern.mode == MODE_STEPS) {
			const std::vector<std::string>& group = pattern.groups[0];
			double d = 1.0 / pattern.perBeat;
			for (int k = 0; a + k * d < b - EPS; ++k) {
				Step step;
				step.t = a + k * d;
				step.dur = std::min(d, b - step.t);
				step.token = group[k % group.size()];
				steps.push_back(step);
			}
			return true;
		}
		for (int i = 0; a + i * bar < b - EPS; ++i) {
			const std::vector<std::string>& group = pattern.groups[i % pattern.groups.size()];
			double d = bar / group.size();
			for (size_t k = 0; k < group.size(); ++k) {
				Step step;
				step.t = a + i * bar + k * d;
				if (step.t >= b - EPS)
					break;
				step.dur = std::min(d, b - step.t);
				step.token = group[k];
				steps.push_back(step);
			}
		}
		if (pattern.groups.size() * bar > b - a + EPS)
			warn(line, "the pattern has " + std::to_string(pattern.groups.size()) + " bars, but the place has only " + number((b - a) / bar) + ". The end of the pattern does not play");
		return true;
	}

	static bool isRest(const std::string& token) {
		return token == "." || token == "-";
	}

	// 1 = hit, 0 = no hit, -1 = error.
	int drumToken(const std::string& token, int& velocity) {
		if (isRest(token))
			return 0;
		if (token == "X" || token == "x")
			velocity = 100;
		else if (token == "O" || token == "o")
			velocity = 70;
		else if (token == "G" || token == "g")
			velocity = 32;
		else if (!parseInt(token, velocity) || velocity < 1 || velocity > 127)
			return -1;
		return 1;
	}

	// One note or chord. Returns false, with a reason, if the token is not a note.
	bool noteToken(const Lane& lane, const std::string& token, std::vector<int>& midi, std::string& reason) {
		const std::vector<int>& intervals = hosking::scaleDefinitions()[s.scale].intervals;
		const int size = (int) intervals.size();
		size_t pos = 0;
		while (pos <= token.size()) {
			size_t end = token.find('+', pos);
			if (end == std::string::npos)
				end = token.size();
			std::string part = token.substr(pos, end - pos);
			pos = end + 1;
			if (part.empty()) {
				reason = "a chord looks like this: 1+3+5";
				return false;
			}
			int note = 0;
			size_t i = 0;
			if (std::isdigit((unsigned char) part[0])) {
				int degree = 0;
				while (i < part.size() && std::isdigit((unsigned char) part[i]))
					degree = degree * 10 + (part[i++] - '0');
				if (degree < 1 || degree > 64) {
					reason = "a degree starts at 1 (the root note of the key)";
					return false;
				}
				int accidental = 0;
				if (i < part.size() && (part[i] == '#' || part[i] == 'b'))
					accidental = part[i++] == '#' ? 1 : -1;
				int octave = 0;
				while (i < part.size() && (part[i] == '\'' || part[i] == ','))
					octave += part[i++] == '\'' ? 1 : -1;
				if (i != part.size()) {
					reason = "a degree looks like this: 1  5,  3b  1'  (number, then # or b, then ' for an octave up or , for an octave down)";
					return false;
				}
				note = 12 * (lane.octave + 1 + octave) + s.root + 12 * ((degree - 1) / size) + intervals[(degree - 1) % size] + accidental;
			}
			else if (part[0] >= 'A' && part[0] <= 'G') {
				static const int semis[] = {9, 11, 0, 2, 4, 5, 7};
				note = semis[part[0] - 'A'];
				i = 1;
				if (i < part.size() && (part[i] == '#' || part[i] == 'b'))
					note += part[i++] == '#' ? 1 : -1;
				int octave = 0;
				if (!parseInt(part.substr(i), octave) || octave < -1 || octave > 9) {
					reason = "a note name needs an octave number, for example: C3 or F#2";
					return false;
				}
				note += 12 * (octave + 1);
			}
			else {
				reason = part[0] >= 'a' && part[0] <= 'g'
					? "write note names with a capital letter (B3). For a flat third degree, write 3b"
					: "a note is a degree (1 5, 3b 1'), a note name (C3 F#2), a chord (1+3+5), . for a rest, or - for a tie";
				return false;
			}
			if (note < 0 || note > 127) {
				reason = "the note is outside the MIDI range";
				return false;
			}
			midi.push_back(note);
		}
		if ((int) midi.size() > MAX_CHANNELS) {
			reason = "a chord can have 16 notes at most";
			return false;
		}
		return true;
	}

	// Fills a claim with what the event plays in the span of the claim.
	bool fill(const Event& event, Claim& claim) {
		const Lane& lane = s.lanes[event.lane];
		const int line = event.line;
		const bool span = claim.b - claim.a > EPS;
		if (event.what == WHAT_THEME || event.what == WHAT_CHORDS || event.what == WHAT_COUNTER) {
			if (!span) {
				error(line, "this needs a span, but the place is one moment. Use a section, a bar, or a range, for example: bar 4, or: bar 4 beat 3..4");
				return false;
			}
			claim.late = true;
			claim.event = event;
			return true;
		}
		if (event.what == WHAT_OFF) {
			if (!span) {
				error(line, "off needs a span, but this place is one moment. Use a bar or a range, for example: bar 4, or for one beat: bar 4 beat 3..3");
				return false;
			}
			return true;
		}
		if (event.what == WHAT_PLAIN && lane.kind == LANE_TRIG) {
			Hit hit;
			hit.t = claim.a;
			claim.hits.push_back(hit);
			// One trigger does not silence the main pattern for the rest of the span.
			claim.b = claim.a;
			return true;
		}
		if (event.what == WHAT_PLAIN || event.what == WHAT_ON) {
			if (!span) {
				error(line, "a gate needs a span, but this place is one moment. Use a range, for example: bar 4 beat 3..4, or for one beat: bar 4 beat 3..3");
				return false;
			}
			Interval interval;
			interval.on = claim.a;
			interval.off = claim.b;
			claim.ons.push_back(interval);
			return true;
		}
		if (!span && lane.kind != LANE_TRIG && lane.kind != LANE_DRUM) {
			error(line, "a pattern needs a span, but this place is one moment. Use a bar or a range, for example: bar 4, or: bar 4 beat 3..4");
			return false;
		}
		std::vector<Step> steps;
		if (!makeSteps(line, event.pattern, claim.a, claim.b, steps))
			return false;
		if (lane.kind == LANE_TRIG || lane.kind == LANE_DRUM) {
			for (size_t i = 0; i < steps.size(); ++i) {
				Hit hit;
				hit.t = steps[i].t;
				if (lane.kind == LANE_TRIG) {
					if (isRest(steps[i].token))
						continue;
					if (lower(steps[i].token) != "x") {
						error(line, "cannot read the step \"" + steps[i].token + "\". " + whatHelp(lane.kind));
						return false;
					}
				}
				else {
					int result = drumToken(steps[i].token, hit.velocity);
					if (result < 0) {
						error(line, "cannot read the step \"" + steps[i].token + "\". " + whatHelp(lane.kind));
						return false;
					}
					if (result == 0)
						continue;
				}
				claim.hits.push_back(hit);
			}
			return true;
		}
		if (lane.kind == LANE_GATE) {
			for (size_t i = 0; i < steps.size(); ++i) {
				const std::string token = lower(steps[i].token);
				if (token == "x") {
					Interval interval;
					interval.on = steps[i].t;
					interval.off = steps[i].t + steps[i].dur;
					interval.retrigger = true;
					claim.ons.push_back(interval);
				}
				else if (token == "-") {
					if (!claim.ons.empty() && std::fabs(claim.ons.back().off - steps[i].t) < EPS)
						claim.ons.back().off = steps[i].t + steps[i].dur;
				}
				else if (token != ".") {
					error(line, "cannot read the step \"" + steps[i].token + "\". " + whatHelp(lane.kind));
					return false;
				}
			}
			return true;
		}
		// Note and ref lanes. A tie makes the note before it longer.
		bool open = false;
		double lastStart = 0.0;
		double lastDur = 0.0;
		for (size_t i = 0; i < steps.size(); ++i) {
			const std::string& token = steps[i].token;
			if (token == "-") {
				if (open) {
					lastStart = steps[i].t;
					lastDur = steps[i].dur;
					claim.notes.back().off = lastStart + lastDur * lane.len;
				}
				continue;
			}
			open = false;
			if (token == ".")
				continue;
			Note note;
			std::string reason;
			if (!noteToken(lane, token, note.midi, reason)) {
				error(line, "cannot read the step \"" + token + "\": " + reason);
				return false;
			}
			note.on = steps[i].t;
			note.off = steps[i].t + steps[i].dur * lane.len;
			claim.notes.push_back(note);
			open = true;
		}
		return true;
	}

	bool addCv(const Event& event, const Span& span, int order) {
		const int line = event.line;
		const bool hasSpan = span.b - span.a > EPS;
		std::vector<CvEvent>& list = cvEvents[event.lane];
		if (event.what == WHAT_PATTERN) {
			std::vector<Step> steps;
			if (!makeSteps(line, event.pattern, span.a, span.b, steps))
				return false;
			for (size_t i = 0; i < steps.size(); ++i) {
				if (isRest(steps[i].token))
					continue;
				CvEvent cv;
				if (!parseValue(steps[i].token, cv.v0)) {
					error(line, "cannot read the step \"" + steps[i].token + "\". A value is in volts from -10 to 10, or a percentage such as 50%, or a slot such as s3");
					return false;
				}
				cv.v1 = cv.v0;
				cv.a = cv.b = steps[i].t;
				cv.order = order;
				list.push_back(cv);
			}
			return true;
		}
		if ((event.what == WHAT_RAMP || event.what == WHAT_HOLD) && !hasSpan) {
			error(line, std::string(event.what == WHAT_RAMP ? "ramp" : "hold") + " needs a span, but this place is one moment. Use a section, a bar, or a range");
			return false;
		}
		if (event.what != WHAT_SET && event.what != WHAT_RAMP && event.what != WHAT_HOLD) {
			error(line, whatHelp(LANE_CV));
			return false;
		}
		CvEvent cv;
		cv.a = span.a;
		cv.b = event.what == WHAT_SET ? span.a : span.b;
		cv.what = event.what;
		cv.v0 = event.v0;
		cv.v1 = event.v1;
		cv.fromCurrent = event.fromCurrent;
		cv.curve = event.curve;
		cv.order = order;
		list.push_back(cv);
		return true;
	}

	// ----- build the timeline -----

	static bool hitBefore(const Hit& a, const Hit& b) {
		return a.t < b.t;
	}
	static bool noteBefore(const Note& a, const Note& b) {
		return a.on < b.on;
	}
	static bool intervalBefore(const Interval& a, const Interval& b) {
		return a.on < b.on;
	}
	static bool cvBefore(const CvEvent& a, const CvEvent& b) {
		return a.a < b.a - EPS || (a.a < b.a + EPS && a.order < b.order);
	}

	// The parts of [a, b) that no claim with a higher priority covers.
	static std::vector<std::pair<double, double> > visible(const std::vector<Claim>& all, const Claim& claim) {
		std::vector<std::pair<double, double> > parts;
		parts.push_back(std::make_pair(claim.a, claim.b));
		for (size_t i = 0; i < all.size(); ++i) {
			const Claim& other = all[i];
			if (other.priority <= claim.priority || other.b - other.a < EPS)
				continue;
			std::vector<std::pair<double, double> > next;
			for (size_t k = 0; k < parts.size(); ++k) {
				double a = parts[k].first;
				double b = parts[k].second;
				if (other.b <= a + EPS || other.a >= b - EPS) {
					next.push_back(parts[k]);
					continue;
				}
				if (other.a > a + EPS)
					next.push_back(std::make_pair(a, other.a));
				if (other.b < b - EPS)
					next.push_back(std::make_pair(other.b, b));
			}
			parts.swap(next);
		}
		return parts;
	}

	// True if a moment at `t` of a claim with no length is not below a claim with a higher priority.
	static bool momentVisible(const std::vector<Claim>& all, const Claim& claim, double t) {
		for (size_t i = 0; i < all.size(); ++i) {
			const Claim& other = all[i];
			if (other.priority > claim.priority && other.b - other.a >= EPS && t >= other.a - EPS && t < other.b - EPS)
				return false;
		}
		return true;
	}

	void build() {
		if (s.form.empty())
			return;
		// The main pattern of a lane plays in each section that has the lane in its play list.
		// A gate lane with no main pattern is high in those sections.
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			Lane& lane = s.lanes[l];
			if (lane.kind == LANE_CV)
				continue;
			bool listed = false;
			for (size_t e = 0; e < s.form.size(); ++e) {
				const Section& section = s.sections[s.form[e].section];
				if (std::find(section.play.begin(), section.play.end(), (int) l) == section.play.end())
					continue;
				listed = true;
				Claim claim;
				claim.priority = 0;
				claim.a = s.form[e].start;
				claim.b = s.form[e].end;
				claim.line = mainLine[l];
				if (mainLine[l]) {
					if (!fill(mainEvents[l], claim))
						break;
				}
				else if (lane.kind == LANE_GATE) {
					Interval interval;
					interval.on = claim.a;
					interval.off = claim.b;
					claim.ons.push_back(interval);
				}
				else
					continue;
				claims[l].push_back(claim);
			}
			if (mainLine[l] && !listed)
				warn(mainLine[l], "the main pattern of \"" + lane.name + "\" never plays, because no section has " + lane.name + " after play");
		}

		// The chords first: a form of a theme and a counter-melody can use them.
		buildChords();

		// A lane with a counter-melody waits for the lane that it goes with.
		std::vector<bool> done(s.lanes.size(), false);
		for (size_t pass = 0; pass <= s.lanes.size(); ++pass) {
			bool progress = false;
			for (size_t l = 0; l < s.lanes.size(); ++l) {
				if (done[l])
					continue;
				bool ready = true;
				for (size_t c = 0; c < claims[l].size(); ++c)
					if (claims[l][c].late && claims[l][c].event.what == WHAT_COUNTER && !done[claims[l][c].event.leader])
						ready = false;
				if (!ready)
					continue;
				Lane& lane = s.lanes[l];
				if (lane.shiftMs != 0.0 && !s.tempoGiven)
					warn(lane.line, "a shift in ms needs a tempo line. Without it, the shift is calculated for 120 BPM");
				if (lane.kind == LANE_CV)
					buildCv(lane, cvEvents[l]);
				else {
					for (size_t c = 0; c < claims[l].size(); ++c)
						if (claims[l][c].late)
							fillLate((int) l, claims[l][c]);
					resolveLane(lane, claims[l]);
				}
				done[l] = true;
				progress = true;
			}
			if (!progress)
				break;
		}
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			if (done[l])
				continue;
			for (size_t c = 0; c < claims[l].size(); ++c) {
				if (claims[l][c].late && claims[l][c].event.what == WHAT_COUNTER && !done[claims[l][c].event.leader]) {
					error(claims[l][c].line, "the lane \"" + s.lanes[l].name + "\" waits for the lane \"" + s.lanes[claims[l][c].event.leader].name
						+ "\", and that lane waits for this one. One of the two must have notes that do not come from the other");
					break;
				}
			}
		}
		buildJacks();
	}

	// What a lane plays, from all its claims. A claim with a higher priority covers the claims below it.
	void resolveLane(Lane& lane, const std::vector<Claim>& all) {
		for (size_t c = 0; c < all.size(); ++c) {
			const Claim& claim = all[c];
			if (claim.b - claim.a < EPS) {
				for (size_t i = 0; i < claim.hits.size(); ++i)
					if (momentVisible(all, claim, claim.hits[i].t))
						lane.hits.push_back(claim.hits[i]);
				continue;
			}
			std::vector<std::pair<double, double> > parts = visible(all, claim);
			for (size_t p = 0; p < parts.size(); ++p) {
				const double a = parts[p].first;
				const double b = parts[p].second;
				for (size_t i = 0; i < claim.hits.size(); ++i)
					if (claim.hits[i].t >= a - EPS && claim.hits[i].t < b - EPS)
						lane.hits.push_back(claim.hits[i]);
				for (size_t i = 0; i < claim.notes.size(); ++i) {
					if (claim.notes[i].on < a - EPS || claim.notes[i].on >= b - EPS)
						continue;
					Note note = claim.notes[i];
					note.off = std::min(note.off, b);
					lane.notes.push_back(note);
				}
				for (size_t i = 0; i < claim.ons.size(); ++i) {
					Interval interval = claim.ons[i];
					interval.on = std::max(interval.on, a);
					interval.off = std::min(interval.off, b);
					if (interval.off - interval.on > EPS)
						lane.gates.push_back(interval);
				}
			}
		}
		std::stable_sort(lane.hits.begin(), lane.hits.end(), hitBefore);
		std::stable_sort(lane.notes.begin(), lane.notes.end(), noteBefore);
		std::stable_sort(lane.gates.begin(), lane.gates.end(), intervalBefore);
		// Gates that touch become one gate, unless the second one is a new step of a pattern.
		std::vector<Interval> merged;
		for (size_t i = 0; i < lane.gates.size(); ++i) {
			if (!merged.empty() && !lane.gates[i].retrigger && lane.gates[i].on <= merged.back().off + EPS)
				merged.back().off = std::max(merged.back().off, lane.gates[i].off);
			else
				merged.push_back(lane.gates[i]);
		}
		lane.gates.swap(merged);
		lane.channels = 1;
		for (size_t i = 0; i < lane.notes.size(); ++i)
			lane.channels = std::max(lane.channels, (int) lane.notes[i].midi.size());
	}

	// ----- themes, chords, counter-melodies: the notes -----

	void buildChords() {
		Lane lane = readerLane(LANE_REF);
		resolveLane(lane, chordClaims);
		for (size_t i = 0; i < lane.notes.size(); ++i) {
			const Note& note = lane.notes[i];
			if (note.midi.empty() || note.off - note.on < EPS)
				continue;
			Chord chord;
			chord.a = note.on;
			chord.b = note.off;
			chord.root = std::max(0, note.root);
			chord.midi = note.midi;
			chord.folded = note.folded;
			for (size_t c = 0; c < note.midi.size(); ++c)
				chord.mask |= 1 << hosking::positiveModulo(note.midi[c], 12);
			chord.name = chordName(note.midi[0], note.midi);
			s.chords.push_back(chord);
		}
	}

	// The root of a chord as a degree near the root note of the key: the roots above the middle of the scale go below it.
	static int nearRoot(int root, int size) {
		return root > size / 2 ? root - size : root;
	}

	// The notes of a phrase from `from` to `b`. The phrase plays again and again.
	// `event` gives the words that need the chords (follow, fit, roots). NULL = the phrase with no change.
	void place(const Lane& lane, const Phrase& p, double from, double b, const Event* event, std::vector<Note>& out) {
		const Scale scale = s.scaleOf();
		const int size = scale.size();
		const int base = 12 * (lane.octave + 1) + s.root;
		for (int k = 0; from + k * p.length < b - EPS; ++k) {
			const double start = from + k * p.length;
			for (size_t i = 0; i < p.notes.size(); ++i) {
				const PNote& in = p.notes[i];
				const double on = start + in.t;
				if (on >= b - EPS)
					break;
				int degree = in.degree;
				int accidental = in.accidental;
				const Chord* chord = event ? s.chordAt(on) : NULL;
				if (event && event->roots) {
					degree = chord ? nearRoot(chord->root, size) : 0;
					accidental = 0;
				}
				else if (event && event->follow && chord)
					degree += nearRoot(chord->root, size);
				int midi = base + scale.semis(degree, accidental);
				// fit: a note on a beat, or a long note, moves to the nearest note of the chord.
				if (event && event->fit && !event->roots && chord && (metricStrength(on, s.barBeats()) >= 3 || in.dur >= 1.0 - EPS)
						&& !((chord->mask >> hosking::positiveModulo(midi, 12)) & 1)) {
					static const int tries[] = {-1, 1, -2, 2};
					for (int n = 0; n < 4; ++n) {
						const int other = base + scale.semis(degree + tries[n]);
						if ((chord->mask >> hosking::positiveModulo(other, 12)) & 1) {
							midi = other;
							break;
						}
					}
				}
				if (midi < 0 || midi > 127)
					continue;
				Note note;
				note.on = on;
				note.off = on + in.dur * lane.len;
				note.midi.push_back(midi);
				out.push_back(note);
			}
		}
	}

	// The notes of a chord for a lane.
	std::vector<int> voicing(const Lane& lane, const Chord& chord, bool rootsOnly) const {
		const int base = 12 * (lane.octave + 1) + s.root;
		std::vector<int> out;
		if (rootsOnly) {
			// The root, in the half octave below and the half octave above the root note of the key.
			int semis = hosking::positiveModulo(chord.midi[0] - s.root, 12);
			out.push_back(base + (semis > 6 ? semis - 12 : semis));
			return out;
		}
		for (size_t i = 0; i < chord.midi.size(); ++i) {
			// A chord from one number, or a generated chord: all its notes in the octave above the root note
			// of the key, so the notes move little from chord to chord. A written chord: as written.
			int midi = chord.folded ? base + hosking::positiveModulo(chord.midi[i] - s.root, 12) : chord.midi[i] + 12 * (lane.octave - 3);
			if (midi >= 0 && midi <= 127 && std::find(out.begin(), out.end(), midi) == out.end())
				out.push_back(midi);
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	// Makes the notes of a claim that plays a theme, the chords, or a counter-melody.
	void fillLate(int index, Claim& claim) {
		const Lane& lane = s.lanes[index];
		const Event& event = claim.event;
		const int line = claim.line ? claim.line : event.line;
		const double bar = s.barBeats();
		claim.notes.clear();
		if (event.what == WHAT_THEME) {
			const Theme& theme = s.themes[event.theme];
			const Scale scale = s.scaleOf();
			Phrase p = theme.phrase;
			for (size_t i = 0; i < event.ops.size(); ++i)
				applyOp(p, event.ops[i], scale, bar);
			if (p.notes.empty() || p.length < 1.0 / 64.0) {
				warn(line, "this form of the theme \"" + theme.name + "\" has no notes, or it is shorter than 1/64 beat. Nothing plays here");
				return;
			}
			place(lane, p, claim.a + event.delay, claim.b, &event, claim.notes);
			// The report gets only the parts that a later line does not replace.
			const std::vector<std::pair<double, double> > parts = visible(claims[index], claim);
			if (parts.empty())
				return;
			ThemeUse use;
			use.lane = index;
			use.line = line;
			use.theme = event.theme;
			use.a = parts.front().first;
			use.b = parts.back().second;
			use.form = event.form;
			std::vector<Note> plain;
			place(lane, theme.phrase, claim.a, claim.b, NULL, plain);
			use.plain = (int) plain.size();
			size_t k = 0;
			for (size_t i = 0; i < claim.notes.size(); ++i) {
				bool heard = false;
				for (size_t part = 0; part < parts.size() && !heard; ++part)
					heard = claim.notes[i].on >= parts[part].first - EPS && claim.notes[i].on < parts[part].second - EPS;
				if (!heard)
					continue;
				use.notes++;
				while (k < plain.size() && plain[k].on < claim.notes[i].on - EPS)
					k++;
				if (k < plain.size() && std::fabs(plain[k].on - claim.notes[i].on) < EPS) {
					use.sameStarts++;
					use.sameNotes += plain[k].midi == claim.notes[i].midi ? 1 : 0;
				}
			}
			s.themeUses.push_back(use);
			return;
		}
		if (event.what == WHAT_CHORDS) {
			if (s.chords.empty()) {
				error(line, "the score has no chords, so \"" + std::string(event.rootsOnly ? "roots" : "chords") + "\" has nothing to play. "
					"Add a chords line, for example: chords song = | 1 | 6 | 3 | 7 |");
				return;
			}
			if (!event.hasRhythm) {
				// One note for each chord, for all of its length.
				for (size_t i = 0; i < s.chords.size(); ++i) {
					const Chord& chord = s.chords[i];
					const double on = std::max(chord.a, claim.a);
					const double off = std::min(chord.b, claim.b);
					if (off - on < EPS)
						continue;
					Note note;
					note.on = on;
					note.off = on + (off - on) * lane.len;
					note.midi = voicing(lane, chord, event.rootsOnly);
					if (!note.midi.empty())
						claim.notes.push_back(note);
				}
				return;
			}
			std::vector<Step> steps;
			if (!makeSteps(line, event.pattern, claim.a, claim.b, steps))
				return;
			bool open = false;
			for (size_t i = 0; i < steps.size(); ++i) {
				const std::string token = lower(steps[i].token);
				if (token == "-") {
					if (open)
						claim.notes.back().off = steps[i].t + steps[i].dur * lane.len;
					continue;
				}
				open = false;
				if (token == ".")
					continue;
				if (token != "x") {
					error(line, "cannot read the step \"" + steps[i].token + "\". The rhythm of chords has x for a start, - to hold, and . for silence");
					return;
				}
				const Chord* chord = s.chordAt(steps[i].t);
				if (!chord)
					continue;
				Note note;
				note.on = steps[i].t;
				note.off = steps[i].t + steps[i].dur * lane.len;
				note.midi = voicing(lane, *chord, event.rootsOnly);
				if (note.midi.empty())
					continue;
				claim.notes.push_back(note);
				open = true;
			}
			return;
		}
		// A counter-melody. The other lane is complete at this time.
		const Lane& leader = s.lanes[event.leader];
		std::vector<LineNote> lead;
		for (size_t i = 0; i < leader.notes.size(); ++i) {
			const Note& note = leader.notes[i];
			if (note.on < claim.a - bar - EPS || note.on >= claim.b - EPS || note.midi.empty())
				continue;
			LineNote in;
			in.on = note.on;
			in.off = note.off;
			in.midi = *std::max_element(note.midi.begin(), note.midi.end());
			lead.push_back(in);
		}
		std::vector<ChordSpan> spans;
		for (size_t i = 0; i < s.chords.size(); ++i) {
			ChordSpan span;
			span.a = s.chords[i].a;
			span.b = s.chords[i].b;
			span.mask = s.chords[i].mask;
			span.root = hosking::positiveModulo(s.chords[i].midi[0], 12);
			spans.push_back(span);
		}
		CounterSettings settings;
		settings.seed = event.seed;
		settings.density = event.density;
		settings.rules = event.rules;
		settings.perBeat = event.perBeat;
		settings.bar = bar;
		settings.centre = 12 * (lane.octave + 1) + s.root;
		const std::vector<LineNote> made = generateCounter(lead, spans, s.scaleOf(), claim.a, claim.b, settings);
		if (made.empty())
			warn(line, "the lane \"" + leader.name + "\" has no notes in this place, so there is no counter-melody here");
		for (size_t i = 0; i < made.size(); ++i) {
			Note note;
			note.on = made[i].on;
			note.off = made[i].on + (made[i].off - made[i].on) * lane.len;
			note.midi.push_back(made[i].midi);
			claim.notes.push_back(note);
		}
		if (!visible(claims[index], claim).empty()) {
			CounterUse use;
			use.lane = index;
			use.leader = event.leader;
			use.line = line;
			use.a = claim.a;
			use.b = claim.b;
			use.notes = (int) made.size();
			s.counterUses.push_back(use);
		}
		// The report compares the two lanes.
		const std::pair<int, int> pair = std::make_pair(index, event.leader);
		if (std::find(s.counterPairs.begin(), s.counterPairs.end(), pair) == s.counterPairs.end())
			s.counterPairs.push_back(pair);
	}

	// The voltage of a cv lane. At each moment, the event that started last is in use.
	// A hold is in use only inside its span. After it, the event before it is in use again.
	void buildCv(Lane& lane, std::vector<CvEvent>& events) {
		std::stable_sort(events.begin(), events.end(), cvBefore);
		std::vector<double> times;
		for (size_t i = 0; i < events.size(); ++i) {
			times.push_back(events[i].a);
			if (events[i].what == WHAT_HOLD)
				times.push_back(events[i].b);
		}
		std::sort(times.begin(), times.end());
		double last = -1.0;
		int lastEvent = -2;
		for (size_t k = 0; k < times.size(); ++k) {
			const double t = times[k];
			if (k > 0 && t - last < EPS)
				continue;
			last = t;
			// The value just before this moment, for a ramp that starts from it.
			float before = lane.segs.empty() ? (float) lane.start : lane.segs.back().value(t);
			int active = -1;
			for (int i = (int) events.size() - 1; i >= 0; --i) {
				if (events[i].a > t + EPS)
					continue;
				if (events[i].what == WHAT_HOLD && t >= events[i].b - EPS)
					continue;
				active = i;
				break;
			}
			if (active == lastEvent)
				continue;
			lastEvent = active;
			Segment seg;
			seg.t = t;
			if (active < 0) {
				seg.r0 = seg.r1 = t;
				seg.v0 = seg.v1 = (float) lane.start;
			}
			else {
				CvEvent& event = events[active];
				if (event.what == WHAT_RAMP) {
					if (event.fromCurrent) {
						event.v0 = before;
						event.fromCurrent = false;
					}
					seg.r0 = event.a;
					seg.r1 = event.b;
					seg.v0 = (float) event.v0;
					seg.v1 = (float) event.v1;
					seg.curve = event.curve;
				}
				else {
					seg.r0 = seg.r1 = t;
					seg.v0 = seg.v1 = (float) event.v0;
				}
			}
			lane.segs.push_back(seg);
		}
	}

	static Segment stepSegment(double t, float volts) {
		Segment seg;
		seg.t = seg.r0 = seg.r1 = t;
		seg.v0 = seg.v1 = volts;
		return seg;
	}

	// The outputs. A lane keeps the times as written. Its shift moves only what the jacks play.
	void buildJacks() {
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			if (lane.out < 0)
				continue;
			const double shift = s.shiftBeats(lane);
			Jack& first = s.jacks[lane.out];
			first.lane = (int) l;
			first.channels.resize(1);
			if (lane.kind == LANE_CV) {
				first.role = ROLE_CV;
				first.initial = (float) lane.start;
				first.channels[0].segs = lane.segs;
				for (size_t i = 0; i < first.channels[0].segs.size(); ++i) {
					Segment& seg = first.channels[0].segs[i];
					seg.t = std::max(0.0, seg.t + shift);
					seg.r0 += shift;
					seg.r1 += shift;
				}
			}
			else if (lane.kind == LANE_GATE) {
				first.role = ROLE_GATE;
				first.invert = lane.invert;
				for (size_t i = 0; i < lane.gates.size(); ++i) {
					Interval interval = lane.gates[i];
					interval.on = std::max(0.0, interval.on + shift);
					interval.off = std::max(interval.on, interval.off + shift);
					first.channels[0].gates.push_back(interval);
				}
			}
			else if (lane.kind == LANE_TRIG || lane.kind == LANE_DRUM) {
				first.role = ROLE_TRIG;
				for (size_t i = 0; i < lane.hits.size(); ++i)
					first.channels[0].trigs.push_back(std::max(0.0, lane.hits[i].t + shift));
				if (lane.kind == LANE_DRUM) {
					// The level changes together with the trigger and stays until the next hit,
					// so a long sample keeps its level.
					Jack& level = s.jacks[lane.out + 1];
					level.lane = (int) l;
					level.role = ROLE_LEVEL;
					level.channels.resize(1);
					for (size_t i = 0; i < lane.hits.size(); ++i)
						level.channels[0].segs.push_back(stepSegment(std::max(0.0, lane.hits[i].t + shift), (float) (lane.hits[i].velocity * MAX_VOLTS / 127.0)));
					level.initial = lane.hits.empty() ? 0.f : level.channels[0].segs[0].v1;
				}
			}
			else if (lane.kind == LANE_NOTE) {
				Jack& gate = s.jacks[lane.out + 1];
				first.role = ROLE_PITCH;
				gate.role = ROLE_GATE;
				gate.lane = (int) l;
				first.channels.resize(lane.channels);
				gate.channels.resize(lane.channels);
				for (size_t i = 0; i < lane.notes.size(); ++i) {
					const Note& note = lane.notes[i];
					Interval interval;
					interval.on = std::max(0.0, note.on + shift);
					interval.off = std::max(interval.on, note.off + shift);
					interval.retrigger = true;
					for (size_t c = 0; c < note.midi.size(); ++c) {
						first.channels[c].segs.push_back(stepSegment(interval.on, (note.midi[c] - 60) / 12.f));
						gate.channels[c].gates.push_back(interval);
					}
				}
				first.initial = lane.notes.empty() ? 0.f : (lane.notes[0].midi[0] - 60) / 12.f;
			}
		}
		// The SLOT output: the slot of the section that plays.
		s.slot.role = ROLE_CV;
		s.slot.channels.resize(1);
		bool any = false;
		for (size_t e = 0; e < s.form.size(); ++e) {
			int snap = s.sections[s.form[e].section].snap;
			if (!snap)
				continue;
			if (!any)
				s.slot.initial = (float) slotVolts(snap);
			any = true;
			s.slot.channels[0].segs.push_back(stepSegment(s.form[e].start, (float) slotVolts(snap)));
		}
	}
};

// Seed control: the text of a score with other seeds for its generated themes and chords.
// `themeShift` is added to the seed of each `theme <name> = gen ...` line, and `chordShift` to the
// seed of each `chords <where> = gen ...` line. A line with no seed word has seed 1.
// All other characters stay, so the line numbers stay too. `changed` (optional) gets the number of lines that changed.
inline std::string shiftSeeds(const std::string& text, int themeShift, int chordShift, int* changed = NULL) {
	if (changed)
		*changed = 0;
	if (themeShift == 0 && chordShift == 0)
		return text;
	std::string out;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t end = text.find('\n', pos);
		const bool last = end == std::string::npos;
		if (last)
			end = text.size();
		std::string raw = text.substr(pos, end - pos);
		pos = end + 1;
		// The part before a comment.
		size_t stop = raw.size();
		for (size_t i = 0; i < raw.size(); ++i) {
			if (raw[i] == '#' && (i == 0 || std::isspace((unsigned char) raw[i - 1]))) {
				stop = i;
				break;
			}
		}
		const std::string code = raw.substr(0, stop);
		const std::vector<std::string> w = words(code);
		const std::string first = w.empty() ? "" : lower(w[0]);
		const int shift = first == "theme" ? themeShift : first == "chords" ? chordShift : 0;
		const size_t equals = code.find('=');
		if (shift != 0 && equals != std::string::npos) {
			// The words of the right side, with their places in the line.
			std::vector<std::pair<size_t, size_t> > at;
			size_t i = equals + 1;
			while (i < code.size()) {
				while (i < code.size() && std::isspace((unsigned char) code[i]))
					i++;
				size_t a = i;
				while (i < code.size() && !std::isspace((unsigned char) code[i]))
					i++;
				if (i > a)
					at.push_back(std::make_pair(a, i - a));
			}
			if (!at.empty() && lower(code.substr(at[0].first, at[0].second)) == "gen") {
				bool done = false;
				for (size_t k = 1; k + 1 < at.size() && !done; k += 2) {
					double v = 0.0;
					if (lower(code.substr(at[k].first, at[k].second)) == "seed" && parseNumber(code.substr(at[k + 1].first, at[k + 1].second), v) && v == std::floor(v)) {
						const long long seed = std::max(0LL, std::min(2000000000LL, (long long) v + shift));
						raw = raw.substr(0, at[k + 1].first) + std::to_string(seed) + raw.substr(at[k + 1].first + at[k + 1].second);
						done = true;
					}
				}
				if (!done) {
					const size_t after = at[0].first + at[0].second;
					raw = raw.substr(0, after) + " seed " + std::to_string(std::max(0, 1 + shift)) + raw.substr(after);
				}
				if (changed)
					++*changed;
			}
		}
		out += raw;
		if (!last)
			out += '\n';
		else
			break;
	}
	return out;
}

// The number of lines with a generated theme, and with generated chords.
inline void countSeedLines(const std::string& text, int& themes, int& chords) {
	shiftSeeds(text, 1, 0, &themes);
	shiftSeeds(text, 0, 1, &chords);
}

inline Score compile(const std::string& text) {
	return Compiler::compile(text);
}

// ---------------------------------------------------------------------------
// Transport: follows the clock and gives the position in beats.
// ---------------------------------------------------------------------------

// The first clock pulse after a reset is the start of the song. Between two pulses the
// position moves at the speed of the last two pulses, and it waits just before the next
// pulse. Thus an event on a pulse always plays exactly on the pulse.
struct Transport {
	enum State { ARMED, RUNNING, ENDED };

	State state = ARMED;
	double start = 0.0;
	double end = 0.0;
	int clock = 4;
	long pulses = 0;
	double period = 0.125;  // seconds between two pulses
	double since = 0.0;     // seconds after the last pulse
	bool stalled = false;   // the clock stopped: the position waits
	// A loop: the pulse at `loopB` goes back to `loopA`. Set these before pulse().
	bool loop = false;
	double loopA = 0.0;
	double loopB = 0.0;
	bool wrapped = false;   // the last pulse went back to `loopA`

	void reset(double startBeat, double endBeat, int pulsesPerBeat, double periodGuess) {
		state = ARMED;
		start = startBeat;
		end = endBeat;
		clock = std::max(1, pulsesPerBeat);
		pulses = 0;
		since = 0.0;
		stalled = false;
		if (periodGuess > 0.0)
			period = periodGuess;
	}

	double position() const {
		if (pulses == 0)
			return start;
		const double limit = 1.0 - 1e-6;
		double fraction = stalled ? limit : std::min(since / period, limit);
		return start + (pulses - 1 + fraction) / clock;
	}

	// Call for each sample, before pulse().
	void time(double seconds) {
		if (state != RUNNING)
			return;
		since += seconds;
		if (since > 2.0 * period)
			stalled = true;
	}

	// One clock pulse. Returns true if the song ended on this pulse.
	bool pulse() {
		wrapped = false;
		if (state == ENDED)
			return false;
		if (state == RUNNING && !stalled && since > 0.0)
			period = since;
		state = RUNNING;
		stalled = false;
		pulses++;
		since = 0.0;
		if (loop && loopB > loopA + EPS && position() >= loopB - EPS) {
			start = loopA;
			pulses = 1;
			wrapped = true;
		}
		if (position() >= end - EPS) {
			state = ENDED;
			return true;
		}
		return false;
	}

	bool playing() const {
		return state == RUNNING && !stalled;
	}
};

// ---------------------------------------------------------------------------
// Player: gives the voltages of the outputs at a position.
// ---------------------------------------------------------------------------

struct Player {
	struct Cursor {
		int seg = 0;
		int gate = 0;
		int trig = 0;
		int entered = -1;
		double pulse = 0.0;
		double dip = 0.0;
		bool high = false;
	};

	const Score* score = NULL;
	Cursor cursors[OUTPUTS + 1][MAX_CHANNELS];
	float out[OUTPUTS][MAX_CHANNELS];
	int channels[OUTPUTS];
	float slot = 0.f;
	// A silent output gives no trigger and no gate (mute and solo). See laneSilence().
	bool silent[OUTPUTS];

	Player() {
		for (int j = 0; j < OUTPUTS; ++j)
			silent[j] = false;
		clear();
	}

	void clear() {
		for (int j = 0; j < OUTPUTS; ++j) {
			channels[j] = 1;
			for (int c = 0; c < MAX_CHANNELS; ++c)
				out[j][c] = 0.f;
		}
		slot = 0.f;
	}

	void attach(const Score* next, double p) {
		score = next;
		clear();
		if (score)
			seek(p);
	}

	const Jack& jack(int j) const {
		return j < OUTPUTS ? score->jacks[j] : score->slot;
	}

	// Go to a position. No trigger plays. The outputs are as in idle().
	void seek(double p) {
		if (!score)
			return;
		for (int j = 0; j <= OUTPUTS; ++j) {
			const Jack& jk = jack(j);
			for (size_t c = 0; c < jk.channels.size(); ++c) {
				const Channel& ch = jk.channels[c];
				Cursor& cur = cursors[j][c];
				cur = Cursor();
				while (cur.seg + 1 < (int) ch.segs.size() && ch.segs[cur.seg + 1].t <= p + EPS)
					cur.seg++;
				while (cur.gate < (int) ch.gates.size() && ch.gates[cur.gate].off <= p + EPS)
					cur.gate++;
				while (cur.trig < (int) ch.trigs.size() && ch.trigs[cur.trig] < p - EPS)
					cur.trig++;
			}
		}
		idle(p);
	}

	// The position went back while the song plays (a loop). The gate of a note that was high
	// goes low for a moment, so that the envelope of the first note starts again.
	void jump(double p) {
		if (!score)
			return;
		bool dip[OUTPUTS][MAX_CHANNELS];
		for (int j = 0; j < OUTPUTS; ++j) {
			const Jack& jk = score->jacks[j];
			const bool note = jk.role == ROLE_GATE && jk.lane >= 0 && score->lanes[jk.lane].kind == LANE_NOTE;
			for (int c = 0; c < MAX_CHANNELS; ++c)
				dip[j][c] = note && cursors[j][c].high;
		}
		seek(p);
		for (int j = 0; j < OUTPUTS; ++j)
			for (int c = 0; c < MAX_CHANNELS; ++c)
				if (dip[j][c])
					cursors[j][c].dip = PULSE_SECONDS;
	}

	static float level(const Jack& jk, const Channel& ch, const Cursor& cur, double p) {
		if (ch.segs.empty() || p < ch.segs[0].t - EPS)
			return jk.initial;
		return ch.segs[cur.seg].value(p);
	}

	// The song does not play: voltages keep their value at `p`, gates and triggers are low.
	void idle(double p) {
		if (!score)
			return;
		for (int j = 0; j <= OUTPUTS; ++j) {
			const Jack& jk = jack(j);
			if (j < OUTPUTS)
				channels[j] = std::max(1, (int) jk.channels.size());
			for (size_t c = 0; c < jk.channels.size(); ++c) {
				Cursor& cur = cursors[j][c];
				cur.high = false;
				cur.entered = -1;
				cur.pulse = 0.0;
				cur.dip = 0.0;
				float v = 0.f;
				if (jk.role == ROLE_CV || jk.role == ROLE_PITCH || jk.role == ROLE_LEVEL)
					v = level(jk, jk.channels[c], cur, p);
				else if (jk.role == ROLE_GATE && jk.invert)
					v = (float) MAX_VOLTS;
				if (j < OUTPUTS)
					out[j][c] = v;
				else
					slot = v;
			}
		}
	}

	// The song plays, and the position moved forward to `p`. `seconds` is the time of one sample.
	void play(double p, double seconds) {
		if (!score)
			return;
		for (int j = 0; j <= OUTPUTS; ++j) {
			const Jack& jk = jack(j);
			if (jk.role == ROLE_NONE)
				continue;
			if (j < OUTPUTS)
				channels[j] = std::max(1, (int) jk.channels.size());
			const bool quiet = j < OUTPUTS && silent[j];
			for (size_t c = 0; c < jk.channels.size(); ++c) {
				const Channel& ch = jk.channels[c];
				Cursor& cur = cursors[j][c];
				float v = 0.f;
				if (jk.role == ROLE_TRIG) {
					while (cur.trig < (int) ch.trigs.size() && ch.trigs[cur.trig] <= p + EPS) {
						cur.pulse = PULSE_SECONDS;
						cur.trig++;
					}
					v = cur.pulse > 0.0 && !quiet ? (float) MAX_VOLTS : 0.f;
					cur.pulse -= seconds;
				}
				else if (jk.role == ROLE_GATE) {
					while (cur.gate < (int) ch.gates.size() && ch.gates[cur.gate].off <= p + EPS)
						cur.gate++;
					bool now = cur.gate < (int) ch.gates.size() && ch.gates[cur.gate].on <= p + EPS;
					if (now && cur.entered != cur.gate) {
						if (cur.high && ch.gates[cur.gate].retrigger)
							cur.dip = PULSE_SECONDS;
						cur.entered = cur.gate;
					}
					bool open = now && cur.dip <= 0.0;
					if (cur.dip > 0.0)
						cur.dip -= seconds;
					cur.high = now;
					// A silent gate is as a lane with no events.
					v = ((open && !quiet) != jk.invert) ? (float) MAX_VOLTS : 0.f;
				}
				else {
					while (cur.seg + 1 < (int) ch.segs.size() && ch.segs[cur.seg + 1].t <= p + EPS)
						cur.seg++;
					v = level(jk, ch, cur, p);
				}
				if (j < OUTPUTS)
					out[j][c] = v;
				else
					slot = v;
			}
		}
	}
};

// Which outputs are silent. Bit n of `mute` and of `solo` is the lane whose first output is n + 1.
// A muted lane is silent. If one lane or more has a solo, each other lane that can be muted is silent.
inline void laneSilence(const Score& s, uint64_t mute, uint64_t solo, bool silent[OUTPUTS]) {
	for (int j = 0; j < OUTPUTS; ++j)
		silent[j] = false;
	bool anySolo = false;
	for (size_t i = 0; i < s.lanes.size(); ++i)
		if (laneCanMute(s.lanes[i]) && ((solo >> s.lanes[i].out) & 1))
			anySolo = true;
	for (size_t i = 0; i < s.lanes.size(); ++i) {
		const Lane& lane = s.lanes[i];
		if (!laneCanMute(lane))
			continue;
		const bool muted = (mute >> lane.out) & 1;
		const bool soloed = (solo >> lane.out) & 1;
		if (muted || (anySolo && !soloed))
			for (int k = 0; k < lane.jacks() && lane.out + k < OUTPUTS; ++k)
				silent[lane.out + k] = true;
	}
}

// The lanes that can be muted, in the order of their outputs.
inline std::vector<int> muteLanes(const Score& s) {
	std::vector<int> out;
	for (int j = 0; j < OUTPUTS; ++j)
		if (s.jacks[j].lane >= 0 && s.lanes[s.jacks[j].lane].out == j && laneCanMute(s.lanes[s.jacks[j].lane]))
			out.push_back(s.jacks[j].lane);
	return out;
}

}  // namespace score
