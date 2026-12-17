#pragma once

// ScoreMusic.hpp: the music of the Songz module (slug Score) that is made, not written:
// forms of a theme, generated chords, and counter-melodies.
//
// No Rack code. Each function is pure: the same input always gives the same output.
// A `seed` selects one of the possible results.

#include "HoskingCore.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace score {

static const int SALT_VARY = 0x3c41;
static const int SALT_CHORD = 0x5b27;
static const int SALT_COUNTER_RHYTHM = 0x6d09;
static const int SALT_COUNTER_PITCH = 0x7e15;

// ---------------------------------------------------------------------------
// Scale: degrees and semitones
// ---------------------------------------------------------------------------

// A degree is a step of the scale. Degree 0 is the root note of the key. Degree -1 is one
// scale step below it, and degree `size` is one octave above it.
struct Scale {
	int root = 0;   // 0 = C
	int index = 0;  // the scale of Hosking with this number

	const std::vector<int>& intervals() const {
		return hosking::scaleDefinitions()[index].intervals;
	}
	int size() const {
		return (int) intervals().size();
	}
	// Semitones above the root note of the key.
	int semis(int degree, int accidental = 0) const {
		const int n = size();
		return 12 * hosking::floorDiv(degree, n) + intervals()[hosking::positiveModulo(degree, n)] + accidental;
	}
	// The degree for a number of semitones. A note that is not in the scale is the degree below it, with a sharp.
	void degreeOf(int semitones, int& degree, int& accidental) const {
		const int octave = hosking::floorDiv(semitones, 12);
		const int pitch = hosking::positiveModulo(semitones, 12);
		int step = 0;
		for (int i = 0; i < size(); ++i)
			if (intervals()[i] <= pitch)
				step = i;
		degree = octave * size() + step;
		accidental = pitch - intervals()[step];
	}
	bool has(int midi) const {
		const int pitch = hosking::positiveModulo(midi - root, 12);
		for (int i = 0; i < size(); ++i)
			if (intervals()[i] == pitch)
				return true;
		return false;
	}
};

// ---------------------------------------------------------------------------
// Phrase: a melody on a time line of its own
// ---------------------------------------------------------------------------

struct PNote {
	double t = 0.0;    // beats from the start of the phrase
	double dur = 0.0;  // beats, before the gate length of the lane
	int degree = 0;
	int accidental = 0;
};

struct Phrase {
	std::vector<PNote> notes;
	double length = 0.0;  // beats. The phrase plays again after this time.
	double grid = 0.25;   // the length of one step
};

inline bool phraseBefore(const PNote& a, const PNote& b) {
	return a.t < b.t;
}

inline bool onGrid(double t, double unit) {
	const double n = t / unit;
	return std::fabs(n - std::floor(n + 0.5)) < 1e-6;
}

// How strong the place of a note is in its bar: 4 = the start of a bar, 3 = a beat, 2 = a half beat, 1 = other.
inline int metricStrength(double t, double bar) {
	if (onGrid(t, bar))
		return 4;
	if (onGrid(t, 1.0))
		return 3;
	if (onGrid(t, 0.5))
		return 2;
	return 1;
}

enum OpKind { OP_UP, OP_OCTAVE, OP_INVERT, OP_REVERSE, OP_SHIFT, OP_SLOW, OP_FAST, OP_HEAD, OP_TAIL, OP_LOOP, OP_THIN, OP_END, OP_VARY };

struct Op {
	OpKind kind = OP_UP;
	double value = 0.0;
	int seed = 1;
};

// One change of a phrase. Each change keeps a clear relation to the phrase before it.
inline void applyOp(Phrase& p, const Op& op, const Scale& scale, double bar) {
	const int size = scale.size();
	std::vector<PNote>& notes = p.notes;
	switch (op.kind) {
		case OP_UP:
			for (size_t i = 0; i < notes.size(); ++i)
				notes[i].degree += (int) op.value;
			break;
		case OP_OCTAVE:
			for (size_t i = 0; i < notes.size(); ++i)
				notes[i].degree += (int) op.value * size;
			break;
		case OP_INVERT: {
			// A mirror: each step up becomes a step down. The first note stays.
			if (notes.empty())
				break;
			const int pivot = notes[0].degree;
			for (size_t i = 0; i < notes.size(); ++i) {
				notes[i].degree = 2 * pivot - notes[i].degree;
				notes[i].accidental = -notes[i].accidental;
			}
			break;
		}
		case OP_REVERSE:
			for (size_t i = 0; i < notes.size(); ++i)
				notes[i].t = std::max(0.0, p.length - (notes[i].t + notes[i].dur));
			break;
		case OP_SHIFT: {
			// Later by a number of steps. The notes that go past the end come back at the start.
			if (p.length <= 0.0)
				break;
			for (size_t i = 0; i < notes.size(); ++i) {
				double t = std::fmod(notes[i].t + op.value * p.grid, p.length);
				if (t < -1e-9)
					t += p.length;
				if (p.length - t < 1e-9)
					t = 0.0;
				notes[i].t = std::max(0.0, t);
				notes[i].dur = std::min(notes[i].dur, p.length - notes[i].t);
			}
			break;
		}
		case OP_SLOW:
		case OP_FAST: {
			const double factor = op.kind == OP_SLOW ? op.value : 1.0 / op.value;
			for (size_t i = 0; i < notes.size(); ++i) {
				notes[i].t *= factor;
				notes[i].dur *= factor;
			}
			p.length *= factor;
			p.grid *= factor;
			break;
		}
		case OP_HEAD:
		case OP_LOOP: {
			// HEAD: only the first part. LOOP: the phrase is this long (a longer one is cut, a shorter one gets silence).
			const double end = op.kind == OP_HEAD ? std::min(op.value, p.length) : op.value;
			std::vector<PNote> kept;
			for (size_t i = 0; i < notes.size(); ++i) {
				if (notes[i].t >= end - 1e-9)
					continue;
				PNote note = notes[i];
				note.dur = std::min(note.dur, end - note.t);
				kept.push_back(note);
			}
			notes.swap(kept);
			p.length = end;
			break;
		}
		case OP_TAIL: {
			const double from = std::max(0.0, p.length - op.value);
			std::vector<PNote> kept;
			for (size_t i = 0; i < notes.size(); ++i) {
				if (notes[i].t < from - 1e-9)
					continue;
				PNote note = notes[i];
				note.t -= from;
				kept.push_back(note);
			}
			notes.swap(kept);
			p.length -= from;
			break;
		}
		case OP_THIN: {
			// Removes the notes at the weakest places first. The first note always stays.
			const int count = std::min((int) notes.size() - 1, (int) std::floor(notes.size() * op.value / 100.0 + 0.5));
			for (int n = 0; n < count; ++n) {
				int worst = -1;
				for (size_t i = 1; i < notes.size(); ++i) {
					if (worst < 0) {
						worst = (int) i;
						continue;
					}
					const int a = metricStrength(notes[i].t, bar);
					const int b = metricStrength(notes[worst].t, bar);
					// Equal strength: the shorter note goes, then the later note.
					if (a < b || (a == b && notes[i].dur <= notes[worst].dur + 1e-9))
						worst = (int) i;
				}
				if (worst < 0)
					break;
				notes.erase(notes.begin() + worst);
			}
			break;
		}
		case OP_END: {
			// A new ending: the last note moves to the nearest note with this degree.
			if (notes.empty())
				break;
			PNote& last = notes[notes.size() - 1];
			const int target = hosking::positiveModulo((int) op.value - 1, size);
			int best = last.degree;
			int bestDistance = 1 << 20;
			for (int d = last.degree - size; d <= last.degree + size; ++d) {
				if (hosking::positiveModulo(d, size) != target)
					continue;
				// At an equal distance, the note below is the one.
				if (std::abs(d - last.degree) < bestDistance) {
					bestDistance = std::abs(d - last.degree);
					best = d;
				}
			}
			last.degree = best;
			last.accidental = 0;
			break;
		}
		case OP_VARY: {
			// Some notes move one scale step. The first note stays, so the start of the theme stays.
			const int count = std::min((int) notes.size() - 1, std::max(0, (int) op.value));
			std::vector<int> order;
			for (size_t i = 1; i < notes.size(); ++i)
				order.push_back((int) i);
			// The order comes from the seed. A higher count keeps the changes of a lower count and adds more.
			for (size_t i = 0; i < order.size(); ++i) {
				size_t best = i;
				for (size_t k = i + 1; k < order.size(); ++k)
					if (hosking::randomUnit(op.seed, (uint64_t) order[k], SALT_VARY) < hosking::randomUnit(op.seed, (uint64_t) order[best], SALT_VARY))
						best = k;
				std::swap(order[i], order[best]);
			}
			for (int n = 0; n < count; ++n) {
				PNote& note = notes[order[n]];
				note.degree += hosking::randomUnit(op.seed, (uint64_t) order[n], SALT_VARY + 1) < 0.5 ? -1 : 1;
				note.accidental = 0;
			}
			break;
		}
	}
	std::stable_sort(notes.begin(), notes.end(), phraseBefore);
}

// The phrase as a line that a score file can have: "/4 1 . 3 5' - 2, ."
// Empty if the notes are not on a grid of 48 steps for each beat or less.
inline std::string phraseText(const Phrase& p, const Scale& scale) {
	if (p.grid <= 0.0 || p.length <= 0.0)
		return "";
	const double perBeat = 1.0 / p.grid;
	const int steps = (int) std::floor(p.length / p.grid + 0.5);
	if (std::fabs(perBeat - std::floor(perBeat + 0.5)) > 1e-6 || perBeat > 48.5 || steps < 1 || steps > 4096)
		return "";
	std::vector<std::string> tokens(steps, ".");
	const int size = scale.size();
	for (size_t i = 0; i < p.notes.size(); ++i) {
		const PNote& note = p.notes[i];
		if (!onGrid(note.t, p.grid))
			return "";
		const int at = (int) std::floor(note.t / p.grid + 0.5);
		if (at >= steps)
			continue;
		std::string token = std::to_string(hosking::positiveModulo(note.degree, size) + 1);
		if (note.accidental)
			token += note.accidental > 0 ? "#" : "b";
		const int octave = hosking::floorDiv(note.degree, size);
		token += std::string(std::abs(octave), octave > 0 ? '\'' : ',');
		tokens[at] = token;
		const int held = (int) std::floor(note.dur / p.grid + 0.5);
		for (int k = 1; k < held && at + k < steps; ++k)
			tokens[at + k] = "-";
	}
	std::string out = "/" + std::to_string((int) std::floor(perBeat + 0.5));
	for (int i = 0; i < steps; ++i)
		out += " " + tokens[i];
	return out;
}

// A theme from the numbers of a Hosking track. The same numbers give the same notes as the module.
inline Phrase hoskingPhrase(const Scale& scale, const hosking::TrackSettings& settings, int perBeat) {
	hosking::GlobalSettings global;
	global.root = scale.root;
	global.scaleIndex = scale.index;
	const hosking::TrackSettings track = settings.clamped();
	const hosking::Sequence sequence = hosking::generateSequence(global, track, 0);
	Phrase p;
	p.grid = 1.0 / perBeat;
	p.length = track.steps * p.grid;
	for (int k = 0; k < track.steps; ++k) {
		const hosking::Step& step = sequence[hosking::positiveModulo(k + track.shift, track.steps)];
		if (!step.gate)
			continue;
		PNote note;
		note.t = k * p.grid;
		note.dur = p.grid;
		note.degree = step.degree + track.transpose;
		p.notes.push_back(note);
	}
	return p;
}

// ---------------------------------------------------------------------------
// Chords
// ---------------------------------------------------------------------------

// The triad on a degree, from the notes of the scale: 0 = major, 1 = minor, 2 = diminished, 3 = augmented, 4 = other.
inline int triadQuality(const Scale& scale, int degree) {
	const int third = scale.semis(degree + 2) - scale.semis(degree);
	const int fifth = scale.semis(degree + 4) - scale.semis(degree);
	if (third == 4 && fifth == 7)
		return 0;
	if (third == 3 && fifth == 7)
		return 1;
	if (third == 3 && fifth == 6)
		return 2;
	if (third == 4 && fifth == 8)
		return 3;
	return 4;
}

// The name of a chord from its notes: "Am", "F#dim", "Cmaj7", "D5". `root` and the notes are MIDI numbers.
inline std::string chordName(int root, const std::vector<int>& midi) {
	bool has[12] = {false};
	int count = 0;
	for (size_t i = 0; i < midi.size(); ++i) {
		const int pitch = hosking::positiveModulo(midi[i] - root, 12);
		count += has[pitch] ? 0 : 1;
		has[pitch] = true;
	}
	std::string name = hosking::rootNames()[hosking::positiveModulo(root, 12)];
	std::string quality;
	bool known = true;
	if (has[4] && has[7])
		quality = "";
	else if (has[3] && has[7])
		quality = "m";
	else if (has[3] && has[6])
		quality = "dim";
	else if (has[4] && has[8])
		quality = "aug";
	else if (has[5] && has[7])
		quality = "sus4";
	else if (has[2] && has[7])
		quality = "sus2";
	else if (has[7] && count == 2)
		quality = "5";
	else
		known = false;
	if (known && count == 4) {
		if (has[10])
			quality = quality == "dim" ? "m7b5" : quality + "7";
		else if (has[11])
			quality += "maj7";
		else if (has[9])
			quality = quality == "dim" ? "dim7" : quality + "6";
		else if (has[2])
			quality += "add9";
		else
			known = false;
	}
	else if (known && count > 4)
		known = false;
	if (known)
		return name + quality;
	// A chord with no usual name: its notes.
	std::string notes;
	for (int i = 0; i < 12; ++i)
		if (has[i])
			notes += (notes.empty() ? "" : " ") + hosking::rootNames()[hosking::positiveModulo(root + i, 12)];
	return name + "(" + notes + ")";
}

// The roots of a chord progression, as degrees (0 = the chord on the root note of the key).
// It is for scales with seven notes. Preferences, not laws:
//   - major and minor triads, not diminished or augmented triads;
//   - a root that moves by a fourth or a fifth, then by a step, then by a third;
//   - a last chord that leads back to the first chord;
//   - a chord that is not in the progression yet.
inline std::vector<int> generateChords(const Scale& scale, int seed, int count, int start) {
	std::vector<int> roots;
	const int size = scale.size();
	if (size != 7 || count < 1)
		return roots;
	roots.push_back(hosking::positiveModulo(start, size));
	for (int i = 1; i < count; ++i) {
		const int from = roots[i - 1];
		double weights[7];
		double total = 0.0;
		for (int to = 0; to < size; ++to) {
			double w = 0.0;
			if (to != from) {
				static const double quality[] = {1.0, 1.0, 0.12, 0.08, 0.3};
				static const double motion[] = {0.0, 0.7, 0.5, 1.0, 0.9, 0.7, 0.8};
				w = quality[triadQuality(scale, to)] * motion[hosking::positiveModulo(to - from, size)];
				for (int k = 0; k < i; ++k)
					if (roots[k] == to)
						w *= 0.35;
				if (i == count - 1 && count > 1) {
					// The way back to the first chord. The last chord is not the first chord again.
					static const double back[] = {0.0, 1.2, 0.6, 1.1, 1.3, 0.6, 1.2};
					w *= back[hosking::positiveModulo(roots[0] - to, size)];
				}
			}
			weights[to] = w;
			total += w;
		}
		double pick = hosking::randomUnit(seed, (uint64_t) i, SALT_CHORD) * total;
		int chosen = hosking::positiveModulo(from + 3, size);
		for (int to = 0; to < size; ++to) {
			if (weights[to] <= 0.0)
				continue;
			chosen = to;
			pick -= weights[to];
			if (pick <= 0.0)
				break;
		}
		roots.push_back(chosen);
	}
	return roots;
}

// ---------------------------------------------------------------------------
// Theme generator
// ---------------------------------------------------------------------------

// A theme for a person to judge by ear. It is not a random walk on a step grid. It is made the way
// a short tune is made:
//  - It starts on beat 1, on a note of the root chord.
//  - Its notes have different lengths, and its last note is long.
//  - It has one short idea (one bar, or half a bar). Then the same rhythm comes again, with the same
//    notes and a new ending, or with the notes moved, mirrored, or new.
//  - It moves by scale steps most of the time. After a leap it steps back.
//  - Notes on the beats are notes of the root chord more often than other notes.
// All times are in sixteenth notes, in bars of 16.

static const int SALT_THEME = 0x4a33;

struct ThemeRandom {
	int seed;
	uint64_t at;
	ThemeRandom(int seed, uint64_t at) : seed(seed), at(at) {}
	double unit() {
		return hosking::randomUnit(seed, at++, SALT_THEME);
	}
	// The index of one weight. A higher weight is more probable.
	int pick(const std::vector<double>& weights) {
		double total = 0.0;
		for (size_t i = 0; i < weights.size(); ++i)
			total += weights[i];
		double x = unit() * total;
		int last = 0;
		for (size_t i = 0; i < weights.size(); ++i) {
			if (weights[i] <= 0.0)
				continue;
			last = (int) i;
			if (x < weights[i])
				return last;
			x -= weights[i];
		}
		return last;
	}
};

struct ThemeSlot {
	int at;   // the start, in sixteenth notes from the start of the bar
	int len;  // the length, in sixteenth notes
};

struct GeneratedTheme {
	Phrase phrase;
	std::string form;    // repeat, sequence, mirror, answer, half, free
	std::string ending;  // open (the theme asks for more) or closed (the theme comes to rest)
	bool ok = false;
};

// The rhythm of one idea. Eighth notes and quarter notes are the most frequent. A dotted note gives
// a push off the beat, and a sixteenth note after it brings the rhythm back.
inline std::vector<ThemeSlot> themeRhythm(ThemeRandom& r, int length) {
	static const int evenLen[] = {2, 4, 6, 3, 8, 1};
	static const double evenWeight[] = {4.0, 3.0, 1.2, 1.0, 0.6, 0.3};
	static const int oddLen[] = {1, 3, 2};
	static const double oddWeight[] = {3.0, 1.5, 0.7};
	std::vector<ThemeSlot> out;
	int at = 0;
	while (at < length) {
		const bool even = at % 2 == 0;
		const int count = even ? 6 : 3;
		std::vector<double> weights;
		for (int i = 0; i < count; ++i) {
			const int len = even ? evenLen[i] : oddLen[i];
			weights.push_back(len <= length - at ? (even ? evenWeight[i] : oddWeight[i]) : 0.0);
		}
		const int index = r.pick(weights);
		const int len = even ? evenLen[index] : oddLen[index];
		// Some silence, but not at the start.
		const bool rest = r.unit() < 0.14 && at > 0;
		if (!rest) {
			ThemeSlot slot = {at, len};
			out.push_back(slot);
		}
		at += len;
	}
	return out;
}

// The same rhythm with a long last note: the notes that start after `lastStart` go away, and the
// note before them continues to `end` (two beats at most).
inline std::vector<ThemeSlot> themeLongEnd(const std::vector<ThemeSlot>& in, int lastStart, int end) {
	std::vector<ThemeSlot> out;
	for (size_t i = 0; i < in.size(); ++i)
		if (in[i].at <= lastStart)
			out.push_back(in[i]);
	if (!out.empty())
		out.back().len = std::min(8, end - out.back().at);
	return out;
}

inline bool themeChordTone(int degree) {
	const int d = hosking::positiveModulo(degree, 7);
	return d == 0 || d == 2 || d == 4;
}

// The notes for a rhythm. `direction`: 1 = up and then down, -1 = down and then up, 2 = up, -2 = down.
inline std::vector<int> themePitches(ThemeRandom& r, const std::vector<ThemeSlot>& slots, int length, int start, int direction) {
	static const double size[] = {1.2, 5.0, 2.2, 0.8, 0.5, 0.15};
	std::vector<int> out;
	int degree = start;
	int lastMove = 0;
	for (size_t i = 0; i < slots.size(); ++i) {
		if (i == 0) {
			out.push_back(degree);
			continue;
		}
		const bool firstHalf = slots[i].at * 2 < length;
		const int bias = std::abs(direction) == 2 ? direction / 2 : (firstHalf ? direction : -direction);
		std::vector<double> weights;
		for (int move = -5; move <= 5; ++move) {
			double w = size[std::abs(move)];
			if (move != 0)
				w *= (move > 0) == (bias > 0) ? 1.8 : 0.7;
			// After a leap: a step back.
			if (std::abs(lastMove) >= 3) {
				if (move == 0 || (move > 0) == (lastMove > 0) || std::abs(move) > 2)
					w *= 0.05;
				else if (std::abs(move) == 1)
					w *= 3.0;
			}
			if (lastMove == 0 && move == 0 && i > 1)
				w *= 0.3;
			// A short note does not leap.
			if (slots[i].len == 1 && std::abs(move) >= 3)
				w *= 0.3;
			const int target = degree + move;
			if (target < start - 5 || target > start + 7 || target < -4 || target > 10)
				w = 0.0;
			if (slots[i].at % 8 == 0 && themeChordTone(target))
				w *= 2.2;
			else if (slots[i].at % 4 == 0 && themeChordTone(target))
				w *= 1.8;
			weights.push_back(w);
		}
		lastMove = r.pick(weights) - 5;
		degree += lastMove;
		out.push_back(degree);
	}
	return out;
}

// The last note goes to the nearest note that ends the theme: the root (closed), or the fifth or the second (open).
inline int themeEndNote(int degree, bool closed) {
	int best = degree;
	int distance = 1 << 20;
	for (int d = degree - 4; d <= degree + 4; ++d) {
		const int c = hosking::positiveModulo(d, 7);
		const bool good = closed ? c == 0 : (c == 4 || c == 1);
		// At an equal distance, the lower note is the one.
		if (good && std::abs(d - degree) < distance) {
			distance = std::abs(d - degree);
			best = d;
		}
	}
	return best;
}

inline void themeAdd(Phrase& p, const std::vector<ThemeSlot>& slots, const std::vector<int>& degrees, int offset) {
	for (size_t i = 0; i < slots.size() && i < degrees.size(); ++i) {
		PNote note;
		note.t = (offset + slots[i].at) / 4.0;
		note.dur = slots[i].len / 4.0;
		note.degree = degrees[i];
		p.notes.push_back(note);
	}
}

// One try. The result is not ok if the rhythm or the notes break a limit: then the caller tries again.
inline GeneratedTheme themeTry(ThemeRandom& r, int bars) {
	GeneratedTheme out;
	Phrase& p = out.phrase;
	p.grid = 0.25;
	p.length = bars * 4.0;
	static const int starts[] = {0, 2, 4, 0, 4, 0, 2};
	const int start = starts[(int) (r.unit() * 7.0)];
	static const int directions[] = {1, 1, 1, -1, 2, -2, -2};
	const int direction = directions[(int) (r.unit() * 7.0)];
	const bool closed = r.unit() < (bars == 1 ? 0.4 : 0.5);
	const double formDraw = r.unit();
	const double shiftDraw = r.unit();
	if (bars == 1) {
		std::vector<ThemeSlot> slots;
		std::vector<int> degrees;
		if (formDraw < 0.5) {
			// Half a bar, and the same rhythm again with a long last note.
			out.form = "half";
			const std::vector<ThemeSlot> cell = themeRhythm(r, 8);
			if (cell.size() < 2 || cell.size() > 4)
				return out;
			const std::vector<ThemeSlot> again = themeLongEnd(cell, 4, 8);
			if (again.size() < 2 && cell.size() > 2)
				return out;
			slots = cell;
			for (size_t i = 0; i < again.size(); ++i) {
				ThemeSlot slot = {again[i].at + 8, again[i].len};
				slots.push_back(slot);
			}
			degrees = themePitches(r, slots, 16, start, direction);
		}
		else {
			out.form = "free";
			slots = themeLongEnd(themeRhythm(r, 16), 12, 16);
			if (slots.size() < 3 || slots.size() > 7)
				return out;
			degrees = themePitches(r, slots, 16, start, direction);
		}
		degrees.back() = themeEndNote(degrees.back(), closed);
		themeAdd(p, slots, degrees, 0);
		out.ending = closed ? "closed" : "open";
	}
	else {
		// One bar is the idea. The bar after it has the same rhythm with a long last note.
		const std::vector<ThemeSlot> cell = themeRhythm(r, 16);
		if (cell.size() < 3 || cell.size() > 7)
			return out;
		const std::vector<ThemeSlot> again = themeLongEnd(cell, 12, 16);
		if (again.size() < 2)
			return out;
		const std::vector<int> idea = themePitches(r, cell, 16, start, direction);
		std::vector<int> reply;
		if (formDraw < 0.3) {
			out.form = "repeat";
			reply = idea;
		}
		else if (formDraw < 0.6) {
			out.form = "sequence";
			static const int shifts[] = {1, -1, 2, -2, 1, -1};
			const int shift = shifts[(int) (shiftDraw * 6.0)];
			for (size_t i = 0; i < idea.size(); ++i)
				reply.push_back(idea[i] + shift);
		}
		else if (formDraw < 0.75) {
			out.form = "mirror";
			for (size_t i = 0; i < idea.size(); ++i)
				reply.push_back(2 * idea[0] - idea[i]);
		}
		else {
			// New notes on the same rhythm, in the opposite direction, from a chord note near the end of the idea.
			out.form = "answer";
			int from = idea.back();
			for (int k = 0; k < 3 && !themeChordTone(from); ++k)
				from += direction > 0 ? 1 : -1;
			reply = themePitches(r, again, 16, std::max(-2, std::min(7, from)), -direction);
		}
		reply.resize(again.size());
		for (int b = 0; b < bars; ++b) {
			if (b % 2 == 0) {
				themeAdd(p, cell, idea, b * 16);
				continue;
			}
			// Four bars: the first half stays open, and the second half comes to rest.
			const bool rest = bars == 4 ? b == 3 : closed;
			std::vector<int> degrees = reply;
			degrees.back() = themeEndNote(degrees.back(), rest);
			themeAdd(p, again, degrees, b * 16);
		}
		out.ending = bars == 4 || closed ? "closed" : "open";
	}
	// The limits: notes of two lengths or more, three pitches or more, a range of an octave and a third at most,
	// and not one pitch four times with no other between.
	std::vector<int> lengths;
	std::vector<int> pitches;
	int low = 1 << 20;
	int high = -(1 << 20);
	int run = 1;
	for (size_t i = 0; i < p.notes.size(); ++i) {
		const int len = (int) std::floor(p.notes[i].dur * 4.0 + 0.5);
		if (std::find(lengths.begin(), lengths.end(), len) == lengths.end())
			lengths.push_back(len);
		if (std::find(pitches.begin(), pitches.end(), p.notes[i].degree) == pitches.end())
			pitches.push_back(p.notes[i].degree);
		low = std::min(low, p.notes[i].degree);
		high = std::max(high, p.notes[i].degree);
		run = i > 0 && p.notes[i].degree == p.notes[i - 1].degree ? run + 1 : 1;
		if (run >= 4)
			return out;
	}
	if (lengths.size() < 2 || pitches.size() < 3 || high - low > 9 || low < -5 || high > 11)
		return out;
	out.ok = !p.notes.empty() && p.notes[0].t == 0.0;
	return out;
}

// A theme of 1, 2 or 4 bars in 4/4. The same seed gives the same theme.
inline GeneratedTheme generateTheme(int seed, int bars) {
	bars = bars >= 4 ? 4 : bars >= 2 ? 2 : 1;
	GeneratedTheme out;
	for (int attempt = 0; attempt < 200; ++attempt) {
		ThemeRandom r(seed, (uint64_t) attempt * 4096);
		out = themeTry(r, bars);
		if (out.ok)
			return out;
	}
	return out;
}

// ---------------------------------------------------------------------------
// Counter-melody
// ---------------------------------------------------------------------------

// A note on the time line of the song, in beats.
struct LineNote {
	double on = 0.0;
	double off = 0.0;
	int midi = 60;
};

// The notes of one chord as a set of the 12 pitches (bit 0 = C), from `a` to `b`.
struct ChordSpan {
	double a = 0.0;
	double b = 0.0;
	int mask = 0;
	int root = 0;  // pitch of the root, 0 = C
};

inline const ChordSpan* chordAt(const std::vector<ChordSpan>& chords, double t) {
	for (size_t i = 0; i < chords.size(); ++i)
		if (t >= chords[i].a - 1e-6 && t < chords[i].b - 1e-6)
			return &chords[i];
	return NULL;
}

struct CounterSettings {
	int seed = 1;
	double density = 0.4;  // the part of the steps that get a note
	double rules = 1.0;    // strength of the preferences. 0 = none, 1 = usual, 2 = strong.
	int perBeat = 2;       // steps for each beat
	double bar = 4.0;      // beats in a bar
	int centre = 60;       // the notes stay near this note
};

// The note of the other melody that counts at `t`: the last note that started, for one bar at most.
// This is the same rule as the COUNTER block of the report.
inline int leadAt(const std::vector<LineNote>& lead, double t, double bar) {
	int found = -1;
	for (size_t i = 0; i < lead.size() && lead[i].on <= t + 1e-6; ++i)
		found = (int) i;
	if (found < 0 || t - lead[found].on > bar + 1e-6)
		return -1;
	return lead[found].midi;
}

// The cost of the note `m` while the other melody has the note `q`. `strong`: the moment is on a beat.
inline double counterHarmony(int m, int q, bool strong, bool below) {
	double harmony = 0.0;
	switch (std::abs(m - q) % 12) {
		case 0: harmony = m == q ? 2.5 : 1.2; break;
		case 7: harmony = 0.6; break;
		case 5: harmony = 0.9; break;
		case 3: case 4: case 8: case 9: harmony = 0.0; break;
		case 2: case 10: harmony = strong ? 2.5 : 1.0; break;
		case 6: harmony = strong ? 3.0 : 1.5; break;
		default: harmony = strong ? 4.0 : 2.0; break;
	}
	if ((below && m >= q) || (!below && m <= q))
		harmony += 3.0;
	if (std::abs(m - q) > 19)
		harmony += 0.5;
	return harmony;
}

// A melody for the span from `a` to `b` that goes with the melody `lead`.
//
// The rhythm: the new melody starts its notes where the other melody holds a note or is silent.
// The pitches: one search finds the line with the lowest total cost. The costs are preferences:
//   - thirds and sixths with the other melody, not seconds, sevenths and the tritone, most of all on a beat;
//   - contrary motion; no fifths or octaves in parallel;
//   - small steps; after a large step, a step back;
//   - no crossing of the other melody; notes of the chord on a beat.
// `rules` sets the strength of these costs. The seed adds a small random cost, so each seed gives a different line.
inline std::vector<LineNote> generateCounter(const std::vector<LineNote>& lead, const std::vector<ChordSpan>& chords, const Scale& scale,
		double a, double b, const CounterSettings& set) {
	std::vector<LineNote> out;
	if (b - a < 1e-6 || lead.empty())
		return out;
	const double step = 1.0 / set.perBeat;

	// If the other melody repeats, the new melody repeats with it. Then it is a melody, not a row of new notes.
	double period = b - a;
	static const int tries[] = {1, 2, 4, 8};
	for (int k = 0; k < 4; ++k) {
		const double p = tries[k] * set.bar;
		if (p >= b - a - 1e-6)
			break;
		bool same = true;
		for (size_t i = 0; i < lead.size() && same; ++i) {
			if (lead[i].on < a - 1e-6 || lead[i].on >= b - 1e-6)
				continue;
			// Each note has the same note one period later, and one period before.
			for (int direction = -1; direction <= 1 && same; direction += 2) {
				const double t = lead[i].on + direction * p;
				if (t < a - 1e-6 || t >= b - 1e-6)
					continue;
				bool found = false;
				for (size_t j = 0; j < lead.size() && !found; ++j)
					found = std::fabs(lead[j].on - t) < 1e-6 && lead[j].midi == lead[i].midi;
				same = found;
			}
		}
		if (same) {
			period = p;
			break;
		}
	}

	// The other melody: below or above the new one?
	double sum = 0.0;
	int count = 0;
	for (size_t i = 0; i < lead.size(); ++i) {
		if (lead[i].on >= a - 1e-6 && lead[i].on < b - 1e-6) {
			sum += lead[i].midi;
			count++;
		}
	}
	if (!count)
		return out;
	const bool below = set.centre <= sum / count;

	// The rhythm.
	const int steps = std::max(1, (int) std::floor(period / step + 1e-6));
	const int perBar = std::max(1, (int) std::floor(set.bar / step + 0.5));
	std::vector<double> liking(steps, 0.0);
	for (int k = 0; k < steps; ++k) {
		const double t = a + k * step;
		static const double metric[] = {0.0, 0.3, 0.45, 0.7, 1.0};
		double value = metric[metricStrength(t - a, set.bar)];
		bool starts = false;
		for (size_t i = 0; i < lead.size(); ++i)
			starts = starts || std::fabs(lead[i].on - t) < 1e-6;
		const bool sounds = leadAt(lead, t, set.bar) >= 0;
		value += set.rules * (starts ? -0.5 : sounds ? 0.5 : 0.35);
		// The same small random value in each bar, so that the rhythm of one bar comes back in the next.
		value += 0.35 * hosking::randomUnit(set.seed, (uint64_t) (k % perBar), SALT_COUNTER_RHYTHM);
		liking[k] = value;
	}
	const int wanted = std::max(1, std::min(steps, (int) std::floor(set.density * steps + 0.5)));
	std::vector<bool> used(steps, false);
	for (int n = 0; n < wanted; ++n) {
		int best = -1;
		for (int k = 0; k < steps; ++k)
			if (!used[k] && (best < 0 || liking[k] > liking[best] + 1e-12))
				best = k;
		used[best] = true;
	}
	std::vector<double> times;
	for (int k = 0; k < steps; ++k)
		if (used[k])
			times.push_back(a + k * step);

	// The possible notes: the notes of the scale near the centre.
	std::vector<int> pitches;
	for (int midi = set.centre - 7; midi <= set.centre + 12; ++midi)
		if (midi >= 0 && midi <= 127 && scale.has(midi))
			pitches.push_back(midi);
	if (pitches.empty())
		return out;
	const int P = (int) pitches.size();
	const int N = (int) times.size();
	const double rules = std::max(0.0, set.rules);
	const double smooth = std::max(0.3, rules);

	// cost[i][p][d]: the lowest cost of a line that has pitch p at note i. d: 0 = the last move was small,
	// 1 = it was a large step up, 2 = it was a large step down.
	std::vector<double> cost((size_t) N * P * 3, 1e18);
	std::vector<int> from((size_t) N * P * 3, -1);
	std::vector<int> leadNote(N, -1);
	for (int i = 0; i < N; ++i)
		leadNote[i] = leadAt(lead, times[i], set.bar);

	for (int i = 0; i < N; ++i) {
		const double t = times[i];
		const bool strong = metricStrength(t - a, set.bar) >= 3;
		const int q = leadNote[i];
		const ChordSpan* chord = chordAt(chords, t);
		const double until = std::min(i + 1 < N ? times[i + 1] : a + period, t + set.bar);
		for (int p = 0; p < P; ++p) {
			const int m = pitches[p];
			// The cost of this note at this moment.
			double here = 0.5 * hosking::randomUnit(set.seed, (uint64_t) (i * 131 + m), SALT_COUNTER_PITCH);
			here += 0.6 * std::abs(m - set.centre) / 12.0;
			if (q >= 0)
				here += rules * counterHarmony(m, q, strong, below);
			// The note continues while the other melody starts new notes. Those moments count too.
			for (size_t k = 0; k < lead.size(); ++k) {
				double on = lead[k].on;
				// The same notes come again in each period.
				if (on >= a + period - 1e-6)
					break;
				if (on > t + 1e-6 && on < until - 1e-6)
					here += 0.7 * rules * counterHarmony(m, lead[k].midi, metricStrength(on - a, set.bar) >= 3, below);
			}
			if (chord) {
				const bool inChord = (chord->mask >> hosking::positiveModulo(m, 12)) & 1;
				here += rules * (inChord ? (strong ? -0.8 : -0.4) : (strong ? 0.8 : 0.0));
			}
			if (i == N - 1 && hosking::positiveModulo(m - scale.root, 12) == 0)
				here -= 0.5 * rules;
			if (i == 0) {
				cost[(size_t) p * 3] = here;
				continue;
			}
			const int q0 = leadNote[i - 1];
			for (int p0 = 0; p0 < P; ++p0) {
				const int m0 = pitches[p0];
				const int move = m - m0;
				const int size = std::abs(move);
				double melody = size == 0 ? 0.9 : size <= 2 ? 0.0 : size <= 4 ? 0.35 : size == 5 ? 0.8 : size == 6 ? 2.5
					: size == 7 ? 1.1 : size <= 9 ? 1.6 : size == 12 ? 1.4 : 3.0;
				melody *= smooth;
				double motion = 0.0;
				if (q >= 0 && q0 >= 0) {
					const int other = q - q0;
					if (other != 0 && move != 0) {
						motion = (other > 0) != (move > 0) ? -0.6 : 0.3;
						const int before = std::abs(m0 - q0) % 12;
						const int now = std::abs(m - q) % 12;
						if ((other > 0) == (move > 0) && before == now && (now == 0 || now == 7))
							motion += 4.0;
					}
					else if (other != 0 || move != 0)
						motion = -0.15;
				}
				const int d = size > 4 ? (move > 0 ? 1 : 2) : 0;
				for (int d0 = 0; d0 < 3; ++d0) {
					const double before = cost[((size_t) (i - 1) * P + p0) * 3 + d0];
					if (before >= 1e17)
						continue;
					// After a large step, a small step back is good, and a second move in the same direction is not.
					double recover = 0.0;
					if (d0 == 1)
						recover = move < 0 && size <= 2 ? -0.3 : move > 0 ? 1.2 : 0.0;
					else if (d0 == 2)
						recover = move > 0 && size <= 2 ? -0.3 : move < 0 ? 1.2 : 0.0;
					const double total = before + here + melody + rules * motion + smooth * recover;
					const size_t index = ((size_t) i * P + p) * 3 + d;
					if (total < cost[index]) {
						cost[index] = total;
						from[index] = p0 * 3 + d0;
					}
				}
			}
		}
	}

	// The line with the lowest cost, from the last note back to the first.
	int best = 0;
	for (int k = 1; k < P * 3; ++k)
		if (cost[(size_t) (N - 1) * P * 3 + k] < cost[(size_t) (N - 1) * P * 3 + best])
			best = k;
	std::vector<int> line(N, 0);
	for (int i = N - 1; i >= 0; --i) {
		line[i] = pitches[best / 3];
		best = from[(size_t) i * P * 3 + best];
		if (best < 0 && i > 0)
			best = 0;
	}

	// One period, then the same again to the end of the span.
	for (double start = a; start < b - 1e-6; start += period) {
		for (int i = 0; i < N; ++i) {
			LineNote note;
			note.on = start + (times[i] - a);
			if (note.on >= b - 1e-6)
				break;
			const double next = i + 1 < N ? start + (times[i + 1] - a) : start + period;
			note.off = std::min(b, std::min(next, note.on + set.bar));
			note.midi = line[i];
			out.push_back(note);
		}
	}
	return out;
}

}  // namespace score
