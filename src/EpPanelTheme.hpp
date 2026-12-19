#pragma once
#include "EpMenu.hpp"
#include <atomic>

struct EpPanelModule : EpMenuModule {
	std::atomic<bool> darkPanel{true};

	void commonMenuSettings() override {
		menuChoice("Panel theme", darkPanel, {"Light", "Dark"});
	}

	json_t* dataToJson() override {
		return json_pack("{s:b}", "darkPanel", int(darkPanel.load()));
	}

	// The look settings (panel theme, display color, spectrum view) are optional in the data.
	// A factory preset does not have them, so it changes the sound and keeps the look of the
	// panel. A patch and a user preset have them (make test-menus checks the factory presets).
	void dataFromJson(json_t* root) override {
		json_t* value = json_object_get(root, "darkPanel");
		if (value)
			darkPanel = json_is_true(value);
	}

	// The panel theme came with release 0.85. A module that an earlier version saved opens in Light.
	static bool savedBeforeThemes(json_t* root) {
		const char* version = json_string_value(json_object_get(root, "version"));
		return !version || string::Version(version) < string::Version("2.0.85");
	}

	void fromJson(json_t* root) override {
		json_t* data = json_object_get(root, "data");
		if (!json_is_object(data) || (!json_object_get(data, "darkPanel") && savedBeforeThemes(root)))
			darkPanel = false;
		EpMenuModule::fromJson(root);
	}

	void addPanelThemeMenu(Menu* menu) {
		menu->addChild(createIndexSubmenuItem("Panel theme", {"Light", "Dark"},
			[this]() { return darkPanel.load() ? 1 : 0; },
			[this](int index) { darkPanel = (index == 1); }));
	}
};

struct EpPanelColors {
	NVGcolor background, label, outputPlate, group, cvStrip, lcdBorder, modulation;
	float lcdBorderWidth;
};

inline const EpPanelColors& epPanelColors(bool dark) {
	static const EpPanelColors light = {
		nvgRGB(221, 221, 221), nvgRGB(25, 25, 25), nvgRGB(196, 196, 196),
		nvgRGB(211, 211, 211), nvgRGB(228, 228, 228), nvgRGB(136, 136, 136),
		nvgRGB(22, 92, 168), 0.8f
	};
	static const EpPanelColors charcoal = {
		nvgRGB(36, 38, 41), nvgRGB(235, 235, 232), nvgRGB(66, 69, 74),
		nvgRGB(47, 49, 53), nvgRGB(55, 58, 62), nvgRGB(164, 168, 170),
		nvgRGB(111, 182, 255), 1.f
	};
	return dark ? charcoal : light;
}

inline bool epDarkPanel(const Module* module) {
	const auto* panel = dynamic_cast<const EpPanelModule*>(module);
	return module == nullptr || (panel && panel->darkPanel.load());
}

// Panel art sits above the stock SVG and below the displays, controls and ports.
struct EpPanelArtwork : TransparentWidget {
	void draw(const DrawArgs& args) final {
		const auto* owner = getAncestorOfType<ModuleWidget>();
		bool dark = owner && epDarkPanel(owner->module);
		const auto& colors = epPanelColors(dark);
		if (dark) {
			nvgBeginPath(args.vg);
			nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
			nvgFillColor(args.vg, colors.background);
			nvgFill(args.vg);
			nvgBeginPath(args.vg);
			nvgRect(args.vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f);
			nvgStrokeColor(args.vg, colors.group);
			nvgStrokeWidth(args.vg, 1.f);
			nvgStroke(args.vg);
		}
		drawArtwork(args, colors);
	}
	virtual void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) = 0;
};
