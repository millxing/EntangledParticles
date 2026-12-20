#pragma once
#include "EpPanelTheme.hpp"
#include "HoskingCore.hpp"

#include <algorithm>
#include <atomic>

// Items that the Hosking module and its expanders (Hosking CV, Hosking MIDI, Hosking Snap) share.

// The ten controls of one track, in the order of the display rows, the knobs, and the expander inputs.
enum HoskingTrackParam {
	HOSKING_SEED,
	HOSKING_STEPS,
	HOSKING_DENSITY,
	HOSKING_DIFFERENCE,
	HOSKING_AR,
	HOSKING_DISPERSION,
	HOSKING_TEMPO,
	HOSKING_TRANSPOSE,
	HOSKING_SHIFT,
	HOSKING_VARIATION,
	HOSKING_PARAMS_PER_TRACK
};

static const char* const HOSKING_PARAM_LABELS[HOSKING_PARAMS_PER_TRACK] = {
	"SEED", "STEPS", "DENS", "DIFF", "AR", "DISP", "TEMPO", "TRANS", "SHIFT", "VAR"
};

static const char* const HOSKING_PARAM_NAMES[HOSKING_PARAMS_PER_TRACK] = {
	"seed", "steps", "density", "difference", "AR", "dispersion", "tempo", "transpose", "shift", "variation"
};

// Ids of the Hosking CV expander. Hosking reads the expander directly, so the ids are here.
// The expander has one parameter (the track selector) and ten inputs in the order of HoskingTrackParam.
static const int HOSKING_CV_TRACK_PARAM = 0;
// Hosking and its expanders look at most this number of modules along a row of expanders.
static const int HOSKING_MAX_CHAIN = 8;

// Number of slots of the Hosking Snap expander.
static const int HOSKING_SNAP_SLOTS = 8;
// While a Hosking Snap in the mode "at the next clock" is connected, Hosking plays each clock
// this number of samples late (0.17 ms at 48 kHz). Thus a slot change that comes at the same
// time as the clock, or some samples after it, is in time for that clock.
static const int HOSKING_SNAP_CLOCK_DELAY = 8;

// Id of a track control on Hosking: the ten controls of track 1 are first, then track 2, and so on.
static inline int hoskingParamId(int track, int which) {
	return track * HOSKING_PARAMS_PER_TRACK + which;
}

// What a Hosking Snap expander tells Hosking to play.
struct HoskingOverride {
	int slot = -1;         // slot that plays. -1 = none: Hosking uses its knobs and the Hosking CV voltages.
	bool atClock = false;  // true: Hosking makes a change at the next clock pulse
	bool key = false;      // true: the slot also gives the root note and the scale
	// true: a track that changes from a slot to live continues from the values of that slot.
	// Hosking then sets its knobs to those values (see Hosking::keepSlot).
	bool keep = false;
	int root = 0;
	int scaleIndex = 0;
	bool track[hosking::TRACK_COUNT] = {};  // true: the slot gives the ten values of this track
	int units[hosking::TRACK_COUNT][HOSKING_PARAMS_PER_TRACK] = {};  // values, in knob units

	static const int CELLS = 6 + hosking::TRACK_COUNT * (1 + HOSKING_PARAMS_PER_TRACK);

	void toCells(int* cells) const {
		int n = 0;
		cells[n++] = slot;
		cells[n++] = atClock;
		cells[n++] = key;
		cells[n++] = keep;
		cells[n++] = root;
		cells[n++] = scaleIndex;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			cells[n++] = track[t];
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i)
				cells[n++] = units[t][i];
		}
	}

	void fromCells(const int* cells) {
		int n = 0;
		slot = cells[n++];
		atClock = cells[n++] != 0;
		key = cells[n++] != 0;
		keep = cells[n++] != 0;
		root = cells[n++];
		scaleIndex = cells[n++];
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			track[t] = cells[n++] != 0;
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i)
				units[t][i] = cells[n++];
		}
	}

	bool operator==(const HoskingOverride& other) const {
		int a[CELLS];
		int b[CELLS];
		toCells(a);
		other.toCells(b);
		return std::equal(a, a + CELLS, b);
	}
};

// Carries a HoskingOverride from the Snap to Hosking. Rack can run the two modules on different
// threads at the same time. The version number shows a reader that a write was in progress
// (an odd number) or that the data changed during the read. Then the reader keeps what it had.
struct HoskingOverrideBox {
	std::atomic<unsigned> version{0};
	std::atomic<int> cells[HoskingOverride::CELLS];

	HoskingOverrideBox() {
		write(HoskingOverride());
	}

	// Only one thread writes (the audio thread of the Snap).
	void write(const HoskingOverride& value) {
		int plain[HoskingOverride::CELLS];
		value.toCells(plain);
		version++;
		for (int n = 0; n < HoskingOverride::CELLS; ++n)
			cells[n] = plain[n];
		version++;
	}

	bool read(HoskingOverride& value) const {
		unsigned before = version;
		if (before & 1u)
			return false;
		int plain[HoskingOverride::CELLS];
		for (int n = 0; n < HoskingOverride::CELLS; ++n)
			plain[n] = cells[n];
		if (version != before)
			return false;
		value.fromCells(plain);
		return true;
	}
};

// The part of the Hosking CV expander that Hosking reads.
struct HoskingCVBase : EpPanelModule {
	// How an input uses a polyphonic cable.
	//   1: channel N goes to track N (channels 1 to 4). A mono cable goes to the track of the knob.
	//   0: channel 1 goes to the track of the knob, and the other channels have no effect.
	// A new module starts with 1. A module from a patch that has no saved value gets 0,
	// so that an older patch plays as before (see HoskingCV::fromJson).
	std::atomic<int> polyTracks{1};

	// The number of tracks that the cable of this input changes as a polyphonic cable: 2 to 4.
	// 0 if the cable is mono, if there is no cable, or if polyTracks is off.
	int polyTrackCount(int input) {
		if (!polyTracks.load())
			return 0;
		int channels = inputs[input].getChannels();
		return channels > 1 ? std::min(channels, (int) hosking::TRACK_COUNT) : 0;
	}
};

// The part of the Hosking Snap expander that Hosking reads.
struct HoskingSnapBase : EpPanelModule {
	HoskingOverrideBox wanted;
};

// The part of the Hosking module that the expanders read.
struct HoskingHostBase : EpPanelModule {
	hosking::Engine engine;

	// Root note and scale of the right-click menu. Set on the interface thread, read in process().
	std::atomic<int> root{hosking::DEFAULT_ROOT};
	std::atomic<int> scaleIndex{hosking::DEFAULT_SCALE_INDEX};

	// Written in process() (audio thread), read by the display, the knobs, and the expanders.
	// inUse = the value that plays, in knob units: knob value + expander voltage, or the value of a Snap slot.
	// modulated = an expander input changes this value.
	std::atomic<float> inUse[hosking::TRACK_COUNT][HOSKING_PARAMS_PER_TRACK];
	std::atomic<bool> modulated[hosking::TRACK_COUNT][HOSKING_PARAMS_PER_TRACK];
	// Root note and scale that play (from the menu, or from a Snap slot).
	std::atomic<int> rootInUse{hosking::DEFAULT_ROOT};
	std::atomic<int> scaleInUse{hosking::DEFAULT_SCALE_INDEX};
	// Hosking Snap. slotInUse = the slot that plays (-1 = none). slotPlays = the slot gives the values
	// of this track. keyFromSlot = the slot gives the root note and the scale.
	// slotWaits = the Snap asked for a change, and Hosking waits for the next clock to make it.
	std::atomic<int> slotInUse{-1};
	std::atomic<bool> slotPlays[hosking::TRACK_COUNT];
	std::atomic<bool> keyFromSlot{false};
	std::atomic<bool> slotWaits{false};

	// Hosking set its knobs (and the root note and the scale) to the values of a Snap slot, because
	// a track went from the slot to live (see HoskingOverride::keep). These are the values before
	// and after, for Rack undo. process() writes them, and the panel of the Snap makes the undo
	// step and sets keptPending to false.
	std::atomic<bool> keptPending{false};
	std::atomic<float> keptOld[hosking::TRACK_COUNT][HOSKING_PARAMS_PER_TRACK];
	std::atomic<float> keptNew[hosking::TRACK_COUNT][HOSKING_PARAMS_PER_TRACK];
	std::atomic<int> keptOldRoot{0}, keptOldScale{0}, keptNewRoot{0}, keptNewScale{0};

	HoskingHostBase() {
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			slotPlays[t] = false;
			for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i) {
				inUse[t][i] = 0.f;
				modulated[t][i] = false;
				keptOld[t][i] = 0.f;
				keptNew[t][i] = 0.f;
			}
		}
	}
};

static inline bool hoskingIsExpander(Module* m) {
	return m && (m->model == modelHoskingCV || m->model == modelHoskingMidi || m->model == modelHoskingSnap);
}

// The first Hosking Snap to the right of Hosking, with only Hosking expanders between. NULL if there is none.
// Hosking uses only this one.
static inline HoskingSnapBase* hoskingFindSnap(Module* host) {
	Module* m = host ? host->rightExpander.module : NULL;
	for (int n = 0; n < HOSKING_MAX_CHAIN && hoskingIsExpander(m); ++n, m = m->rightExpander.module) {
		if (m->model == modelHoskingSnap)
			return static_cast<HoskingSnapBase*>(m);
	}
	return NULL;
}

// The Hosking to the left of an expander, with only Hosking expanders between. NULL if there is none.
static inline HoskingHostBase* hoskingFindHost(Module* self) {
	Module* m = self ? self->leftExpander.module : NULL;
	for (int n = 0; n < HOSKING_MAX_CHAIN && m; ++n) {
		if (m->model == modelHosking)
			return static_cast<HoskingHostBase*>(m);
		if (!hoskingIsExpander(m))
			return NULL;
		m = m->leftExpander.module;
	}
	return NULL;
}

// Each track has its own colour on the display and on the knob pointers.
struct HoskingColor {
	const char* name;
	int r, g, b;
};
static const HoskingColor HOSKING_TRACK_COLORS[hosking::TRACK_COUNT] = {
	{"Green", 143, 227, 160}, {"Amber", 255, 176, 64}, {"Cyan", 96, 220, 255}, {"Magenta", 255, 110, 220}
};

// A colour at a fraction of its brightness.
static inline NVGcolor hoskingShade(const HoskingColor& c, float k, int alpha = 255) {
	return nvgRGBA((int) (c.r * k), (int) (c.g * k), (int) (c.b * k), alpha);
}

static inline const HoskingColor& hoskingTrackColor(int track) {
	return HOSKING_TRACK_COLORS[hosking::clampValue(track, 0, hosking::TRACK_COUNT - 1)];
}

// Colour for a value that an expander input changes at this moment (white, on the dark display).
// The knob modulation marks use the panel theme.
static const NVGcolor HOSKING_MOD_ON_DISPLAY = nvgRGB(240, 240, 240);

// Colour for the values of a track that a Hosking Snap slot plays (violet, on the dark display).
static const HoskingColor HOSKING_SLOT_ON_DISPLAY = {"Slot", 178, 164, 255};

static inline std::shared_ptr<window::Font> hoskingFont() {
	return APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
}
