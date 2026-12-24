#pragma once
#include "EpDisplayColor.hpp"

struct LabelModule : EpDisplayModule {
	static const char* hint() { return "Right-click to write"; }
	std::string text = hint();
	bool highlight = true;
	bool topDown = false;

	LabelModule() {
		menuToggle("Highlight track number", highlight);
		menuChoice("Reading direction", topDown, {"Bottom to top", "Top to bottom"});
		configWithMenus(0, 0, 0, 0);
	}

	// Only a separate one- or two-digit prefix is a mixer track. Keep names
	// like "808 Kick", "2nd Voice" and "12-string" intact.
	size_t trackLength() const {
		if (!highlight)
			return 0;
		size_t n = text.find_first_of(" \t");
		return (n == 1 || n == 2) && text.find_first_not_of("0123456789") == n ? n : 0;
	}

	json_t* dataToJson() override {
		json_t* root = EpDisplayModule::dataToJson();
		// Use the same text key as cf LABEL so a patch can reuse its data.
		json_object_set_new(root, "lastPath", json_string(text.c_str()));
		json_object_set_new(root, "highlight", json_boolean(highlight));
		json_object_set_new(root, "topDown", json_boolean(topDown));
		return root;
	}

	void dataFromJson(json_t* root) override {
		EpDisplayModule::dataFromJson(root);
		if (const char* s = json_string_value(json_object_get(root, "lastPath")))
			text = s;
		json_t* value = json_object_get(root, "highlight");
		if (json_is_boolean(value))
			highlight = json_is_true(value);
		value = json_object_get(root, "topDown");
		if (json_is_boolean(value))
			topDown = json_is_true(value);
	}
};
