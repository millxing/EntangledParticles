#pragma once
#include "EpSpectrum.hpp"

// Shared voice assignment controls for the two Onde oscillators.
struct EpVoiceModule : EpSpectrumModule {
	std::atomic<int> assignment{0};
	std::atomic<bool> followPitch{false};
	bool assigning = false;
	int newest = -1;

	int assignedCount() const {
		static constexpr int widths[] = {0, 2, 3, 4, 8};
		return widths[assignment.load()];
	}
	static Labels assignmentLabels() { return {"Direct", "2 voices", "3 voices", "4 voices", "8 voices"}; }
	static Labels pitchLabels() { return {"Latch", "Follow"}; }

	// Append after the common controls to keep existing Rack parameter IDs stable.
	void commonMenuSettings() override {
		EpSpectrumModule::commonMenuSettings();
		menuChoice("Voice assignment", assignment, assignmentLabels());
		menuChoice("Pitch behavior", followPitch, pitchLabels());
	}

	void addAssignmentMenu(Menu* menu) {
		menu->addChild(createIndexSubmenuItem("Voice assignment", assignmentLabels(),
			[this]() { return assignment.load(); }, [this](int i) { assignment = i; }));
		menu->addChild(createIndexSubmenuItem("Pitch behavior", pitchLabels(),
			[this]() { return followPitch.load() ? 1 : 0; }, [this](int i) { followPitch = i == 1; }));
	}

	void onReset() override {
		EpSpectrumModule::onReset();
		assignment = 0;
		followPitch = false;
		assigning = false;
		newest = -1;
	}
	json_t* dataToJson() override {
		auto j = EpSpectrumModule::dataToJson();
		// Keep older Direct/Latch presets unchanged on a save.
		if (int index = assignment.load())
			json_object_set_new(j, "voiceAssignment", json_integer(index));
		if (followPitch.load())
			json_object_set_new(j, "followPitch", json_true());
		return j;
	}
	void dataFromJson(json_t* j) override {
		EpSpectrumModule::dataFromJson(j);
		auto index = json_integer_value(json_object_get(j, "voiceAssignment"));
		assignment = index >= 0 && index < int(assignmentLabels().size()) ? int(index) : 0;
		followPitch = json_is_true(json_object_get(j, "followPitch"));
	}
};
