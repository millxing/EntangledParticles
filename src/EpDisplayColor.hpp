#pragma once

#include "EpPanelTheme.hpp"

struct EpDisplayInk {
	const char* name;
	NVGcolor bright;
	NVGcolor dim;
	int similar;  // the voice color that is closest to this ink

	NVGcolor shade(float brightness) const {
		return nvgLerpRGBA(nvgRGB(0, 0, 0), bright, brightness);
	}
};

// Channel 1 follows the display theme. The other channels take these colors in order and leave out
// the one that looks like the theme. The order puts the most different colors first, so 8 voices
// stay easy to tell apart in each theme. A channel keeps its color as voices are added.
inline NVGcolor epVoiceColor(const EpDisplayInk& ink, int channel, int alpha = 255) {
	static const unsigned char colors[16][3] = {
		{110, 195, 242}, {233, 242, 110}, {213, 110, 242}, {235, 85, 71},
		{35, 231, 182}, {35, 231, 35}, {247, 203, 182}, {241, 126, 174},
		{231, 149, 35}, {99, 131, 227}, {126, 169, 96}, {186, 243, 228},
		{233, 200, 249}, {136, 241, 126}, {199, 124, 87}, {165, 231, 35}
	};
	if (!channel) return ink.bright;
	const auto& c = colors[channel - 1 + (channel > ink.similar)];
	return nvgRGBA(c[0], c[1], c[2], alpha);
}

// Keep this order and the "color" patch key for existing Bounce View patches.
static const EpDisplayInk EP_DISPLAY_INKS[] = {
	{"Green", nvgRGB(143, 227, 160), nvgRGB(128, 136, 131), 4},
	{"Amber", nvgRGB(255, 176, 64), nvgRGB(179, 123, 45), 8},
	{"Cyan", nvgRGB(96, 220, 255), nvgRGB(67, 154, 179), 0},
	{"Magenta", nvgRGB(255, 110, 220), nvgRGB(179, 77, 154), 2},
	{"White", nvgRGB(235, 235, 235), nvgRGB(165, 165, 165), 6},
	{"Red", nvgRGB(255, 90, 80), nvgRGB(195, 90, 85), 3}
};

struct EpDisplayModule : EpPanelModule {
	enum { COLOR_COUNT = sizeof(EP_DISPLAY_INKS) / sizeof(EP_DISPLAY_INKS[0]) };
	std::atomic<int> color{0};

	json_t* dataToJson() override {
		json_t* root = EpPanelModule::dataToJson();
		json_object_set_new(root, "color", json_integer(color.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		EpPanelModule::dataFromJson(root);
		json_t* value = json_object_get(root, "color");
		if (value)
			color = std::max<json_int_t>(0, std::min<json_int_t>(json_integer_value(value), COLOR_COUNT - 1));
	}

	void fromJson(json_t* root) override {
		// Older modules with no custom settings saved no data object.
		if (!json_object_get(root, "data"))
			color = 0;
		EpPanelModule::fromJson(root);
	}

	using EpPanelModule::onReset;
	void onReset() override {
		color = 0;
	}

	Labels displayColorNames() {
		std::vector<std::string> names;
		for (const auto& ink : EP_DISPLAY_INKS)
			names.emplace_back(ink.name);
		return names;
	}

	void commonMenuSettings() override {
		EpPanelModule::commonMenuSettings();
		menuChoice("Display color", color, displayColorNames());
	}

	void addDisplayColorMenu(Menu* menu) {
		menu->addChild(createIndexSubmenuItem("Display color", displayColorNames(),
			[this]() { return color.load(); },
			[this](int index) { color = index; }));
	}
};

static inline const EpDisplayInk& epDisplayInk(const Module* module) {
	const auto* display = dynamic_cast<const EpDisplayModule*>(module);
	return EP_DISPLAY_INKS[display ? display->color.load() : 0];
}
