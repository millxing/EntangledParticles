#pragma once
#include "EpSpectrum.hpp"

// Shared round-robin voice assignment for the two Onde oscillators.
struct EpVoiceModule : EpSpectrumModule {
	std::atomic<int> assignment{0};
	std::atomic<bool> followPitch{false};
	std::atomic<bool> showFirst{false};

	// Each Rack cable adds one sample of delay. A pitch that passes through more modules than its
	// gate arrives late, and one that passes through fewer arrives early. Allow this many samples
	// for the two to meet (0.7 ms at 48 kHz).
	static constexpr int settle = 32;
	bool assigning = false;
	int newest = -1;
	float heldPitch[PORT_MAX_CHANNELS]{};
	dsp::SchmittTrigger gateEdge;
	float recentPitch[settle]{};
	int recentIndex = 0;
	int sinceHit = settle;

	EpVoiceModule() { gateEdge.process(0.f); }

	int assignedCount() const {
		static constexpr int widths[] = {0, 2, 3, 4, 8};
		return widths[assignment.load()];
	}

	// The number of voices. A polyphonic pitch or gate always goes straight to its own channels.
	int route(int pitchInput, int gateInput, bool& useAssigner) {
		int width = std::max(1, std::max(inputs[pitchInput].getChannels(), inputs[gateInput].getChannels()));
		int count = assignedCount();
		useAssigner = count && width == 1 && inputs[gateInput].isConnected();
		return useAssigner ? count : width;
	}

	// The next note goes to voice 1. Voices that are assigned before and after the change keep
	// their pitch, so a ringing note does not jump.
	void startRouting(bool useAssigner, int oldWidth, int width, float pitch) {
		for (int c = assigning && useAssigner ? oldWidth : 0; c < width; ++c)
			heldPitch[c] = pitch;
		assigning = useAssigner;
		newest = -1;
	}

	// Call once per sample, in Direct too, so a change of mode during a gate makes no new note.
	// Returns true when a gate starts.
	bool advance(float pitch, float gate, int width) {
		bool hit = gateEdge.process(gate, 0.1f, 1.f);
		if (assigning) {
			// The pitch of the new note can arrive just before its gate. Give the previous note
			// the pitch from before that, but not from before its own start.
			if (hit) {
				if (tracking())
					heldPitch[newest] = recentPitch[(recentIndex + settle - sinceHit) % settle];
				newest = (newest + 1) % width;
				sinceHit = 0;
			}
			if (tracking()) heldPitch[newest] = pitch;
			if (sinceHit < settle) ++sinceHit;
		}
		recentPitch[recentIndex] = pitch;
		recentIndex = (recentIndex + 1) % settle;
		return hit;
	}
	bool tracking() const { return newest >= 0 && (followPitch.load() || sinceHit < settle); }

	// The voice that the single-voice displays and the knob marks show.
	int shownVoice() const { return assigning && newest >= 0 && !showFirst.load() ? newest : 0; }

	static Labels assignmentLabels() { return {"Direct", "2 voices", "3 voices", "4 voices", "8 voices"}; }
	static Labels pitchLabels() { return {"Latch", "Follow"}; }
	static Labels shownLabels() { return {"Newest note", "Voice 1"}; }

	// Append after the common controls to keep existing Rack parameter IDs stable.
	void commonMenuSettings() override {
		EpSpectrumModule::commonMenuSettings();
		menuChoice("Voice assignment", assignment, assignmentLabels());
		menuChoice("Pitch behavior", followPitch, pitchLabels());
		menuChoice("Voice shown", showFirst, shownLabels());
	}

	void addAssignmentMenu(Menu* menu) {
		menu->addChild(createIndexSubmenuItem("Voice assignment", assignmentLabels(),
			[this]() { return assignment.load(); }, [this](int i) { assignment = i; }));
		menu->addChild(createIndexSubmenuItem("Pitch behavior", pitchLabels(),
			[this]() { return followPitch.load() ? 1 : 0; }, [this](int i) { followPitch = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Voice shown", shownLabels(),
			[this]() { return showFirst.load() ? 1 : 0; }, [this](int i) { showFirst = i == 1; }));
	}

	void onReset() override {
		EpSpectrumModule::onReset();
		assignment = 0;
		followPitch = false;
		showFirst = false;
		assigning = false;
		newest = -1;
		gateEdge.process(0.f);
	}
	// Like the look settings, these are optional in the data. A factory preset does not have them,
	// so it changes the sound and keeps the round robin.
	json_t* dataToJson() override {
		auto j = EpSpectrumModule::dataToJson();
		json_object_set_new(j, "voiceAssignment", json_integer(assignment.load()));
		json_object_set_new(j, "followPitch", json_boolean(followPitch.load()));
		json_object_set_new(j, "showFirstVoice", json_boolean(showFirst.load()));
		return j;
	}
	void dataFromJson(json_t* j) override {
		EpSpectrumModule::dataFromJson(j);
		if (auto* value = json_object_get(j, "voiceAssignment")) {
			auto index = json_integer_value(value);
			assignment = index >= 0 && index < int(assignmentLabels().size()) ? int(index) : 0;
		}
		if (auto* value = json_object_get(j, "followPitch"))
			followPitch = json_is_true(value);
		if (auto* value = json_object_get(j, "showFirstVoice"))
			showFirst = json_is_true(value);
	}
};
