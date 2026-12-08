#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace quantizz {
struct Scale { const char* name; int count; int notes[12]; };
// 12-TET offsets, verified against Ableton Live factory Scale presets.
static const Scale scales[] = {
    {"Major", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"Minor", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"Dorian", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"Mixolydian", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"Lydian", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"Phrygian", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"Locrian", 7, {0, 1, 3, 5, 6, 8, 10}},
    {"Whole Tone", 6, {0, 2, 4, 6, 8, 10}},
    {"Half-whole Dim.", 8, {0, 1, 3, 4, 6, 7, 9, 10}},
    {"Whole-half Dim.", 8, {0, 2, 3, 5, 6, 8, 9, 11}},
    {"Minor Blues", 6, {0, 3, 5, 6, 7, 10}},
    {"Minor Pentatonic", 5, {0, 3, 5, 7, 10}},
    {"Major Pentatonic", 5, {0, 2, 4, 7, 9}},
    {"Harmonic Minor", 7, {0, 2, 3, 5, 7, 8, 11}},
    {"Harmonic Major", 7, {0, 2, 4, 5, 7, 8, 11}},
    {"Dorian #4", 7, {0, 2, 3, 6, 7, 9, 10}},
    {"Phrygian Dominant", 7, {0, 1, 4, 5, 7, 8, 10}},
    {"Melodic Minor", 7, {0, 2, 3, 5, 7, 9, 11}},
    {"Lydian Augmented", 7, {0, 2, 4, 6, 8, 9, 11}},
    {"Lydian Dominant", 7, {0, 2, 4, 6, 7, 9, 10}},
    {"Super Locrian", 7, {0, 1, 3, 4, 6, 8, 10}},
    {"8-Tone Spanish", 8, {0, 1, 3, 4, 5, 6, 8, 10}},
    {"Bhairav", 7, {0, 1, 4, 5, 7, 8, 11}},
    {"Hungarian Minor", 7, {0, 2, 3, 6, 7, 8, 11}},
    {"Hirajoshi", 5, {0, 2, 3, 7, 8}},
    {"In-Sen", 5, {0, 1, 5, 7, 10}},
    {"Iwato", 5, {0, 1, 5, 6, 10}},
    {"Kumoi", 5, {0, 2, 3, 7, 9}},
    {"Pelog Selisir", 5, {0, 1, 3, 7, 8}},
    {"Pelog Tembung", 5, {0, 1, 5, 7, 8}},
    {"Messiaen 3", 9, {0, 2, 3, 4, 6, 7, 8, 10, 11}},
    {"Messiaen 4", 8, {0, 1, 2, 5, 6, 7, 8, 11}},
    {"Messiaen 5", 6, {0, 1, 5, 6, 7, 11}},
    {"Messiaen 6", 8, {0, 2, 4, 5, 6, 8, 10, 11}},
    {"Messiaen 7", 10, {0, 1, 2, 3, 5, 6, 7, 8, 9, 11}},
};
static const int scaleCount = sizeof(scales) / sizeof(scales[0]);
static const char* const roots[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
inline int scaleIndex(int i) { return std::max(0, std::min(scaleCount - 1, i)); }
inline int rootIndex(int i) { return std::max(0, std::min(11, i)); }
inline bool compatible(int a, int b) { return scales[scaleIndex(a)].count == scales[scaleIndex(b)].count; }

// Custom scale. A set of notes is 12 bits: bit i is the note i semitones above the root.
// On a SCALE knob, the position after the last scale is the custom scale.
static const int customIndex = scaleCount;
static const int allNotes = 0xFFF;
inline int maskOf(const Scale& s) {
    int mask = 0;
    for (int d = 0; d < s.count; ++d) mask |= 1 << (s.notes[d] % 12);
    return mask;
}
inline int maskCount(int mask) {
    int count = 0;
    for (int i = 0; i < 12; ++i) count += (mask >> i) & 1;
    return count;
}
// The notes are in ascending order. Degree 1 is the first note at or above the root.
inline Scale scaleFromMask(int mask) {
    Scale s = {"Custom", 0, {}};
    for (int i = 0; i < 12; ++i) if ((mask >> i) & 1) s.notes[s.count++] = i;
    return s;
}
// Index of the scale that has exactly these notes. -1 if there is none.
inline int matchScale(int mask) {
    for (int i = 0; i < scaleCount; ++i) if (maskOf(scales[i]) == (mask & allNotes)) return i;
    return -1;
}
// Number of notes at a position of a SCALE knob. The custom scale has `customCount` notes.
inline int noteCount(int index, int customCount) {
    return index >= customIndex ? customCount : scales[std::max(0, index)].count;
}
// Position for a target SCALE knob that must have `required` notes. If `requested` does not agree,
// this is the next position that agrees, in the direction of knob movement. If there is none, it is `current`.
inline int selectableTarget(int requested, int current, int required, int customCount) {
    requested = std::max(0, std::min(customIndex, requested));
    if (noteCount(requested, customCount) == required) return requested;
    int direction = requested >= current ? 1 : -1;
    for (int i = requested; i >= 0 && i <= customIndex; i += direction)
        if (noteCount(i, customCount) == required) return i;
    return current;
}

inline float quantize(float volts, int root, const Scale& s) {
    if (!std::isfinite(volts)) return 0.f;
    double pitch = double(volts) * 12.;
    root = rootIndex(root);
    double octave = std::floor((pitch - root) / 12.);
    double best = pitch, distance = std::numeric_limits<double>::infinity();
    // Include neighboring octaves so the top degree can round to the next tonic.
    for (int o = -1; o <= 1; ++o) for (int d = 0; d < s.count; ++d) {
        double candidate = root + 12. * (octave + o) + s.notes[d];
        double delta = std::abs(candidate - pitch);
        if (delta < distance || (delta == distance && candidate < best)) {
            best = candidate; distance = delta;
        }
    }
    return float(best / 12.);
}
inline float quantize(float volts, int root, int scale) { return quantize(volts, root, scales[scaleIndex(scale)]); }
// Return the scale degree only for an already tuned scale note.
inline int degreeIndex(float volts, int root, const Scale& s) {
    if (!std::isfinite(volts)) return -1;
    double relative = double(volts) * 12. - rootIndex(root);
    double note = std::round(relative);
    if (std::abs(relative - note) > 0.001) return -1;
    int pc = int(std::fmod(note, 12.));
    if (pc < 0) pc += 12;
    for (int d = 0; d < s.count; ++d) if (s.notes[d] == pc) return d;
    return -1;
}
inline int degreeIndex(float volts, int root, int scale) { return degreeIndex(volts, root, scales[scaleIndex(scale)]); }
inline int transposeSteps(float knob, float cv) {
    if (!std::isfinite(knob)) knob = 0.f;
    if (!std::isfinite(cv)) cv = 0.f;
    double sum = std::round(double(knob)) + std::round(double(cv));
    return int(std::max(-7., std::min(7., sum)));
}
inline float transpose(float volts, int root, const Scale& s, int steps) {
    if (!std::isfinite(volts)) return 0.f;
    steps = std::max(-7, std::min(7, steps));
    if (steps == 0) return volts;
    int degree = degreeIndex(volts, root, s);
    if (degree < 0) return volts;
    int shifted = degree + steps;
    int newDegree = (shifted % s.count + s.count) % s.count;
    int octaves = (shifted - newDegree) / s.count;
    int interval = s.notes[newDegree] - s.notes[degree] + 12 * octaves;
    return float(double(volts) + interval / 12.);
}
inline float transpose(float volts, int root, int scale, int steps) { return transpose(volts, root, scales[scaleIndex(scale)], steps); }
inline float convert(float volts, int sourceRoot, const Scale& source, int targetRoot, const Scale& target) {
    if (!std::isfinite(volts)) return 0.f;
    if (source.count != target.count) return volts;
    sourceRoot = rootIndex(sourceRoot); targetRoot = rootIndex(targetRoot);
    double relative = double(volts) * 12. - sourceRoot;
    double note = std::round(relative);
    // Recognition tolerance is 0.1 cent, not a quantization window.
    if (std::abs(relative - note) > 0.001) return volts;
    int pitchClass = int(std::fmod(note, 12.));
    if (pitchClass < 0) pitchClass += 12;
    for (int degree = 0; degree < source.count; ++degree) {
        if (source.notes[degree] == pitchClass) {
            // Add the degree-specific interval; never snap or requantize the voltage.
            int interval = targetRoot - sourceRoot + target.notes[degree] - source.notes[degree];
            return float(double(volts) + interval / 12.);
        }
    }
    return volts;
}
inline float convert(float volts, int sourceRoot, int sourceScale, int targetRoot, int targetScale) {
    return convert(volts, sourceRoot, scales[scaleIndex(sourceScale)], targetRoot, scales[scaleIndex(targetScale)]);
}
} // namespace quantizz
