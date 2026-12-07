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
inline int effectiveTarget(int target, int source, bool convertMode) {
    source = scaleIndex(source); target = scaleIndex(target);
    return convertMode && !compatible(target, source) ? source : target;
}
// Find the next selectable target in the direction of knob movement.
inline int selectableTarget(int requested, int current, int source, bool convertMode) {
    requested = scaleIndex(requested);
    current = effectiveTarget(current, source, convertMode);
    if (!convertMode || compatible(requested, source)) return requested;
    int direction = requested >= current ? 1 : -1;
    for (int i = requested; i >= 0 && i < scaleCount; i += direction)
        if (compatible(i, source)) return i;
    return current;
}
inline float quantize(float volts, int root, int scale) {
    if (!std::isfinite(volts)) return 0.f;
    const Scale& s = scales[scaleIndex(scale)];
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
// Return the scale degree only for an already tuned scale note.
inline int degreeIndex(float volts, int root, int scale) {
    if (!std::isfinite(volts)) return -1;
    double relative = double(volts) * 12. - rootIndex(root);
    double note = std::round(relative);
    if (std::abs(relative - note) > 0.001) return -1;
    int pc = int(std::fmod(note, 12.));
    if (pc < 0) pc += 12;
    const Scale& s = scales[scaleIndex(scale)];
    for (int d = 0; d < s.count; ++d) if (s.notes[d] == pc) return d;
    return -1;
}
inline int transposeSteps(float knob, float cv) {
    if (!std::isfinite(knob)) knob = 0.f;
    if (!std::isfinite(cv)) cv = 0.f;
    double sum = std::round(double(knob)) + std::round(double(cv));
    return int(std::max(-7., std::min(7., sum)));
}
inline float transpose(float volts, int root, int scale, int steps) {
    if (!std::isfinite(volts)) return 0.f;
    steps = std::max(-7, std::min(7, steps));
    if (steps == 0) return volts;
    int degree = degreeIndex(volts, root, scale);
    if (degree < 0) return volts;
    const Scale& s = scales[scaleIndex(scale)];
    int shifted = degree + steps;
    int newDegree = (shifted % s.count + s.count) % s.count;
    int octaves = (shifted - newDegree) / s.count;
    int interval = s.notes[newDegree] - s.notes[degree] + 12 * octaves;
    return float(double(volts) + interval / 12.);
}
inline float convert(float volts, int sourceRoot, int sourceScale, int targetRoot, int targetScale) {
    if (!std::isfinite(volts)) return 0.f;
    if (!compatible(sourceScale, targetScale)) return volts;
    sourceRoot = rootIndex(sourceRoot); targetRoot = rootIndex(targetRoot);
    double relative = double(volts) * 12. - sourceRoot;
    double note = std::round(relative);
    // Recognition tolerance is 0.1 cent, not a quantization window.
    if (std::abs(relative - note) > 0.001) return volts;
    int pitchClass = int(std::fmod(note, 12.));
    if (pitchClass < 0) pitchClass += 12;
    const Scale& source = scales[scaleIndex(sourceScale)];
    const Scale& target = scales[scaleIndex(targetScale)];
    for (int degree = 0; degree < source.count; ++degree) {
        if (source.notes[degree] == pitchClass) {
            // Add the degree-specific interval; never snap or requantize the voltage.
            int interval = targetRoot - sourceRoot + target.notes[degree] - source.notes[degree];
            return float(double(volts) + interval / 12.);
        }
    }
    return volts;
}
} // namespace quantizz
