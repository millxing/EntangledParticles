#pragma once

// MIDI files of a score (docs/SONGZ.md, "MIDI files").
//
// midiFiles() gives the files of one score as bytes: one file with all lanes (one track for each
// lane), one file for each lane, and one file with all drum lanes in one track. The caller writes
// them. No Rack code is necessary, so the module menu, the `score` tool and the tests use the same code.
//
// What goes into the files: the notes of note and ref lanes, the hits of drum and trig lanes, and
// the gates of gate lanes. A cv lane has no notes, so it is not in the files.

#include "ScoreCore.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace score {

static const int MIDI_PPQ = 480;       // ticks for each quarter note
static const int MIDI_DRUM_CHANNEL = 9;  // channel 10

struct MidiEvent {
	long tick = 0;
	int order = 0;  // at the same tick: 0 = note off, 1 = other, 2 = note on
	std::string bytes;
};

inline bool midiBefore(const MidiEvent& a, const MidiEvent& b) {
	if (a.tick != b.tick)
		return a.tick < b.tick;
	return a.order < b.order;
}

inline void midiNumber(std::string& out, unsigned long value, int bytes) {
	for (int i = bytes - 1; i >= 0; --i)
		out += (char) ((value >> (8 * i)) & 0xff);
}

// A number of variable length: seven bits in each byte, the highest bit says that more bytes follow.
inline void midiVariable(std::string& out, unsigned long value) {
	unsigned char stack[5];
	int n = 0;
	stack[n++] = (unsigned char) (value & 0x7f);
	while ((value >>= 7) > 0)
		stack[n++] = (unsigned char) ((value & 0x7f) | 0x80);
	while (n > 0)
		out += (char) stack[--n];
}

inline std::string midiMeta(int type, const std::string& data) {
	std::string out;
	out += (char) 0xff;
	out += (char) type;
	midiVariable(out, (unsigned long) data.size());
	out += data;
	return out;
}

// The tick of a time in beats. A beat is the note of the second number of the meter.
inline long midiTick(const Score& s, double beat) {
	const double ticks = std::max(0.0, beat) * MIDI_PPQ * 4.0 / s.meterD;
	return (long) std::floor(ticks + 0.5);
}

// One track as a file chunk. `events` do not have to be in order.
inline std::string midiChunk(std::vector<MidiEvent> events, long endTick) {
	std::stable_sort(events.begin(), events.end(), midiBefore);
	std::string data;
	long at = 0;
	for (size_t i = 0; i < events.size(); ++i) {
		midiVariable(data, (unsigned long) (events[i].tick - at));
		data += events[i].bytes;
		at = events[i].tick;
	}
	midiVariable(data, (unsigned long) std::max(0L, endTick - at));
	data += midiMeta(0x2f, "");
	std::string out = "MTrk";
	midiNumber(out, (unsigned long) data.size(), 4);
	return out + data;
}

inline void midiNote(std::vector<MidiEvent>& events, long on, long off, int channel, int pitch, int velocity) {
	pitch = std::max(0, std::min(127, pitch));
	velocity = std::max(1, std::min(127, velocity));
	off = std::max(off, on + 1);
	MidiEvent a;
	a.tick = on;
	a.order = 2;
	a.bytes += (char) (0x90 | channel);
	a.bytes += (char) pitch;
	a.bytes += (char) velocity;
	MidiEvent b;
	b.tick = off;
	b.order = 0;
	b.bytes += (char) (0x80 | channel);
	b.bytes += (char) pitch;
	b.bytes += (char) 0;
	events.push_back(a);
	events.push_back(b);
}

inline bool midiHas(const std::string& name, const char* part) {
	return name.find(part) != std::string::npos;
}

// The General MIDI drum note for the name of a drum lane. -1 = the name gives no drum.
inline int midiDrumByName(std::string name) {
	for (size_t i = 0; i < name.size(); ++i)
		name[i] = (char) std::tolower((unsigned char) name[i]);
	if (midiHas(name, "kick") || name == "bd" || midiHas(name, "bassdrum"))
		return 36;
	if (midiHas(name, "rim") || midiHas(name, "stick"))
		return 37;
	if (midiHas(name, "snare") || name == "sd" || name == "sn")
		return 38;
	if (midiHas(name, "clap"))
		return 39;
	if (midiHas(name, "open") || name == "oh")
		return 46;
	if (midiHas(name, "hat") || name == "hh" || name == "ch")
		return 42;
	if (midiHas(name, "ride"))
		return 51;
	if (midiHas(name, "crash") || midiHas(name, "cym"))
		return 49;
	if (midiHas(name, "tom"))
		return 45;
	if (midiHas(name, "shak"))
		return 70;
	if (midiHas(name, "tamb"))
		return 54;
	if (midiHas(name, "cow"))
		return 56;
	if (midiHas(name, "clave"))
		return 75;
	if (midiHas(name, "conga"))
		return 63;
	return -1;
}

// The note of each lane that plays hits or gates (drum, trig, gate). Each lane gets a different note:
// a drum that the name gives, or the next free note from 60. 0 for the other lanes.
inline std::vector<int> midiLaneNotes(const Score& s) {
	std::vector<int> notes(s.lanes.size(), 0);
	std::vector<bool> used(128, false);
	for (size_t i = 0; i < s.lanes.size(); ++i) {
		if (s.lanes[i].kind != LANE_DRUM)
			continue;
		const int note = midiDrumByName(s.lanes[i].name);
		if (note >= 0 && !used[note]) {
			notes[i] = note;
			used[note] = true;
		}
	}
	int next = 60;
	for (size_t i = 0; i < s.lanes.size(); ++i) {
		const LaneKind kind = s.lanes[i].kind;
		if ((kind != LANE_DRUM && kind != LANE_TRIG && kind != LANE_GATE) || notes[i] > 0)
			continue;
		while (next < 127 && used[next])
			next++;
		notes[i] = next;
		used[next] = true;
	}
	return notes;
}

// True if the lane has something for a MIDI file.
inline bool midiLanePlays(const Lane& lane) {
	if (lane.kind == LANE_NOTE || lane.kind == LANE_REF)
		return !lane.notes.empty();
	if (lane.kind == LANE_DRUM || lane.kind == LANE_TRIG)
		return !lane.hits.empty();
	if (lane.kind == LANE_GATE)
		return !lane.gates.empty();
	return false;
}

// The notes of one lane, with the `shift` of the lane. `note` is the note of a drum, trig or gate lane.
inline void midiLaneEvents(const Score& s, const Lane& lane, int channel, int note, std::vector<MidiEvent>& events) {
	const double shift = lane.kind == LANE_REF ? 0.0 : s.shiftBeats(lane);
	if (lane.kind == LANE_NOTE || lane.kind == LANE_REF) {
		for (size_t i = 0; i < lane.notes.size(); ++i) {
			const Note& n = lane.notes[i];
			for (size_t c = 0; c < n.midi.size(); ++c)
				midiNote(events, midiTick(s, n.on + shift), midiTick(s, n.off + shift), channel, n.midi[c], 100);
		}
	}
	else if (lane.kind == LANE_DRUM || lane.kind == LANE_TRIG) {
		// A hit is a sixteenth note long, or shorter if the next hit comes sooner.
		const double length = 0.25 * s.meterD / 4.0;
		for (size_t i = 0; i < lane.hits.size(); ++i) {
			const double on = lane.hits[i].t;
			double off = on + length;
			if (i + 1 < lane.hits.size())
				off = std::min(off, lane.hits[i + 1].t);
			midiNote(events, midiTick(s, on + shift), midiTick(s, off + shift), channel, note,
				lane.kind == LANE_DRUM ? lane.hits[i].velocity : 100);
		}
	}
	else if (lane.kind == LANE_GATE) {
		for (size_t i = 0; i < lane.gates.size(); ++i)
			midiNote(events, midiTick(s, lane.gates[i].on + shift), midiTick(s, lane.gates[i].off + shift), channel, note, 100);
	}
}

inline MidiEvent midiMetaEvent(long tick, int type, const std::string& data) {
	MidiEvent e;
	e.tick = tick;
	e.order = 1;
	e.bytes = midiMeta(type, data);
	return e;
}

// The first track: the title, the tempo, the meter, and one marker for each section.
inline std::string midiHeadTrack(const Score& s, const std::string& name) {
	std::vector<MidiEvent> events;
	events.push_back(midiMetaEvent(0, 0x03, name));
	// The tempo, and a new tempo at each section that has its own.
	double last = 0.0;
	for (size_t e = 0; e < std::max<size_t>(1, s.form.size()); ++e) {
		const double bpm = s.form.empty() ? s.tempo : s.tempoOfEntry((int) e);
		if (e > 0 && std::fabs(bpm - last) < 1e-9)
			continue;
		last = bpm;
		std::string tempo;
		midiNumber(tempo, (unsigned long) std::floor(60000000.0 / std::max(1.0, bpm) + 0.5), 3);
		events.push_back(midiMetaEvent(s.form.empty() ? 0 : midiTick(s, s.form[e].start), 0x51, tempo));
	}
	std::string meter;
	int power = 0;
	while ((1 << power) < s.meterD && power < 7)
		power++;
	meter += (char) std::max(1, std::min(255, s.meterN));
	meter += (char) power;
	meter += (char) 24;
	meter += (char) 8;
	events.push_back(midiMetaEvent(0, 0x58, meter));
	for (size_t e = 0; e < s.form.size(); ++e)
		events.push_back(midiMetaEvent(midiTick(s, s.form[e].start), 0x06, s.entryName((int) e)));
	return midiChunk(events, midiTick(s, s.length));
}

inline std::string midiHeader(int tracks) {
	std::string out = "MThd";
	midiNumber(out, 6, 4);
	midiNumber(out, 1, 2);  // format 1: tracks that play together
	midiNumber(out, (unsigned long) tracks, 2);
	midiNumber(out, MIDI_PPQ, 2);
	return out;
}

struct MidiFile {
	std::string name;   // the file name, with .mid
	std::string bytes;
	std::string about;  // one line for the person: what the file has
};

// A text that is safe as a part of a file name.
inline std::string midiSafeName(const std::string& text) {
	std::string out;
	for (size_t i = 0; i < text.size(); ++i) {
		const unsigned char c = (unsigned char) text[i];
		out += (std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '#') ? (char) c : '_';
	}
	return out.empty() ? "score" : out;
}

// All MIDI files of a score. `base` is the name of the song for the file names (no extension).
inline std::vector<MidiFile> midiFiles(const Score& s, const std::string& base) {
	std::vector<MidiFile> files;
	const std::string stem = midiSafeName(base);
	const std::vector<int> laneNotes = midiLaneNotes(s);
	const long end = midiTick(s, s.length);

	std::vector<int> lanes;
	std::vector<int> drums;
	for (size_t i = 0; i < s.lanes.size(); ++i) {
		if (!midiLanePlays(s.lanes[i]))
			continue;
		lanes.push_back((int) i);
		if (s.lanes[i].kind == LANE_DRUM)
			drums.push_back((int) i);
	}
	if (lanes.empty())
		return files;

	// The file with all lanes. Each lane that is not a drum gets its own channel, while there are channels.
	{
		MidiFile all;
		all.name = stem + ".mid";
		all.about = "all lanes, one track for each lane";
		all.bytes = midiHeader((int) lanes.size() + 1) + midiHeadTrack(s, s.title.empty() ? base : s.title);
		int channel = 0;
		for (size_t k = 0; k < lanes.size(); ++k) {
			const Lane& lane = s.lanes[lanes[k]];
			int use = MIDI_DRUM_CHANNEL;
			if (lane.kind != LANE_DRUM) {
				use = channel % 16;
				if (use == MIDI_DRUM_CHANNEL)
					use = ++channel % 16;
				channel++;
			}
			std::vector<MidiEvent> events;
			events.push_back(midiMetaEvent(0, 0x03, lane.name));
			midiLaneEvents(s, lane, use, laneNotes[lanes[k]], events);
			all.bytes += midiChunk(events, end);
		}
		files.push_back(all);
	}

	// One file for each lane.
	for (size_t k = 0; k < lanes.size(); ++k) {
		const Lane& lane = s.lanes[lanes[k]];
		const bool drum = lane.kind == LANE_DRUM;
		MidiFile one;
		one.name = stem + " - " + midiSafeName(lane.name) + ".mid";
		const int note = laneNotes[lanes[k]];
		one.about = lane.kind == LANE_NOTE ? "note lane" : lane.kind == LANE_REF ? "ref lane"
			: std::string(drum ? "drum lane" : lane.kind == LANE_TRIG ? "trig lane" : "gate lane") + ", note " + std::to_string(note);
		one.bytes = midiHeader(2) + midiHeadTrack(s, lane.name);
		std::vector<MidiEvent> events;
		events.push_back(midiMetaEvent(0, 0x03, lane.name));
		midiLaneEvents(s, lane, drum ? MIDI_DRUM_CHANNEL : 0, note, events);
		one.bytes += midiChunk(events, end);
		files.push_back(one);
	}

	// All drum lanes in one track, for a drum instrument.
	if (drums.size() > 1) {
		MidiFile kit;
		kit.name = stem + " - all drums.mid";
		kit.about = "all drum lanes in one track:";
		kit.bytes = midiHeader(2) + midiHeadTrack(s, "drums");
		std::vector<MidiEvent> events;
		events.push_back(midiMetaEvent(0, 0x03, "drums"));
		for (size_t k = 0; k < drums.size(); ++k) {
			midiLaneEvents(s, s.lanes[drums[k]], MIDI_DRUM_CHANNEL, laneNotes[drums[k]], events);
			kit.about += " " + s.lanes[drums[k]].name + " = note " + std::to_string(laneNotes[drums[k]]);
		}
		kit.bytes += midiChunk(events, end);
		files.push_back(kit);
	}
	return files;
}

} // namespace score
