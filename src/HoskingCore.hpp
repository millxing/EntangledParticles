#pragma once

// Hosking core: the melody generator and the step transport.
// This file has no VCV Rack dependencies, so the tests can compile it alone.

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace hosking {

static const int TRACK_COUNT = 4;
static const int MAX_STEPS = 64;
static const int MAX_VOICES = 8;
static const int MIN_SEED = 0;
static const int MAX_SEED = 10000;
static const int MIN_SHIFT = -8;
static const int MAX_SHIFT = 8;
static const int MIN_TRANSPOSE = -7;
static const int MAX_TRANSPOSE = 7;
static const int TEMPO_COUNT = 5;
static const double MAX_AR = 0.9;
static const int DEFAULT_ROOT = 5;         // F
static const int DEFAULT_SCALE_INDEX = 5;  // Minor / Aeolian
static constexpr double DEFAULT_DENSITY = 0.7;

// Gate length as a fraction of one step.
static const double GATE_FRACTION = 0.5;
// Step length used before two clock pulses have been measured.
static const double DEFAULT_STEP_SECONDS = 0.1;
// Typical melody size as a fraction of the dispersion limit.
// 0.4 means the limit is 2.5 times the typical deviation, so few notes hit the limit.
static const double SPREAD_GAIN = 0.4;
// Dispersion 1.0 lets the melody move this many semitones above and below the first note.
static const double MAX_HALF_RANGE_SEMITONES = 24.0;

template <typename T>
static T clampValue(T value, T low, T high) {
	if (value < low)
		return low;
	if (value > high)
		return high;
	return value;
}

static inline int positiveModulo(int value, int modulus) {
	if (modulus <= 0)
		return 0;
	int result = value % modulus;
	return result < 0 ? result + modulus : result;
}

static inline int floorDiv(int value, int divisor) {
	int quotient = value / divisor;
	int remainder = value % divisor;
	if (remainder != 0 && ((remainder < 0) != (divisor < 0)))
		quotient--;
	return quotient;
}

struct ScaleDefinition {
	const char* name;
	std::vector<int> intervals;
};

inline const std::vector<std::string>& rootNames() {
	static const std::vector<std::string> names = {
		"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
	};
	return names;
}

inline const std::vector<ScaleDefinition>& scaleDefinitions() {
	static const std::vector<ScaleDefinition> scales = {
		{"Major / Ionian", {0, 2, 4, 5, 7, 9, 11}},
		{"Dorian", {0, 2, 3, 5, 7, 9, 10}},
		{"Phrygian", {0, 1, 3, 5, 7, 8, 10}},
		{"Lydian", {0, 2, 4, 6, 7, 9, 11}},
		{"Mixolydian", {0, 2, 4, 5, 7, 9, 10}},
		{"Minor / Aeolian", {0, 2, 3, 5, 7, 8, 10}},
		{"Locrian", {0, 1, 3, 5, 6, 8, 10}},
		{"Major pentatonic", {0, 2, 4, 7, 9}},
		{"Minor pentatonic", {0, 3, 5, 7, 10}},
		{"Phrygian dominant", {0, 1, 4, 5, 7, 8, 10}},
		{"Chromatic", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}
	};
	return scales;
}

inline const char* tempoLabel(int tempo) {
	static const char* labels[TEMPO_COUNT] = {"x1/4", "x1/2", "x1", "x2", "x4"};
	return labels[clampValue(tempo, 0, TEMPO_COUNT - 1)];
}

// ---------------------------------------------------------------------------
// Random numbers. Each value depends only on (seed, step, salt), so the same
// settings always give the same sequence.
// ---------------------------------------------------------------------------

static const int SALT_INNOVATION = 0x4a31;
static const int SALT_GATE = 0x13f9;
static const int SALT_FIRST_NOTE = 0x2777;
static const int SALT_VARIATION_PICK = 0x5d11;
static const int SALT_VARIATION_DRAW = 0x6e53;

static inline uint64_t mixBits(uint64_t x) {
	x += 0x9e3779b97f4a7c15ULL;
	x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
	x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
	return x ^ (x >> 31);
}

// Uniform value in [0, 1).
static inline double randomUnit(int seed, uint64_t step, int salt) {
	uint64_t x = (uint64_t) (uint32_t) seed;
	x ^= (step + 0x632be59bd9b4e019ULL) * 0x9e3779b97f4a7c15ULL;
	x ^= ((uint64_t) (uint32_t) salt + 0x85157af5ULL) * 0xbf58476d1ce4e5b9ULL;
	return (double) (mixBits(x) >> 11) * (1.0 / 9007199254740992.0);
}

// Standard normal value (mean 0, standard deviation 1).
static inline double randomNormal(int seed, uint64_t step, int salt) {
	double u1 = clampValue(randomUnit(seed, step, salt), 1e-12, 1.0);
	double u2 = randomUnit(seed, step, salt + 0x2311);
	return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * 3.14159265358979323846 * u2);
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

struct TrackSettings {
	int seed = 5000;
	int steps = 16;
	double density = DEFAULT_DENSITY;     // gate probability, 0 to 1
	double difference = 0.5;  // fractional difference d, -1 to 1
	double ar = 0.0;          // AR(1) coefficient, -0.9 to 0.9
	double dispersion = 0.5;  // pitch range, 0 to 1
	int tempo = 2;            // index into x1/4, x1/2, x1, x2, x4
	int transpose = 0;        // scale degrees
	int shift = 0;            // steps
	double variation = 0.0;   // knob value, 0 to 1. See variationProbability().

	TrackSettings clamped() const {
		TrackSettings t = *this;
		t.seed = clampValue(t.seed, MIN_SEED, MAX_SEED);
		t.steps = clampValue(t.steps, 1, MAX_STEPS);
		t.density = clampValue(t.density, 0.0, 1.0);
		t.difference = clampValue(t.difference, -1.0, 1.0);
		t.ar = clampValue(t.ar, -MAX_AR, MAX_AR);
		t.dispersion = clampValue(t.dispersion, 0.0, 1.0);
		t.tempo = clampValue(t.tempo, 0, TEMPO_COUNT - 1);
		t.transpose = clampValue(t.transpose, MIN_TRANSPOSE, MAX_TRANSPOSE);
		t.shift = clampValue(t.shift, MIN_SHIFT, MAX_SHIFT);
		t.variation = clampValue(t.variation, 0.0, 1.0);
		return t;
	}
};

inline bool operator==(const TrackSettings& a, const TrackSettings& b) {
	return a.seed == b.seed && a.steps == b.steps && a.density == b.density
		&& a.difference == b.difference && a.ar == b.ar && a.dispersion == b.dispersion
		&& a.tempo == b.tempo && a.transpose == b.transpose && a.shift == b.shift
		&& a.variation == b.variation;
}
inline bool operator!=(const TrackSettings& a, const TrackSettings& b) {
	return !(a == b);
}

struct GlobalSettings {
	int root = DEFAULT_ROOT;
	int scaleIndex = DEFAULT_SCALE_INDEX;

	GlobalSettings clamped() const {
		GlobalSettings g = *this;
		g.root = clampValue(g.root, 0, 11);
		g.scaleIndex = clampValue(g.scaleIndex, 0, (int) scaleDefinitions().size() - 1);
		return g;
	}
};

inline bool operator==(const GlobalSettings& a, const GlobalSettings& b) {
	return a.root == b.root && a.scaleIndex == b.scaleIndex;
}
inline bool operator!=(const GlobalSettings& a, const GlobalSettings& b) {
	return !(a == b);
}

// ---------------------------------------------------------------------------
// Generator
// ---------------------------------------------------------------------------

struct Step {
	bool gate = false;
	int degree = 0;        // scale degree, 0 = root at octave 3
	double value = 0.0;    // deviation from the first note in semitones, before the scale is applied
	bool clipped = false;  // true if the value was outside the dispersion limit
};

typedef std::array<Step, MAX_STEPS> Sequence;
typedef std::array<double, MAX_STEPS> Series;

// MIDI note for a scale degree. Degree 0 is the root note at octave 3 (C3 = 48).
inline int midiNoteForDegree(const GlobalSettings& global, int degree) {
	const std::vector<int>& intervals = scaleDefinitions()[global.scaleIndex].intervals;
	int degreesPerOctave = (int) intervals.size();
	int octave = floorDiv(degree, degreesPerOctave);
	int index = positiveModulo(degree, degreesPerOctave);
	return 48 + global.root + octave * 12 + intervals[index];
}

// Response of the ARFIMA(1, d, 0) filter to one random draw.
// weights[k] is the effect of a draw on the value k steps later.
inline Series filterWeights(double difference, double ar) {
	Series fractional;
	Series weights;
	fractional[0] = 1.0;
	for (int k = 1; k < MAX_STEPS; ++k)
		fractional[k] = fractional[k - 1] * ((k - 1) + difference) / k;
	weights[0] = 1.0;
	for (int k = 1; k < MAX_STEPS; ++k)
		weights[k] = fractional[k] + ar * weights[k - 1];
	return weights;
}

// Expected size (root mean square) of the series over the played steps.
// It depends only on difference, AR, and steps. It does not depend on the seed.
// The series is divided by this value, so difference and AR change the shape
// of the melody and not its range.
inline double expectedSpread(const Series& weights, int steps) {
	if (steps <= 1)
		return 1.0;
	double variance = 0.0;     // variance of the value at step i
	double sum = 0.0;
	for (int i = 1; i < steps; ++i) {
		variance += weights[i - 1] * weights[i - 1];
		sum += variance;
	}
	double spread = std::sqrt(sum / (steps - 1));
	return spread > 1e-12 ? spread : 1.0;
}

// Probability that a step uses its own random draw, for a variation knob value.
// The curve is the knob value squared. One new draw also moves the notes after it,
// so a straight line changed too many notes at low knob values.
// Knob 0.1 = 1% of steps, 0.25 = 6%, 0.5 = 25%, 0.7 = 49%, 1.0 = 100%.
inline double variationProbability(double variation) {
	double v = clampValue(variation, 0.0, 1.0);
	return v * v;
}

// True if this step of this track uses its own random draw and not the draw of the theme.
// The pick uses a fixed uniform value for each step, so a higher variation keeps all
// the changed steps of a lower variation and adds more.
inline bool stepIsVaried(const TrackSettings& track, int trackIndex, int step) {
	if (track.variation <= 0.0)
		return false;
	if (track.variation >= 1.0)
		return true;
	return randomUnit(track.seed, (uint64_t) step, SALT_VARIATION_PICK + trackIndex * 0x101) < variationProbability(track.variation);
}

// Random draw for one step.
inline double innovation(const TrackSettings& track, int trackIndex, int step) {
	if (stepIsVaried(track, trackIndex, step))
		return randomNormal(track.seed, (uint64_t) step, SALT_VARIATION_DRAW + trackIndex * 0x101);
	return randomNormal(track.seed, (uint64_t) step, SALT_INNOVATION);
}

// The ARFIMA series, scaled so that its expected size over the played steps is 1.
// Step 0 is always 0, which is the first note.
inline Series generateSeries(const TrackSettings& source, int trackIndex) {
	TrackSettings track = source.clamped();
	Series weights = filterWeights(track.difference, track.ar);
	double spread = expectedSpread(weights, track.steps);
	Series draws;
	draws[0] = 0.0;
	for (int i = 1; i < MAX_STEPS; ++i)
		draws[i] = innovation(track, trackIndex, i);
	Series series;
	series[0] = 0.0;
	for (int i = 1; i < MAX_STEPS; ++i) {
		double sum = 0.0;
		for (int k = 0; k < i; ++k)
			sum += weights[k] * draws[i - k];
		series[i] = sum / spread;
	}
	return series;
}

// The first note depends only on the seed, so all variations start on the same note.
// 25%: root at octave 3. 25%: root at octave 4. 50%: one of the notes between them.
inline int chooseFirstDegree(const GlobalSettings& global, const TrackSettings& track) {
	int degreesPerOctave = (int) scaleDefinitions()[global.scaleIndex].intervals.size();
	double r = randomUnit(track.seed, 0, SALT_FIRST_NOTE);
	if (r < 0.25)
		return 0;
	if (r < 0.50)
		return degreesPerOctave;
	int interiorCount = degreesPerOctave - 1;
	if (interiorCount <= 0)
		return 0;
	int interiorIndex = clampValue((int) std::floor(((r - 0.50) / 0.50) * interiorCount), 0, interiorCount - 1);
	return 1 + interiorIndex;
}

inline bool gateForStep(const TrackSettings& track, int step) {
	if (track.density <= 0.0)
		return false;
	if (track.density >= 1.0)
		return true;
	return randomUnit(track.seed, (uint64_t) step, SALT_GATE) < track.density;
}

inline Sequence generateSequence(const GlobalSettings& sourceGlobal, const TrackSettings& sourceTrack, int trackIndex) {
	GlobalSettings global = sourceGlobal.clamped();
	TrackSettings track = sourceTrack.clamped();
	Series series = generateSeries(track, trackIndex);
	int firstDegree = chooseFirstDegree(global, track);
	int firstMidi = midiNoteForDegree(global, firstDegree);
	double halfRange = track.dispersion * MAX_HALF_RANGE_SEMITONES;

	// Scale notes that are inside the dispersion limit.
	int degreesPerOctave = (int) scaleDefinitions()[global.scaleIndex].intervals.size();
	// Fixed arrays: an expander can change settings many times each second, and the
	// audio thread must not ask the system for memory. 12 notes x 2 octaves x 2 directions + margin.
	int radius = degreesPerOctave * 2 + 2;
	static const int MAX_CANDIDATES = 64;
	int degrees[MAX_CANDIDATES];
	int offsets[MAX_CANDIDATES];
	int candidateCount = 0;
	for (int degree = firstDegree - radius; degree <= firstDegree + radius && candidateCount < MAX_CANDIDATES; ++degree) {
		int offset = midiNoteForDegree(global, degree) - firstMidi;
		if (std::fabs((double) offset) <= halfRange + 1e-9) {
			degrees[candidateCount] = degree;
			offsets[candidateCount] = offset;
			candidateCount++;
		}
	}

	Sequence sequence;
	for (int i = 0; i < MAX_STEPS; ++i) {
		Step step;
		step.value = series[i] * SPREAD_GAIN * halfRange;
		step.clipped = std::fabs(step.value) > halfRange + 1e-9;
		step.degree = firstDegree;
		double bestDistance = 1e18;
		for (int n = 0; n < candidateCount; ++n) {
			double distance = std::fabs(offsets[n] - step.value);
			if (distance < bestDistance) {
				bestDistance = distance;
				step.degree = degrees[n];
			}
		}
		step.gate = gateForStep(track, i);
		sequence[i] = step;
	}
	return sequence;
}

// ---------------------------------------------------------------------------
// Engine: four tracks, clock handling, and poly voice assignment.
// ---------------------------------------------------------------------------

// One note of a track on a time line, for a piano roll.
struct RollNote {
	double start;    // in clocks, from the start of the window
	double length;   // in clocks
	int midiNote;
	int step;        // step of the track's loop that holds this note (0 = first)
};

struct TrackOutput {
	bool gate = false;
	int midiNote = 60;
	float pitchVolts = 0.f;
	double gateRemaining = 0.0;
};

class Engine {
public:
	GlobalSettings global;
	std::array<TrackSettings, TRACK_COUNT> tracks;
	std::array<Sequence, TRACK_COUNT> sequences;

	std::array<TrackOutput, TRACK_COUNT> outputs;
	std::array<std::array<float, MAX_VOICES>, TRACK_COUNT> voicePitchVolts;
	std::array<std::array<bool, MAX_VOICES>, TRACK_COUNT> voiceGates;
	std::array<std::array<double, MAX_VOICES>, TRACK_COUNT> voiceGateRemaining;
	std::array<int, TRACK_COUNT> nextVoice;
	// Poly channels of each track. 1 = mono: a new note replaces the previous note.
	// More than 1: each new note goes to the next channel, and earlier notes ring on their own channels.
	std::array<int, TRACK_COUNT> voiceCounts;
	// Step position of each track. -1 means "before the first clock".
	// The position is not counted step by step. It is calculated from the number of
	// clocks since the last reset, the tempo, and the steps of the track. Thus two tracks
	// with the same tempo and steps are always on the same step, whatever was changed before.
	std::array<int, TRACK_COUNT> positions;
	// A muted track gives no gates, but it continues to count steps. Thus it is in the
	// correct place when you remove the mute.
	std::array<bool, TRACK_COUNT> muted;

	Engine() {
		muted.fill(false);
		voiceCounts.fill(1);
		clearTransport();
		for (int t = 0; t < TRACK_COUNT; ++t)
			regenerate(t);
	}

	void setGlobal(const GlobalSettings& next) {
		GlobalSettings clamped = next.clamped();
		if (clamped == global)
			return;
		bool notesChanged = clamped.root != global.root || clamped.scaleIndex != global.scaleIndex;
		global = clamped;
		if (notesChanged) {
			for (int t = 0; t < TRACK_COUNT; ++t)
				regenerate(t);
		}
	}

	// Set the poly channels of one track. Notes on channels that are removed stop immediately.
	void setVoiceCount(int t, int count) {
		if (t < 0 || t >= TRACK_COUNT)
			return;
		count = clampValue(count, 1, MAX_VOICES);
		if (count == voiceCounts[t])
			return;
		voiceCounts[t] = count;
		nextVoice[t] = positiveModulo(nextVoice[t], count);
		for (int v = count; v < MAX_VOICES; ++v) {
			voiceGates[t][v] = false;
			voiceGateRemaining[t][v] = 0.0;
		}
	}

	void setTrack(int t, const TrackSettings& next) {
		if (t < 0 || t >= TRACK_COUNT)
			return;
		TrackSettings clamped = next.clamped();
		if (clamped == tracks[t])
			return;
		bool timingChanged = clamped.tempo != tracks[t].tempo || clamped.steps != tracks[t].steps;
		tracks[t] = clamped;
		regenerate(t);
		if (timingChanged) {
			// Stop the extra steps of the old tempo. The next clock puts the track on the correct step.
			subStepsRemaining[t] = 0;
			if (positions[t] >= 0)
				positions[t] = (int) (stepCount[t] % (uint64_t) clamped.steps);
		}
	}

	// Mute or play a track. A mute stops the notes of the track immediately.
	void setMuted(int t, bool mute) {
		if (t < 0 || t >= TRACK_COUNT || muted[t] == mute)
			return;
		muted[t] = mute;
		if (mute) {
			outputs[t].gate = false;
			outputs[t].gateRemaining = 0.0;
			voiceGates[t].fill(false);
			voiceGateRemaining[t].fill(0.0);
		}
	}

	void regenerate(int t) {
		sequences[t] = generateSequence(global, tracks[t], t);
	}

	void clearTransport() {
		for (int t = 0; t < TRACK_COUNT; ++t) {
			outputs[t] = TrackOutput();
			voicePitchVolts[t].fill(0.f);
			voiceGates[t].fill(false);
			voiceGateRemaining[t].fill(0.0);
			nextVoice[t] = 0;
			positions[t] = -1;
			stepCount[t] = 0;
			subStepsRemaining[t] = 0;
			subStepTimer[t] = 0.0;
			subStepInterval[t] = 0.0;
		}
		clockCounter = 0;
		currentTime = 0.0;
		lastClockTime = 0.0;
		clockInterval = 0.0;
		hasLastClock = false;
		hasClockInterval = false;
	}

	// Advance time. Ends gates and plays the extra steps of the x2 and x4 tempos.
	void processTime(double deltaSeconds) {
		if (deltaSeconds <= 0.0)
			return;
		currentTime += deltaSeconds;
		for (int t = 0; t < TRACK_COUNT; ++t) {
			TrackOutput& output = outputs[t];
			if (output.gateRemaining > 0.0) {
				output.gateRemaining -= deltaSeconds;
				if (output.gateRemaining <= 0.0) {
					output.gateRemaining = 0.0;
					output.gate = false;
				}
			}
			for (int v = 0; v < MAX_VOICES; ++v) {
				if (voiceGateRemaining[t][v] > 0.0) {
					voiceGateRemaining[t][v] -= deltaSeconds;
					if (voiceGateRemaining[t][v] <= 0.0) {
						voiceGateRemaining[t][v] = 0.0;
						voiceGates[t][v] = false;
					}
				}
			}
			double remaining = deltaSeconds;
			while (subStepsRemaining[t] > 0) {
				if (remaining < subStepTimer[t]) {
					subStepTimer[t] -= remaining;
					break;
				}
				remaining -= subStepTimer[t];
				playStep(t, stepCount[t] + 1);
				subStepsRemaining[t]--;
				subStepTimer[t] = subStepInterval[t];
			}
		}
	}

	void clockPulse() {
		if (hasLastClock) {
			double measured = currentTime - lastClockTime;
			if (measured > 1e-9) {
				clockInterval = measured;
				hasClockInterval = true;
			}
		}
		lastClockTime = currentTime;
		hasLastClock = true;

		for (int t = 0; t < TRACK_COUNT; ++t) {
			subStepsRemaining[t] = 0;
			int divider = tempoDivider(tracks[t].tempo);
			int multiplier = tempoMultiplier(tracks[t].tempo);
			// A slow track (x1/2, x1/4) starts a step only on each 2nd or 4th clock.
			if (clockCounter % (uint64_t) divider != 0)
				continue;
			playStep(t, stepCountAtClock(t, clockCounter));
			if (multiplier > 1) {
				subStepsRemaining[t] = multiplier - 1;
				subStepInterval[t] = clockSeconds() / multiplier;
				subStepTimer[t] = subStepInterval[t];
			}
		}
		clockCounter++;
	}

	// After a reset, the next clock plays step 1 on each track.
	void resetPulse() {
		clockCounter = 0;
		for (int t = 0; t < TRACK_COUNT; ++t) {
			positions[t] = -1;
			stepCount[t] = 0;
			subStepsRemaining[t] = 0;
			outputs[t].gate = false;
			outputs[t].gateRemaining = 0.0;
			nextVoice[t] = 0;
			voiceGates[t].fill(false);
			voiceGateRemaining[t].fill(0.0);
		}
	}

	static int tempoMultiplier(int tempo) {
		return tempo == 3 ? 2 : (tempo == 4 ? 4 : 1);
	}

	static int tempoDivider(int tempo) {
		return tempo == 0 ? 4 : (tempo == 1 ? 2 : 1);
	}

	// Number of steps that a track has started when clock number `clock` arrives
	// (clock 0 is the first clock after a reset). The step that plays on that clock has this number.
	uint64_t stepCountAtClock(int t, uint64_t clock) const {
		return clock * (uint64_t) tempoMultiplier(tracks[t].tempo) / (uint64_t) tempoDivider(tracks[t].tempo);
	}

	// The notes that a track plays in the window that starts at clock `firstClock` and is
	// `clocks` long. This uses the same calculation as playback, so it is correct for the
	// future and for the past. The callback gets one RollNote for each note.
	template <typename Callback>
	void forEachNote(int t, uint64_t firstClock, int clocks, Callback callback) const {
		const TrackSettings& track = tracks[t];
		uint64_t multiplier = (uint64_t) tempoMultiplier(track.tempo);
		uint64_t divider = (uint64_t) tempoDivider(track.tempo);
		double stepClocks = (double) divider / (double) multiplier;
		// First step that starts at or after the start of the window, and at or after its end.
		uint64_t firstStep = (firstClock * multiplier + divider - 1) / divider;
		uint64_t endStep = ((firstClock + (uint64_t) clocks) * multiplier + divider - 1) / divider;
		for (uint64_t k = firstStep; k < endStep; ++k) {
			int index = positiveModulo((int) (k % (uint64_t) track.steps) + track.shift, track.steps);
			const Step& step = sequences[t][index];
			if (!step.gate)
				continue;
			RollNote note;
			note.start = (double) k * stepClocks - (double) firstClock;
			note.length = stepClocks * GATE_FRACTION;
			note.midiNote = midiNoteForDegree(global, step.degree + track.transpose);
			note.step = index;
			callback(note);
		}
	}

	// Length of the loop of a track, in clocks. 16 steps at x1/2 = 32 clocks.
	double loopClocks(int t) const {
		return (double) tracks[t].steps * tempoDivider(tracks[t].tempo) / tempoMultiplier(tracks[t].tempo);
	}

	// Where a track reads its loop at this moment, in steps, for a playhead on a display.
	// The whole part is the step (with shift), and the fraction is the time inside the step.
	// -1 before the first clock.
	double playheadSteps(int t) const {
		if (positions[t] < 0 || clockCounter == 0)
			return -1.0;
		double stepClocks = (double) tempoDivider(tracks[t].tempo) / tempoMultiplier(tracks[t].tempo);
		double now = (double) (clockCounter - 1) + clockPhase();
		double fraction = clampValue((now - (double) stepCount[t] * stepClocks) / stepClocks, 0.0, 0.999);
		return (double) sequenceIndex(t) + fraction;
	}

	// Time since the last clock, as a fraction of the time between clocks (0 to 1). For displays.
	double clockPhase() const {
		if (!hasLastClock)
			return 0.0;
		return clampValue((currentTime - lastClockTime) / clockSeconds(), 0.0, 1.0);
	}

	// Number of clocks since the last reset. Saved with the patch.
	uint64_t clockCount() const {
		return clockCounter;
	}

	// Continue from a saved clock count (patch load).
	void setClockCount(uint64_t count) {
		clockCounter = count;
		for (int t = 0; t < TRACK_COUNT; ++t) {
			subStepsRemaining[t] = 0;
			if (count == 0) {
				positions[t] = -1;
				stepCount[t] = 0;
				continue;
			}
			// The last step that this track started before the saved point.
			uint64_t lastClock = (count - 1) / (uint64_t) tempoDivider(tracks[t].tempo) * (uint64_t) tempoDivider(tracks[t].tempo);
			stepCount[t] = stepCountAtClock(t, lastClock) + (uint64_t) (tempoMultiplier(tracks[t].tempo) - 1);
			positions[t] = (int) (stepCount[t] % (uint64_t) tracks[t].steps);
		}
	}

	double clockSeconds() const {
		return hasClockInterval ? clockInterval : DEFAULT_STEP_SECONDS;
	}

	double trackStepSeconds(int t) const {
		int multiplier = tempoMultiplier(tracks[t].tempo);
		if (multiplier > 1)
			return clockSeconds() / multiplier;
		return clockSeconds() * tempoDivider(tracks[t].tempo);
	}

	// The step of the sequence that a track reads at its current position.
	int sequenceIndex(int t) const {
		if (positions[t] < 0)
			return -1;
		return positiveModulo(positions[t] + tracks[t].shift, tracks[t].steps);
	}

	static std::string noteName(int midiNote) {
		return rootNames()[positiveModulo(midiNote, 12)] + std::to_string(floorDiv(midiNote, 12) - 1);
	}

private:
	// Number of the step that each track plays now, counted from the last reset.
	std::array<uint64_t, TRACK_COUNT> stepCount;
	std::array<int, TRACK_COUNT> subStepsRemaining;
	std::array<double, TRACK_COUNT> subStepTimer;
	std::array<double, TRACK_COUNT> subStepInterval;
	uint64_t clockCounter = 0;
	double currentTime = 0.0;
	double lastClockTime = 0.0;
	double clockInterval = 0.0;
	bool hasLastClock = false;
	bool hasClockInterval = false;

	// Play step number `count` of a track (counted from the last reset).
	void playStep(int t, uint64_t count) {
		const TrackSettings& track = tracks[t];
		stepCount[t] = count;
		positions[t] = (int) (count % (uint64_t) track.steps);
		const Step& step = sequences[t][sequenceIndex(t)];
		TrackOutput& output = outputs[t];
		bool gate = step.gate && !muted[t];
		output.gate = gate;
		output.gateRemaining = gate ? trackStepSeconds(t) * GATE_FRACTION : 0.0;
		if (!gate) {
			// Mono: a rest ends the gate. Poly: earlier notes ring until their own gate ends.
			if (voiceCounts[t] <= 1) {
				voiceGates[t][0] = false;
				voiceGateRemaining[t][0] = 0.0;
			}
			return;
		}
		output.midiNote = midiNoteForDegree(global, step.degree + track.transpose);
		output.pitchVolts = (output.midiNote - 60) / 12.f;
		int voice = voiceCounts[t] <= 1 ? 0 : nextVoice[t];
		voicePitchVolts[t][voice] = output.pitchVolts;
		voiceGates[t][voice] = true;
		voiceGateRemaining[t][voice] = output.gateRemaining;
		nextVoice[t] = positiveModulo(voice + 1, voiceCounts[t]);
	}
};

} // namespace hosking
