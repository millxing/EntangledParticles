// Tests for the Hosking generator and transport. No VCV Rack code is necessary.
// Run with: make test

#include "HoskingCore.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace hosking;

static int failures = 0;

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool sameNotes(const Sequence& a, const Sequence& b) {
	for (int i = 0; i < MAX_STEPS; ++i) {
		if (a[i].degree != b[i].degree)
			return false;
	}
	return true;
}

static bool sameGates(const Sequence& a, const Sequence& b) {
	for (int i = 0; i < MAX_STEPS; ++i) {
		if (a[i].gate != b[i].gate)
			return false;
	}
	return true;
}

static void clock(Engine& engine, double seconds = 1.0) {
	engine.processTime(seconds);
	engine.clockPulse();
}

static void testDefaults() {
	Engine engine;
	CHECK(rootNames()[engine.global.root] == "F");
	CHECK(std::string(scaleDefinitions()[engine.global.scaleIndex].name) == "Minor / Aeolian");
	for (int t = 0; t < TRACK_COUNT; ++t) {
		CHECK(engine.voiceCounts[t] == 1);
		CHECK(engine.tracks[t].density == 0.7);
		CHECK(engine.tracks[t].seed == 5000);
		CHECK(engine.tracks[t].steps == 16);
		CHECK(engine.positions[t] == -1);
	}
}

static void testDeterministic() {
	GlobalSettings global;
	TrackSettings track;
	track.seed = 1234;
	track.ar = -0.4;
	track.variation = 0.3;
	CHECK(sameNotes(generateSequence(global, track, 2), generateSequence(global, track, 2)));
	TrackSettings other = track;
	other.seed = 1235;
	CHECK(!sameNotes(generateSequence(global, track, 2), generateSequence(global, other, 2)));
}

static void testClampsSettings() {
	TrackSettings track;
	track.seed = 99999;
	track.steps = 0;
	track.difference = 3.0;
	track.ar = -5.0;
	track.variation = 2.0;
	TrackSettings c = track.clamped();
	CHECK(c.seed == MAX_SEED);
	CHECK(c.steps == 1);
	CHECK(c.difference == 1.0);
	CHECK(c.ar == -MAX_AR);
	CHECK(c.variation == 1.0);
}

static void testWhiteNoiseCase() {
	// With difference 0 and AR 0, each value is one random draw with no memory.
	Series weights = filterWeights(0.0, 0.0);
	CHECK(weights[0] == 1.0);
	for (int k = 1; k < MAX_STEPS; ++k)
		CHECK(weights[k] == 0.0);
	CHECK(std::fabs(expectedSpread(weights, 16) - 1.0) < 1e-12);
}

static void testRandomWalkCase() {
	// With difference 1, each value is the sum of all earlier draws.
	Series weights = filterWeights(1.0, 0.0);
	for (int k = 0; k < MAX_STEPS; ++k)
		CHECK(std::fabs(weights[k] - 1.0) < 1e-12);
}

static void testArWeights() {
	// With difference 0, the AR response is ar^k.
	Series weights = filterWeights(0.0, 0.5);
	for (int k = 0; k < 10; ++k)
		CHECK(std::fabs(weights[k] - std::pow(0.5, k)) < 1e-12);
}

static void testFirstStepIsFirstNote() {
	GlobalSettings global;
	for (int seed = 0; seed < 50; ++seed) {
		TrackSettings track;
		track.seed = seed;
		Sequence sequence = generateSequence(global, track, 0);
		CHECK(sequence[0].value == 0.0);
		CHECK(sequence[0].degree == chooseFirstDegree(global, track));
		CHECK(sequence[0].degree >= 0 && sequence[0].degree <= 7);
	}
}

static void testDispersionZeroHoldsOneNote() {
	GlobalSettings global;
	TrackSettings track;
	track.dispersion = 0.0;
	Sequence sequence = generateSequence(global, track, 0);
	for (int i = 1; i < MAX_STEPS; ++i)
		CHECK(sequence[i].degree == sequence[0].degree);
}

static void testNotesStayInRange() {
	GlobalSettings global;
	global.scaleIndex = 8;  // minor pentatonic
	global.root = 3;
	double settings[][2] = {{-1.0, -0.9}, {0.0, 0.0}, {1.0, 0.9}, {1.0, 0.0}};
	for (auto& s : settings) {
		for (int seed = 0; seed < 100; ++seed) {
			TrackSettings track;
			track.seed = seed * 31;
			track.difference = s[0];
			track.ar = s[1];
			track.dispersion = 0.25;  // 6 semitones each way
			track.steps = 64;
			Sequence sequence = generateSequence(global, track, 0);
			int first = midiNoteForDegree(global, sequence[0].degree);
			for (int i = 0; i < MAX_STEPS; ++i)
				CHECK(std::abs(midiNoteForDegree(global, sequence[i].degree) - first) <= 6);
		}
	}
}

// The main fix: difference and AR must not change the range of the melody.
static void testRangeDoesNotDependOnDifferenceOrAr() {
	GlobalSettings global;
	double settings[][2] = {{-1.0, 0.0}, {0.0, 0.0}, {0.5, 0.0}, {1.0, 0.0}, {1.0, 0.9}, {-1.0, -0.9}, {0.6, -0.6}, {-0.5, 0.7}};
	int lengths[] = {8, 16, 64};
	for (auto& s : settings) {
		for (int steps : lengths) {
			double sumSquares = 0.0;
			long count = 0;
			long clipped = 0;
			for (int seed = 0; seed < 500; ++seed) {
				TrackSettings track;
				track.seed = seed * 13 + 5;
				track.difference = s[0];
				track.ar = s[1];
				track.steps = steps;
				track.dispersion = 0.5;
				Sequence sequence = generateSequence(global, track, 0);
				for (int i = 1; i < steps; ++i) {
					double relative = sequence[i].value / (0.5 * MAX_HALF_RANGE_SEMITONES);
					sumSquares += relative * relative;
					count++;
					if (sequence[i].clipped)
						clipped++;
				}
			}
			double rms = std::sqrt(sumSquares / count);
			CHECK(std::fabs(rms - SPREAD_GAIN) < 0.04);
			CHECK((double) clipped / count < 0.06);
		}
	}
}

static void testVariationZeroMatchesTheme() {
	GlobalSettings global;
	TrackSettings track;
	Sequence theme = generateSequence(global, track, 0);
	for (int t = 1; t < TRACK_COUNT; ++t)
		CHECK(sameNotes(theme, generateSequence(global, track, t)));
}

static void testVariationChangesNotesButNotGates() {
	GlobalSettings global;
	TrackSettings theme;
	theme.density = 0.5;
	TrackSettings varied = theme;
	varied.variation = 1.0;
	Sequence a = generateSequence(global, theme, 1);
	Sequence b = generateSequence(global, varied, 1);
	CHECK(!sameNotes(a, b));
	CHECK(sameGates(a, b));
	CHECK(a[0].degree == b[0].degree);
	// Each track gets its own variation.
	CHECK(!sameNotes(generateSequence(global, varied, 1), generateSequence(global, varied, 2)));
}

static void testVariationStartsTheSameThenDiverges() {
	int checked = 0;
	for (int seed = 0; seed < 200; ++seed) {
		TrackSettings theme;
		theme.seed = seed;
		theme.steps = 64;
		TrackSettings varied = theme;
		varied.variation = 0.3;  // 9% of steps
		int firstVaried = -1;
		for (int i = 1; i < MAX_STEPS && firstVaried < 0; ++i) {
			if (stepIsVaried(varied, 1, i))
				firstVaried = i;
		}
		if (firstVaried < 0)
			continue;
		Series a = generateSeries(theme, 1);
		Series b = generateSeries(varied, 1);
		for (int i = 0; i < firstVaried; ++i)
			CHECK(a[i] == b[i]);
		CHECK(a[firstVaried] != b[firstVaried]);
		checked++;
	}
	CHECK(checked > 150);
}

static void testVariationIsNested() {
	// A higher variation keeps every changed step of a lower variation.
	for (int seed = 0; seed < 50; ++seed) {
		TrackSettings low;
		low.seed = seed;
		low.variation = 0.2;
		TrackSettings high = low;
		high.variation = 0.6;
		int lowCount = 0;
		int highCount = 0;
		for (int i = 1; i < MAX_STEPS; ++i) {
			bool inLow = stepIsVaried(low, 3, i);
			bool inHigh = stepIsVaried(high, 3, i);
			if (inLow)
				CHECK(inHigh);
			lowCount += inLow;
			highCount += inHigh;
		}
		CHECK(highCount >= lowCount);
	}
}

static void testVariationCurve() {
	CHECK(variationProbability(0.0) == 0.0);
	CHECK(variationProbability(1.0) == 1.0);
	CHECK(std::fabs(variationProbability(0.5) - 0.25) < 1e-12);
	CHECK(std::fabs(variationProbability(0.1) - 0.01) < 1e-12);
	// The share of steps with a new draw follows the curve.
	long varied = 0;
	long count = 0;
	for (int seed = 0; seed < 2000; ++seed) {
		TrackSettings track;
		track.seed = seed;
		track.variation = 0.5;
		for (int i = 1; i < MAX_STEPS; ++i) {
			varied += stepIsVaried(track, 2, i);
			count++;
		}
	}
	CHECK(std::fabs((double) varied / count - 0.25) < 0.01);
}

static void testDensityIsNested() {
	TrackSettings low;
	low.density = 0.3;
	TrackSettings high = low;
	high.density = 0.8;
	TrackSettings none = low;
	none.density = 0.0;
	TrackSettings all = low;
	all.density = 1.0;
	int lowCount = 0;
	int highCount = 0;
	for (int i = 0; i < MAX_STEPS; ++i) {
		if (gateForStep(low, i))
			CHECK(gateForStep(high, i));
		lowCount += gateForStep(low, i);
		highCount += gateForStep(high, i);
		CHECK(!gateForStep(none, i));
		CHECK(gateForStep(all, i));
	}
	CHECK(highCount > lowCount);
}

static void testNotesAreInScale() {
	GlobalSettings global;
	global.root = 2;        // D
	global.scaleIndex = 7;  // major pentatonic: 0 2 4 7 9
	TrackSettings track;
	track.dispersion = 1.0;
	Sequence sequence = generateSequence(global, track, 0);
	for (int i = 0; i < MAX_STEPS; ++i) {
		int pitchClass = positiveModulo(midiNoteForDegree(global, sequence[i].degree) - 2, 12);
		CHECK(pitchClass == 0 || pitchClass == 2 || pitchClass == 4 || pitchClass == 7 || pitchClass == 9);
	}
}

static void testClockAndReset() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.steps = 4;
	track.density = 1.0;
	engine.setTrack(0, track);
	clock(engine);
	CHECK(engine.positions[0] == 0);
	CHECK(engine.outputs[0].gate);
	clock(engine);
	clock(engine);
	clock(engine);
	CHECK(engine.positions[0] == 3);
	clock(engine);
	CHECK(engine.positions[0] == 0);
	clock(engine);
	engine.resetPulse();
	CHECK(engine.positions[0] == -1);
	CHECK(!engine.outputs[0].gate);
	clock(engine);
	CHECK(engine.positions[0] == 0);
}

static void testGateLength() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.density = 1.0;
	engine.setTrack(0, track);
	clock(engine, 1.0);
	clock(engine, 1.0);  // the clock interval is now 1 second
	CHECK(engine.voiceGates[0][0]);
	engine.processTime(0.49);
	CHECK(engine.voiceGates[0][0]);
	engine.processTime(0.02);
	CHECK(!engine.voiceGates[0][0]);
}

static void testTempo() {
	Engine engine;
	TrackSettings fast = engine.tracks[0];
	fast.tempo = 4;  // x4
	fast.steps = 64;
	TrackSettings slow = fast;
	slow.tempo = 0;  // x1/4
	TrackSettings half = fast;
	half.tempo = 1;  // x1/2
	TrackSettings twice = fast;
	twice.tempo = 3; // x2
	engine.setTrack(0, fast);
	engine.setTrack(1, slow);
	engine.setTrack(2, half);
	engine.setTrack(3, twice);
	clock(engine, 1.0);
	// Eight more clocks, one second apart, in small time steps.
	for (int pulse = 0; pulse < 8; ++pulse) {
		for (int i = 0; i < 1000; ++i)
			engine.processTime(0.001);
		engine.clockPulse();
	}
	CHECK(engine.positions[0] == 32);  // 8 clocks x 4 steps
	CHECK(engine.positions[1] == 2);   // 8 clocks / 4
	CHECK(engine.positions[2] == 4);   // 8 clocks / 2
	CHECK(engine.positions[3] == 16);  // 8 clocks x 2 steps
}

static void testShiftAndTranspose() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.steps = 8;
	track.density = 1.0;
	track.dispersion = 1.0;
	engine.setTrack(0, track);
	TrackSettings moved = track;
	moved.shift = 3;
	moved.transpose = 2;
	engine.setTrack(1, moved);
	CHECK(sameNotes(engine.sequences[0], engine.sequences[1]));
	clock(engine);
	CHECK(engine.sequenceIndex(0) == 0);
	CHECK(engine.sequenceIndex(1) == 3);
	int expected = midiNoteForDegree(engine.global, engine.sequences[0][3].degree + 2);
	CHECK(engine.outputs[1].midiNote == expected);
	TrackSettings back = track;
	back.shift = -1;
	engine.setTrack(2, back);
	engine.resetPulse();
	clock(engine);
	// Position 0 with shift -1 wraps to the last step.
	CHECK(engine.sequenceIndex(2) == 7);
}

static void testStepsReducedBelowPosition() {
	Engine engine;
	for (int i = 0; i < 10; ++i)
		clock(engine);
	CHECK(engine.positions[0] == 9);
	TrackSettings track = engine.tracks[0];
	track.steps = 4;
	engine.setTrack(0, track);
	// The position comes from the clock count: step 9 of a 4-step loop is position 1.
	CHECK(engine.positions[0] == 1);
	clock(engine);
	CHECK(engine.positions[0] == 2);
}

// One second of time in small steps, then a clock pulse.
static void slowClock(Engine& engine) {
	for (int i = 0; i < 1000; ++i)
		engine.processTime(0.001);
	engine.clockPulse();
}

// Tracks with the same settings must be on the same step, whatever was changed before.
static void testTracksStayInSyncAfterTempoChange() {
	for (int otherTempo = 0; otherTempo < TEMPO_COUNT; ++otherTempo) {
		for (int clocksAway = 1; clocksAway <= 7; ++clocksAway) {
			Engine engine;
			TrackSettings track = engine.tracks[0];
			track.density = 1.0;
			engine.setTrack(0, track);
			engine.setTrack(1, track);
			for (int i = 0; i < 5; ++i)
				slowClock(engine);
			CHECK(engine.positions[1] == engine.positions[0]);
			TrackSettings changed = track;
			changed.tempo = otherTempo;
			engine.setTrack(1, changed);
			for (int i = 0; i < clocksAway; ++i)
				slowClock(engine);
			engine.setTrack(1, track);
			for (int i = 0; i < 20; ++i) {
				slowClock(engine);
				CHECK(engine.positions[1] == engine.positions[0]);
				CHECK(engine.outputs[1].midiNote == engine.outputs[0].midiNote);
			}
		}
	}
}

static void testTracksStayInSyncAfterStepsChange() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.density = 1.0;
	engine.setTrack(0, track);
	engine.setTrack(1, track);
	for (int i = 0; i < 5; ++i)
		slowClock(engine);
	TrackSettings changed = track;
	changed.steps = 5;
	engine.setTrack(1, changed);
	for (int i = 0; i < 9; ++i)
		slowClock(engine);
	engine.setTrack(1, track);
	for (int i = 0; i < 20; ++i) {
		slowClock(engine);
		CHECK(engine.positions[1] == engine.positions[0]);
	}
}

static void testFastTrackPlaysEachStepOnce() {
	// A x4 track must play steps 0, 1, 2, 3, ... with no step skipped or repeated.
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.tempo = 4;
	track.steps = 64;
	engine.setTrack(0, track);
	engine.clockPulse();
	int expected = 0;
	CHECK(engine.positions[0] == expected);
	for (int pulse = 0; pulse < 6; ++pulse) {
		for (int i = 0; i < 1000; ++i) {
			int before = engine.positions[0];
			engine.processTime(0.001);
			if (engine.positions[0] != before) {
				expected++;
				CHECK(engine.positions[0] == expected);
			}
		}
		int before = engine.positions[0];
		engine.clockPulse();
		if (engine.positions[0] != before)
			expected++;
		CHECK(engine.positions[0] == expected);
	}
	CHECK(expected == 24);
}

// The piano roll uses forEachNote(). Its notes must be the notes that the engine plays.
static void testRollNotesMatchPlayback() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.density = 0.8;
	track.dispersion = 1.0;
	track.steps = 7;
	track.shift = 3;
	track.transpose = -2;
	int tempos[TRACK_COUNT] = {2, 0, 1, 4};  // x1, x1/4, x1/2, x4
	for (int t = 0; t < TRACK_COUNT; ++t) {
		TrackSettings s = track;
		s.tempo = tempos[t];
		engine.setTrack(t, s);
	}
	const int clocks = 24;
	// Notes that the roll gives, by track.
	std::vector<RollNote> roll[TRACK_COUNT];
	for (int t = 0; t < TRACK_COUNT; ++t)
		engine.forEachNote(t, 0, clocks, [&](const RollNote& note) { roll[t].push_back(note); });

	// Notes that the engine plays: record each new gate with its time in clocks.
	std::vector<RollNote> played[TRACK_COUNT];
	int lastPosition[TRACK_COUNT] = {-1, -1, -1, -1};
	const int ticksPerClock = 1000;
	for (int tick = 0; tick < clocks * ticksPerClock; ++tick) {
		if (tick % ticksPerClock == 0)
			engine.clockPulse();
		else
			engine.processTime(1.0 / ticksPerClock);
		for (int t = 0; t < TRACK_COUNT; ++t) {
			// A new step shows as a change of position (the loops here are longer than 1 step).
			bool newStep = engine.positions[t] != lastPosition[t];
			if (newStep) {
				lastPosition[t] = engine.positions[t];
				if (engine.outputs[t].gate) {
					RollNote note;
					note.start = (double) tick / ticksPerClock;
					note.length = 0.0;
					note.midiNote = engine.outputs[t].midiNote;
					played[t].push_back(note);
				}
			}
		}
	}
	for (int t = 0; t < TRACK_COUNT; ++t) {
		CHECK(roll[t].size() >= 3);
		CHECK(roll[t].size() == played[t].size());
		for (size_t i = 0; i < roll[t].size() && i < played[t].size(); ++i) {
			CHECK(roll[t][i].midiNote == played[t][i].midiNote);
			// In the first clock the engine does not know the clock rate, so the extra steps
			// of a fast track are early. After that, the times must agree.
			if (roll[t][i].start >= 1.0)
				CHECK(std::fabs(roll[t][i].start - played[t][i].start) < 0.01);
		}
	}
	// Note length is half of a step: x1 = 0.5 clock, x1/4 = 2 clocks, x4 = 0.125 clock.
	CHECK(roll[0][0].length == 0.5);
	CHECK(roll[1][0].length == 2.0);
	CHECK(roll[3][0].length == 0.125);

	// A window that does not start at 0 gives the same notes, with times from the window start.
	std::vector<RollNote> later;
	engine.forEachNote(0, 8, 8, [&](const RollNote& note) { later.push_back(note); });
	size_t matched = 0;
	for (const RollNote& note : roll[0]) {
		if (note.start < 8.0 || note.start >= 16.0)
			continue;
		CHECK(matched < later.size());
		if (matched < later.size()) {
			CHECK(later[matched].midiNote == note.midiNote);
			CHECK(std::fabs(later[matched].start - (note.start - 8.0)) < 1e-9);
		}
		matched++;
	}
	CHECK(matched == later.size());
}

static void testPlayheadSteps() {
	Engine engine;
	CHECK(engine.playheadSteps(0) == -1.0);
	TrackSettings slow = engine.tracks[0];
	slow.tempo = 1;   // x1/2
	slow.shift = 2;
	engine.setTrack(1, slow);
	engine.clockPulse();
	engine.processTime(1.0);
	engine.clockPulse();  // clock 1; the time between clocks is 1 second
	engine.processTime(0.25);
	// Track 1 (x1): step 1, a quarter of the step done.
	CHECK(std::fabs(engine.playheadSteps(0) - 1.25) < 1e-9);
	// Track 2 (x1/2, shift 2): it is in its first step, which started 1.25 clocks before and is 2 clocks long.
	CHECK(std::fabs(engine.playheadSteps(1) - (2.0 + 1.25 / 2.0)) < 1e-9);
	CHECK(engine.loopClocks(0) == 16.0);
	CHECK(engine.loopClocks(1) == 32.0);
}

static void testMute() {
	Engine engine;
	TrackSettings track = engine.tracks[0];
	track.density = 1.0;
	engine.setTrack(0, track);
	engine.setTrack(1, track);
	slowClock(engine);
	slowClock(engine);
	CHECK(engine.outputs[1].gate);
	CHECK(engine.voiceGates[1][0]);
	// A mute stops the note immediately.
	engine.setMuted(1, true);
	CHECK(!engine.outputs[1].gate);
	CHECK(!engine.voiceGates[1][0]);
	// The muted track gives no gates, but it continues to count steps.
	for (int i = 0; i < 5; ++i) {
		slowClock(engine);
		CHECK(!engine.outputs[1].gate);
		CHECK(!engine.voiceGates[1][0]);
		CHECK(engine.outputs[0].gate);
		CHECK(engine.positions[1] == engine.positions[0]);
	}
	// With the mute removed, the track plays on the next step, in sync.
	engine.setMuted(1, false);
	slowClock(engine);
	CHECK(engine.outputs[1].gate);
	CHECK(engine.positions[1] == engine.positions[0]);
	CHECK(engine.outputs[1].midiNote == engine.outputs[0].midiNote);
}

static void testClockPhase() {
	Engine engine;
	CHECK(engine.clockPhase() == 0.0);
	engine.clockPulse();
	engine.processTime(1.0);
	engine.clockPulse();  // the time between clocks is now 1 second
	engine.processTime(0.25);
	CHECK(std::fabs(engine.clockPhase() - 0.25) < 1e-9);
	engine.processTime(5.0);
	CHECK(engine.clockPhase() == 1.0);
}

static void testClockCountRestore() {
	Engine engine;
	TrackSettings slow = engine.tracks[0];
	slow.tempo = 0;  // x1/4
	engine.setTrack(1, slow);
	TrackSettings fast = engine.tracks[0];
	fast.tempo = 3;  // x2
	fast.steps = 64;
	engine.setTrack(2, fast);
	for (int i = 0; i < 11; ++i)
		slowClock(engine);
	for (int i = 0; i < 900; ++i)
		engine.processTime(0.001);
	Engine restored;
	restored.setTrack(1, slow);
	restored.setTrack(2, fast);
	restored.setClockCount(engine.clockCount());
	for (int t = 0; t < TRACK_COUNT; ++t)
		CHECK(restored.positions[t] == engine.positions[t]);
	slowClock(engine);
	slowClock(restored);
	for (int t = 0; t < TRACK_COUNT; ++t)
		CHECK(restored.positions[t] == engine.positions[t]);
}

static void testPolyVoices() {
	Engine engine;
	engine.setVoiceCount(0, 3);
	TrackSettings track = engine.tracks[0];
	track.density = 1.0;
	track.dispersion = 1.0;
	engine.setTrack(0, track);
	clock(engine);
	CHECK(engine.voiceGates[0][0]);
	CHECK(engine.voicePitchVolts[0][0] == engine.outputs[0].pitchVolts);
	clock(engine);
	CHECK(engine.voicePitchVolts[0][1] == engine.outputs[0].pitchVolts);
	clock(engine);
	CHECK(engine.voicePitchVolts[0][2] == engine.outputs[0].pitchVolts);
	clock(engine);
	CHECK(engine.voicePitchVolts[0][0] == engine.outputs[0].pitchVolts);
	engine.setVoiceCount(0, 1);
	CHECK(!engine.voiceGates[0][1]);
	CHECK(!engine.voiceGates[0][2]);
	CHECK(engine.nextVoice[0] == 0);
	// Out-of-range values are clamped.
	engine.setVoiceCount(0, 99);
	CHECK(engine.voiceCounts[0] == MAX_VOICES);
	engine.setVoiceCount(0, 0);
	CHECK(engine.voiceCounts[0] == 1);
}

// A mono track and a poly track at the same time.
static void testMixedMonoAndPoly() {
	Engine engine;
	engine.setVoiceCount(1, 4);
	for (int t = 0; t < 2; ++t) {
		TrackSettings track = engine.tracks[t];
		track.density = 1.0;
		engine.setTrack(t, track);
	}
	for (int step = 0; step < 6; ++step) {
		clock(engine);
		CHECK(engine.voiceGates[0][0]);
		CHECK(engine.voicePitchVolts[0][0] == engine.outputs[0].pitchVolts);
		CHECK(!engine.voiceGates[0][1]);
		CHECK(engine.voiceGates[1][step % 4]);
		CHECK(engine.voicePitchVolts[1][step % 4] == engine.outputs[1].pitchVolts);
	}
	CHECK(engine.voiceCounts[0] == 1 && engine.voiceCounts[2] == 1 && engine.voiceCounts[3] == 1);
}

static void testRootChangeMovesNotes() {
	Engine engine;
	int before = midiNoteForDegree(engine.global, engine.sequences[0][5].degree);
	GlobalSettings global = engine.global;
	global.root += 5;
	engine.setGlobal(global);
	int after = midiNoteForDegree(engine.global, engine.sequences[0][5].degree);
	CHECK(after == before + 5);
}

static void testNoteNames() {
	CHECK(Engine::noteName(60) == "C4");
	CHECK(Engine::noteName(48) == "C3");
	CHECK(Engine::noteName(61) == "C#4");
	CHECK(Engine::noteName(59) == "B3");
}

int main() {
	testDefaults();
	testDeterministic();
	testClampsSettings();
	testWhiteNoiseCase();
	testRandomWalkCase();
	testArWeights();
	testFirstStepIsFirstNote();
	testDispersionZeroHoldsOneNote();
	testNotesStayInRange();
	testRangeDoesNotDependOnDifferenceOrAr();
	testVariationZeroMatchesTheme();
	testVariationChangesNotesButNotGates();
	testVariationStartsTheSameThenDiverges();
	testVariationIsNested();
	testVariationCurve();
	testDensityIsNested();
	testNotesAreInScale();
	testClockAndReset();
	testGateLength();
	testTempo();
	testShiftAndTranspose();
	testStepsReducedBelowPosition();
	testTracksStayInSyncAfterTempoChange();
	testTracksStayInSyncAfterStepsChange();
	testFastTrackPlaysEachStepOnce();
	testClockCountRestore();
	testRollNotesMatchPlayback();
	testClockPhase();
	testMute();
	testPlayheadSteps();
	testPolyVoices();
	testMixedMonoAndPoly();
	testRootChangeMovesNotes();
	testNoteNames();
	if (failures > 0) {
		std::printf("%d check(s) failed\n", failures);
		return 1;
	}
	std::printf("Hosking core tests passed\n");
	return 0;
}
