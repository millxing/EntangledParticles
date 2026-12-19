#pragma once
#include "plugin.hpp"
#include <functional>

// Each menu control follows the existing panel parameters. Keep the module's
// original data keys as the sole saved representation, including for Undo.
// In particular, a preset must never execute a command such as Clear slot.
struct EpMenuQuantity : SwitchQuantity {
	std::string getDisplayValueString() override {
		return labels.empty() ? ParamQuantity::getDisplayValueString() : SwitchQuantity::getDisplayValueString();
	}
	void setDisplayValueString(std::string text) override {
		if (labels.empty()) ParamQuantity::setDisplayValueString(text);
		else SwitchQuantity::setDisplayValueString(text);
	}
	json_t* toJson() override { return nullptr; }
	void fromJson(json_t*) override {}
};

struct EpMenuModule : Module {
	using Labels = std::vector<std::string>;
	using Read = std::function<int()>;
	using Write = std::function<void(int)>;
	using Command = std::function<void(ModuleWidget*, int)>;

	struct Binding {
		Read read;
		Write write;
		Command command;
		int last;
	};
	struct Definition {
		std::string name;
		int low, high;
		Labels labels;
	};
	std::vector<Definition> definitions;
	std::vector<Binding> bindings;
	int firstMenu = 0;

	void menuSetting(std::string name, int low, int high, Read read, Write write, Labels labels = {}) {
		definitions.push_back({name, low, high, std::move(labels)});
		bindings.push_back({read, write, {}, 0});
	}
	template <typename T>
	void menuChoice(std::string name, T& field, Labels labels) {
		int high = int(labels.size()) - 1;
		menuSetting(name, 0, high, [&field]() { return int(field); },
			[&field](int v) { field = v; }, std::move(labels));
	}
	template <typename T>
	void menuToggle(std::string name, T& field) {
		menuChoice(name, field, {"Off", "On"});
	}
	template <typename T>
	void menuNumber(std::string name, T& field, int low, int high) {
		menuSetting(name, low, high, [&field]() { return int(field); }, [&field](int v) { field = v; });
	}
	// Zero is always idle. Nonzero choices run once on the UI thread.
	void menuCommand(std::string name, Labels choices, Command run) {
		int high = int(choices.size());
		choices.insert(choices.begin(), "Idle");
		definitions.push_back({name, 0, high, std::move(choices)});
		bindings.push_back({{}, {}, run, 0});
	}

	// Bulk edits that have no existing editor history need their own Rack
	// undo step. The original Bridge transaction only changed a trigger.
	void menuEdit(std::string name, Labels choices, Write edit) {
		menuCommand(name, std::move(choices), [this, name, edit](ModuleWidget* w, int v) {
			if (!w) {
				edit(v);
				return;
			}
			auto* change = new history::ModuleChange;
			change->name = name;
			change->moduleId = id;
			change->oldModuleJ = w->toJson();
			edit(v);
			change->newModuleJ = w->toJson();
			if (json_equal(change->oldModuleJ, change->newModuleJ)) delete change;
			else APP->history->push(change);
		});
	}

	virtual void commonMenuSettings() = 0;

	void configWithMenus(int n, int inputs, int outputs, int lights) {
		firstMenu = n;
		commonMenuSettings();
		config(n + int(bindings.size()), inputs, outputs, lights);
		for (size_t i = 0; i < bindings.size(); ++i) {
			auto& d = definitions[i];
			auto& b = bindings[i];
			b.last = b.read ? b.read() : 0;
			auto* q = configSwitch<EpMenuQuantity>(n + i, d.low, d.high, b.last,
				(b.command ? "Action: " : "Menu: ") + d.name);
			q->labels = std::move(d.labels);
			q->randomizeEnabled = false;
			q->resetEnabled = bool(b.command);
		}
		std::vector<Definition>().swap(definitions);
	}

	// Only write to the original field when a controller changed the parameter.
	// A mouse edit, an expander or a panel button can also change that field.
	void syncMenuSettings(bool acceptWrites = true) {
		for (size_t i = 0; i < bindings.size(); ++i) {
			auto& b = bindings[i];
			if (!b.read) continue;
			auto& p = params[firstMenu + i];
			float raw = p.getValue();
			if (acceptWrites && raw != b.last) {
				auto* q = paramQuantities[firstMenu + i];
				int v = int(std::round(math::clamp(raw, q->minValue, q->maxValue)));
				if (v != b.last) b.write(v);
			}
			b.last = b.read();
			if (raw != b.last) p.setValue(b.last);
		}
	}

	void stepMenus(ModuleWidget* widget) {
		syncMenuSettings();
		for (size_t i = 0; i < bindings.size(); ++i) {
			auto& b = bindings[i];
			if (!b.command) continue;
			auto& p = params[firstMenu + i];
			float raw = p.getValue();
			if (raw == 0.f) continue;
			p.setValue(0.f);
			// Reject fractional values and out-of-range commands instead of
			// rounding them into a different action or slot.
			if (raw >= 1.f && raw <= paramQuantities[firstMenu + i]->maxValue && raw == std::floor(raw)) {
				b.command(widget, int(raw));
				syncMenuSettings();
			}
		}
	}

	void refreshMenus() {
		for (size_t i = 0; i < bindings.size(); ++i)
			if (bindings[i].command) params[firstMenu + i].setValue(0.f);
		syncMenuSettings(false);
	}

	// RackMCP takes its post-edit fingerprint before the next UI frame.
	// Include pending settings in that snapshot, but never execute commands
	// when saving, duplicating, previewing, or capturing undo history.
	json_t* toJson() override {
		syncMenuSettings();
		return Module::toJson();
	}

	void fromJson(json_t* root) override {
		Module::fromJson(root);
		refreshMenus();
	}

	using Module::onReset;
	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		refreshMenus();
	}
};

// Once per UI frame, including bypassed modules. No audio-rate polling, file
// dialogs, history edits or curve editing in the audio callback.
struct EpModuleWidget : ModuleWidget {
	void step() override {
		if (module) static_cast<EpMenuModule*>(module)->stepMenus(this);
		ModuleWidget::step();
	}
};
