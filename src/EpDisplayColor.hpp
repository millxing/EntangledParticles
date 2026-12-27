#pragma once

#include "EpPanelTheme.hpp"

struct EpDisplayInk {
	const char* name;
	NVGcolor bright;
	NVGcolor dim;

	NVGcolor shade(float brightness) const {
		return nvgLerpRGBA(nvgRGB(0, 0, 0), bright, brightness);
	}
};

// Keep a channel's hue stable as voices are added. Channel 1 follows the display theme.
inline NVGcolor epVoiceColor(const EpDisplayInk& ink, int channel, int alpha = 255) {
	if (!channel) return ink.bright;
	float hue = std::fmod(.56f + (channel-1)*.618034f, 1.f);
	return nvgHSLA(hue, .84f, .69f, alpha);
}

// Keep this order and the "color" patch key for existing Bounce View patches.
static const EpDisplayInk EP_DISPLAY_INKS[] = {
	{"Green", nvgRGB(143, 227, 160), nvgRGB(128, 136, 131)},
	{"Amber", nvgRGB(255, 176, 64), nvgRGB(179, 123, 45)},
	{"Cyan", nvgRGB(96, 220, 255), nvgRGB(67, 154, 179)},
	{"Magenta", nvgRGB(255, 110, 220), nvgRGB(179, 77, 154)},
	{"White", nvgRGB(235, 235, 235), nvgRGB(165, 165, 165)},
	{"Red", nvgRGB(255, 90, 80), nvgRGB(195, 90, 85)}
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
