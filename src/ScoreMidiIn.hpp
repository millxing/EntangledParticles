#pragma once

// MIDI import: a melody from a MIDI file becomes a `theme` line of a score (docs/SONGZ.md, "A theme from a MIDI file").
//
// You play a melody on a keyboard, save the clip as a .mid file, and themeFromMidi() gives the line:
//   theme main = | 1 . 3 - | 5 4 3 . |
// The notes become degrees of the key of the score. No Rack code is necessary, so the module menu,
// the `score` tool and the tests use the same code.

#include "ScoreCore.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace score {

struct MidiInNote {
	double on = 0.0;   // quarter notes from the start of the file
	double off = 0.0;
	int pitch = 60;
	int channel = 0;
};

struct MidiIn {
	bool ok = false;
	std::string error;
	std::vector<MidiInNote> notes;  // in the order of their start
};

inline bool midiInBefore(const MidiInNote& a, const MidiInNote& b) {
	if (a.on != b.on)
		return a.on < b.on;
	return a.pitch > b.pitch;
}

// Reads the notes of a standard MIDI file (format 0 or 1). All tracks go into one list.
inline MidiIn readMidiNotes(const std::string& bytes) {
	MidiIn out;
	const size_t size = bytes.size();
	const unsigned char* d = (const unsigned char*) bytes.data();
	if (size < 14 || bytes.compare(0, 4, "MThd") != 0) {
		out.error = "this is not a MIDI file (it does not start with MThd)";
		return out;
	}
	const unsigned long headLength = ((unsigned long) d[4] << 24) | ((unsigned long) d[5] << 16) | ((unsigned long) d[6] << 8) | d[7];
	const int division = (d[12] << 8) | d[13];
	if (division & 0x8000 || division == 0) {
		out.error = "the MIDI file uses time code, not beats. Save it with a tempo grid (the normal form of a MIDI clip)";
		return out;
	}
	size_t pos = 8 + (size_t) headLength;
	while (pos + 8 <= size) {
		const bool track = bytes.compare(pos, 4, "MTrk") == 0;
		const size_t length = ((size_t) d[pos + 4] << 24) | ((size_t) d[pos + 5] << 16) | ((size_t) d[pos + 6] << 8) | d[pos + 7];
		size_t i = pos + 8;
		const size_t end = std::min(size, i + length);
		pos = end;
		if (!track)
			continue;
		unsigned long tick = 0;
		int status = 0;
		// The note that sounds for each channel and pitch: its start tick, or -1.
		std::vector<long> open(16 * 128, -1);
		while (i < end) {
			unsigned long delta = 0;
			while (i < end) {
				const unsigned char c = d[i++];
				delta = (delta << 7) | (c & 0x7f);
				if (!(c & 0x80))
					break;
			}
			tick += delta;
			if (i >= end)
				break;
			if (d[i] & 0x80)
				status = d[i++];
			if (status == 0xff) {
				if (i >= end)
					break;
				i++;  // the type
				unsigned long n = 0;
				while (i < end) {
					const unsigned char c = d[i++];
					n = (n << 7) | (c & 0x7f);
					if (!(c & 0x80))
						break;
				}
				i += n;
				status = 0;
				continue;
			}
			if (status == 0xf0 || status == 0xf7) {
				unsigned long n = 0;
				while (i < end) {
					const unsigned char c = d[i++];
					n = (n << 7) | (c & 0x7f);
					if (!(c & 0x80))
						break;
				}
				i += n;
				status = 0;
				continue;
			}
			const int kind = status & 0xf0;
			const int channel = status & 0x0f;
			if (kind < 0x80) {
				out.error = "the MIDI file has data that cannot be read";
				return out;
			}
			const int count = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
			if (i + count > end)
				break;
			const int a = d[i] & 0x7f;
			const int b = count > 1 ? d[i + 1] & 0x7f : 0;
			i += count;
			if (kind != 0x90 && kind != 0x80)
				continue;
			const size_t key = (size_t) channel * 128 + a;
			if (open[key] >= 0) {
				MidiInNote note;
				note.on = (double) open[key] / division;
				note.off = (double) tick / division;
				note.pitch = a;
				note.channel = channel;
				if (note.off > note.on)
					out.notes.push_back(note);
				open[key] = -1;
			}
			if (kind == 0x90 && b > 0)
				open[key] = (long) tick;
		}
	}
	std::stable_sort(out.notes.begin(), out.notes.end(), midiInBefore);
	if (out.notes.empty()) {
		out.error = "the MIDI file has no notes";
		return out;
	}
	out.ok = true;
	return out;
}

// A name for the theme from the name of the MIDI file: small letters, digits and `_`.
inline std::string themeNameFor(const std::string& stem) {
	std::string out;
	for (size_t i = 0; i < stem.size() && out.size() < 16; ++i) {
		const unsigned char c = (unsigned char) stem[i];
		if (std::isalnum(c))
			out += (char) std::tolower(c);
		else if (!out.empty() && out[out.size() - 1] != '_')
			out += '_';
	}
	while (!out.empty() && out[out.size() - 1] == '_')
		out.erase(out.size() - 1);
	// A name starts with a letter, and it is not a word of the language or a note name (C3, a2).
	if (out.empty() || !std::isalpha((unsigned char) out[0]))
		out = "midi" + (out.empty() ? std::string() : "_" + out);
	if (out.size() <= 3)
		out = "midi_" + out;
	return out;
}

struct MidiTheme {
	bool ok = false;
	std::string error;
	std::string line;                // the theme line for the score
	std::vector<std::string> notes;  // what changed on the way (for the person)
	int count = 0;                   // notes of the theme
	int bars = 0;
	int perBeat = 4;                 // steps for each beat
};

// The token of a note in the score language: 1  5,  3b  1'  4#
inline std::string degreeToken(const Scale& scale, int semitones) {
	int degree = 0;
	int accidental = 0;
	scale.degreeOf(semitones, degree, accidental);
	const int size = scale.size();
	const int octave = hosking::floorDiv(degree, size);
	std::string out = std::to_string(hosking::positiveModulo(degree, size) + 1);
	if (accidental > 0)
		out += '#';
	for (int k = 0; k < std::abs(octave); ++k)
		out += octave > 0 ? '\'' : ',';
	return out;
}

// Makes a theme line from the notes of a MIDI file.
// `root` and `scaleIndex` are the key of the score, `meterN`/`meterD` its meter.
// The melody is one voice: of notes that start together, the highest stays. The starts go to the
// nearest step of a grid (the coarsest grid that fits: 1, 2, 3, 4, 6 or 8 steps for each beat).
inline MidiTheme themeFromMidi(const std::string& bytes, const std::string& name, int root, int scaleIndex, int meterN = 4, int meterD = 4) {
	MidiTheme out;
	const MidiIn in = readMidiNotes(bytes);
	if (!in.ok) {
		out.error = in.error;
		return out;
	}
	Scale scale;
	scale.root = root;
	scale.index = scaleIndex;
	const double beatQuarters = 4.0 / meterD;  // the length of one beat in quarter notes
	// One voice. Drum channel notes are not a melody.
	std::vector<MidiInNote> voice;
	int chordNotes = 0;
	int drumNotes = 0;
	for (size_t i = 0; i < in.notes.size(); ++i) {
		MidiInNote n = in.notes[i];
		if (n.channel == 9) {
			drumNotes++;
			continue;
		}
		n.on /= beatQuarters;
		n.off /= beatQuarters;
		if (!voice.empty() && n.on < voice.back().on + 0.02) {
			chordNotes++;  // the list has the highest note first
			continue;
		}
		if (!voice.empty())
			voice.back().off = std::min(voice.back().off, n.on);
		voice.push_back(n);
	}
	if (voice.empty()) {
		out.error = "the MIDI file has only drum notes (channel 10)";
		return out;
	}
	if (drumNotes)
		out.notes.push_back(std::to_string(drumNotes) + " notes on the drum channel were not used");
	if (chordNotes)
		out.notes.push_back(std::to_string(chordNotes) + " notes started together with a higher note and were not used (a theme is one melody)");

	// The grid.
	static const int grids[] = {1, 2, 3, 4, 6, 8};
	int perBeat = 0;
	for (size_t g = 0; g < sizeof(grids) / sizeof(grids[0]) && !perBeat; ++g) {
		// A start fits if it is near a step: 0.06 beat or less, and not more than 0.3 of a step.
		const double tolerance = std::min(0.06, 0.3 / grids[g]);
		bool fits = true;
		for (size_t i = 0; i < voice.size() && fits; ++i) {
			const double steps = voice[i].on * grids[g];
			fits = std::fabs(steps - std::floor(steps + 0.5)) / grids[g] <= tolerance;
		}
		if (fits && (meterN * grids[g]) >= 1)
			perBeat = grids[g];
	}
	if (!perBeat) {
		perBeat = 4;
		out.notes.push_back("the notes are not on a grid: each start moved to the nearest of 4 steps for each beat. Quantize the clip first for a better result");
	}
	out.perBeat = perBeat;
	const int barSteps = meterN * perBeat;
	std::vector<int> on(voice.size());
	std::vector<int> off(voice.size());
	int lastStep = 0;
	for (size_t i = 0; i < voice.size(); ++i) {
		on[i] = (int) std::floor(voice[i].on * perBeat + 0.5);
		off[i] = std::max(on[i] + 1, (int) std::floor(voice[i].off * perBeat + 0.5));
	}
	// Two notes on one step: the first stays.
	std::vector<size_t> kept;
	int sameStep = 0;
	for (size_t i = 0; i < voice.size(); ++i) {
		if (!kept.empty() && on[i] <= on[kept.back()]) {
			sameStep++;
			continue;
		}
		if (!kept.empty())
			off[kept.back()] = std::min(off[kept.back()], on[i]);
		kept.push_back(i);
	}
	if (sameStep)
		out.notes.push_back(std::to_string(sameStep) + " notes came on the same step as the note before and were not used");
	for (size_t k = 0; k < kept.size(); ++k)
		lastStep = std::max(lastStep, off[kept[k]]);
	const int bars = std::max(1, (lastStep + barSteps - 1) / barSteps);
	out.bars = bars;
	out.count = (int) kept.size();
	if (bars != 1 && bars != 2 && bars != 4)
		out.notes.push_back("the theme is " + std::to_string(bars) + " bars long. Themes of 1, 2 or 4 bars agree best with sections of 4, 8 or 16 bars");

	// The octave: the one that gives the smallest number of octave marks.
	int bestShift = 0;
	int bestMarks = -1;
	for (int shift = -6; shift <= 6; ++shift) {
		int marks = 0;
		for (size_t k = 0; k < kept.size(); ++k) {
			int degree = 0;
			int accidental = 0;
			scale.degreeOf(voice[kept[k]].pitch + 12 * shift - (48 + root), degree, accidental);
			marks += std::abs(hosking::floorDiv(degree, scale.size()));
		}
		if (bestMarks < 0 || marks < bestMarks || (marks == bestMarks && std::abs(shift) < std::abs(bestShift))) {
			bestMarks = marks;
			bestShift = shift;
		}
	}
	int outside = 0;
	std::vector<std::string> steps((size_t) bars * barSteps, ".");
	for (size_t k = 0; k < kept.size(); ++k) {
		const int pitch = voice[kept[k]].pitch + 12 * bestShift;
		if (!scale.has(pitch))
			outside++;
		steps[on[kept[k]]] = degreeToken(scale, pitch - (48 + root));
		for (int t = on[kept[k]] + 1; t < off[kept[k]] && t < (int) steps.size(); ++t)
			steps[t] = "-";
	}
	if (outside)
		out.notes.push_back(std::to_string(outside) + " notes are not in the scale of the score. They are written with # (the degree below, raised). Is the key line correct?");
	out.line = "theme " + name + " =";
	for (int b = 0; b < bars; ++b) {
		out.line += " |";
		for (int t = 0; t < barSteps; ++t)
			out.line += " " + steps[(size_t) b * barSteps + t];
	}
	out.line += " |";
	out.ok = true;
	return out;
}

} // namespace score
