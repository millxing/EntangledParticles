#pragma once
#include "plugin.hpp"
#include "HoskingCore.hpp"

// Items that the Hosking module and its expander (Hosking CV) share.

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

// The part of the Hosking module that the expanders read.
struct HoskingHostBase : Module {
	hosking::Engine engine;
};

static inline bool hoskingIsExpander(Module* m) {
	return m && (m->model == modelHoskingCV || m->model == modelHoskingMidi);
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
// The colour on the light panel is EP_MOD_ON_PANEL, in EpUi.hpp.
static const NVGcolor HOSKING_MOD_ON_DISPLAY = nvgRGB(240, 240, 240);

static inline std::shared_ptr<window::Font> hoskingFont() {
	return APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
}
