// make test-menus. Use the same raw parameter writes as RackMCP. No window,
// audio device, MIDI connection or changes to the user's Rack folder.
#include "../src/EpPanelTheme.hpp"
#include "../src/Label.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <set>

using Owner = std::unique_ptr<EpMenuModule>;
static Owner makeModule(Model* model) {
	return Owner(dynamic_cast<EpMenuModule*>(model->createModule()));
}

static int findParam(EpMenuModule& m, std::string name) {
	for (auto* q : m.paramQuantities)
		if (q->name == name) return q->paramId;
	std::fprintf(stderr, "Missing %s on %s\n", name.c_str(), m.model->slug.c_str());
	std::abort();
}

static void writeParam(EpMenuModule& m, std::string name, int value) {
	m.params[findParam(m, name)].setValue(value);
}

static void checkModel(EpMenuModule& m) {
	auto panel = dynamic_cast<EpPanelModule*>(&m);
	assert(panel);
	std::set<std::string> names;
	for (int i = m.firstMenu; i < int(m.params.size()); ++i) {
		auto* q = dynamic_cast<EpMenuQuantity*>(m.paramQuantities[i]);
		assert(q && q->paramId == i && q->snapEnabled && !q->randomizeEnabled && !q->smoothEnabled);
		assert(names.insert(q->name).second);
		assert(q->minValue <= q->defaultValue && q->defaultValue <= q->maxValue);
		assert(q->labels.empty() || int(q->labels.size()) == q->maxValue - q->minValue + 1);
		assert(m.params[i].getValue() == q->defaultValue);
	}
	// A mouse edit must reach the Bridge, and a Bridge edit must reach the patch
	// before RackMCP fingerprints it, even when no widget step has occurred.
	int theme = findParam(m, "Menu: Panel theme");
	panel->darkPanel = false;
	m.stepMenus(nullptr);
	assert(m.params[theme].getValue() == 0);
	m.params[theme].setValue(1);
	json_t* j = m.toJson();
	assert(json_is_true(json_object_get(json_object_get(j, "data"), "darkPanel")));
	auto* params = json_object_get(j, "params");
	assert(json_is_array(params));
	size_t index;
	json_t* item;
	json_array_foreach(params, index, item)
		assert(json_integer_value(json_object_get(item, "id")) < m.firstMenu);

	// A patch or preset containing a command ID must not fire it. Discard
	// commands already pending on the destination module as well.
	for (auto* q : m.paramQuantities) {
		if (q->name.find("Action: ") != 0) continue;
		m.params[q->paramId].setValue(1);
		json_array_append_new(params, json_pack("{s:i,s:i}", "id", q->paramId, "value", 1));
	}
	json_object_set_new(json_object_get(j, "data"), "darkPanel", json_false());
	m.fromJson(j);
	assert(m.params[theme].getValue() == 0);
	for (auto* q : m.paramQuantities)
		if (q->name.find("Action: ") == 0) assert(m.params[q->paramId].getValue() == 0);
	json_decref(j);
}

static void checkSplineLab2Import() {
	auto m = makeModule(modelSplineLab2);
	for (int old = 0; old <= 8; ++old) {
		auto previous = m->toJson();
		json_object_set_new(previous, "params", json_pack("[{s:i,s:i}]", "id", 5, "value", old));
		m->fromJson(previous);
		assert(m->params[5].getValue() == math::clamp(old, 2, 6));
		json_decref(previous);
	}
	auto patch = m->toJson();

	json_object_set_new(patch, "params", json_pack("[{s:i,s:f},{s:i,s:f}]", "id", 1, "value", -.75, "id", 8, "value", -.5));
	m->fromJson(patch);
	json_decref(patch);
	assert(m->params[1].getValue() == .75f);
	assert(m->params[8].getValue() == 0);
	patch = m->toJson();
	auto nodes = json_object_get(json_object_get(patch, "data"), "nodes");
	assert(json_number_value(json_array_get(json_array_get(nodes, 1), 2)) == -1);
	m->fromJson(patch);
	auto saved = m->dataToJson();
	assert(json_equal(json_object_get(patch, "data"), saved));
	json_decref(saved);
	json_decref(patch);
}

static void checkHosking() {
	auto m = makeModule(modelHosking);
	assert(m->firstMenu == 44);
	json_t* old = json_pack("{s:{s:i,s:i,s:i}}", "data", "root", 3, "scaleIndex", 6, "voiceCount", 2);
	json_object_set_new(old, "plugin", json_string("EntangledParticles"));
	json_object_set_new(old, "model", json_string("Hosking"));
	m->fromJson(old);
	json_decref(old);
	assert(m->params[findParam(*m, "Menu: Track 3 poly channels")].getValue() == 2);
	writeParam(*m, "Menu: Root note", 2);
	writeParam(*m, "Menu: Scale", 1);
	writeParam(*m, "Menu: Track 3 poly channels", 4);
	json_t* patch = m->toJson();
	auto copy = makeModule(modelHosking);
	copy->fromJson(patch);
	json_decref(patch);
	auto* data = copy->dataToJson();
	assert(json_integer_value(json_object_get(data, "root")) == 2);
	assert(json_integer_value(json_object_get(data, "scaleIndex")) == 1);
	auto* counts = json_object_get(data, "voiceCounts");
	for (int i = 0; i < 4; ++i)
		assert(json_integer_value(json_array_get(counts, i)) == (i == 2 ? 4 : 2));
	json_decref(data);
	for (auto& out : copy->outputs) out.channels = 1;
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (int i = 0; i < 64; ++i) copy->process(args);
	assert(copy->outputs[2].getChannels() == 4 && copy->outputs[6].getChannels() == 4);
	writeParam(*copy, "Action: Poly channels for all tracks", 7);
	copy->stepMenus(nullptr);
	assert(copy->params[findParam(*copy, "Action: Poly channels for all tracks")].getValue() == 0);
	writeParam(*copy, "Menu: Track 3 poly channels", 3);
	copy->stepMenus(nullptr);
	assert(copy->params[findParam(*copy, "Menu: Track 3 poly channels")].getValue() == 3);
}

static void checkLabel() {
	auto m = makeModule(modelLabel);
	auto& label = dynamic_cast<LabelModule&>(*m);
	assert(label.inputs.empty() && label.outputs.empty());
	assert(!label.topDown && label.highlight && label.darkPanel && label.color == 0);
	for (const char* name : {"", "DRUM - Bus", "808 Kick", "2nd Voice", "12-string", "A1 Lead", "04"}) {
		label.text = name;
		assert(label.trackLength() == 0);
	}
	label.text = "7 Bass";
	assert(label.trackLength() == 1);

	// A cf LABEL data object has only the text. Do not truncate it when
	// saving or changing the reading direction and number treatment.
	const char* text = "04 KICK - Acoustic thud with café reverb";
	json_t* data = json_pack("{s:s}", "lastPath", text);
	label.dataFromJson(data);
	json_decref(data);
	assert(label.trackLength() == 2);
	writeParam(label, "Menu: Highlight track number", 0);
	writeParam(label, "Menu: Reading direction", 1);
	writeParam(label, "Menu: Display color", 2);
	json_t* patch = label.toJson();
	auto copy = makeModule(modelLabel);
	copy->fromJson(patch);
	json_decref(patch);
	auto& restored = dynamic_cast<LabelModule&>(*copy);
	assert(restored.text == text && restored.trackLength() == 0);
	assert(restored.topDown && restored.color == 2);
	data = json_pack("{s:i}", "lastPath", 123);
	restored.dataFromJson(data);
	json_decref(data);
	assert(restored.text == text);
}

static void checkSpin() {
	auto m = makeModule(modelSpin);
	writeParam(*m, "Menu: Knob 1 colour", 2);
	writeParam(*m, "Menu: Knob 1 range", 3);
	writeParam(*m, "Menu: Name character 1 (ASCII)", 'a');
	writeParam(*m, "Menu: Name character 2 (ASCII)", 'b');
	writeParam(*m, "Action: Rename knob", 1);
	writeParam(*m, "Action: Copy knob settings to row", 1);
	m->stepMenus(nullptr);
	auto* data = m->dataToJson();
	auto* list = json_object_get(data, "knobs");
	auto* first = json_array_get(list, 0);
	assert(std::string(json_string_value(json_object_get(first, "name"))) == "AB");
	for (int i = 1; i < 4; ++i) {
		auto* knob = json_array_get(list, i);
		assert(json_equal(json_object_get(first, "colour"), json_object_get(knob, "colour")));
		assert(json_integer_value(json_object_get(knob, "range")) == 3);
		assert(!*json_string_value(json_object_get(knob, "name")));
	}
	assert(json_integer_value(json_object_get(json_array_get(list, 4), "range")) == 0);
	json_decref(data);

	// A copy to the column: knob 2 gives its range to knobs 6, 10 and 14 only.
	writeParam(*m, "Menu: Knob 2 range", 5);
	writeParam(*m, "Action: Copy knob settings to column", 2);
	m->stepMenus(nullptr);
	data = m->dataToJson();
	list = json_object_get(data, "knobs");
	for (int i = 0; i < 16; ++i) {
		int want = i % 4 == 1 ? 5 : i < 4 ? 3 : 0;
		assert(json_integer_value(json_object_get(json_array_get(list, i), "range")) == want);
	}
	assert(std::string(json_string_value(json_object_get(json_array_get(list, 0), "name"))) == "AB");
	json_decref(data);
}

// Cycle the persisted settings and compare the restored parameters for each model.
// Exclude transient hardware state, the temporary spelling buffer, and the settings of Score
// for listening (start bar, loop, solo, mute: a loaded patch always plays the full song from bar 1).
// tests/test_score_rack.cpp tests those.
static void checkSettings(EpMenuModule& m) {
	for (int i = m.firstMenu; i < int(m.params.size()); ++i) {
		auto* q = m.paramQuantities[i];
		if (q->name.find("Action: ") == 0 || q->name.find("Menu: Name character") == 0
				|| q->name == "Menu: Use the Twister" || q->name == "Menu: Twister controls this bank" || q->name == "Menu: Start bar"
				|| q->name == "Menu: Play (own clock)" || q->name == "Menu: Loop the section that plays" || q->name == "Menu: Solo output" || q->name == "Menu: Mute output") continue;
		int v = q->minValue == m.params[i].getValue() ? int(q->minValue) + 1 : int(q->minValue);
		if (q->name.find("colour") != std::string::npos) v = 2;
		if (q->name.find("Menu: Node ") == 0 && v == 1) continue; // No node in the default curve.
		m.params[i].setValue(v);
		m.stepMenus(nullptr);
		assert(m.params[i].getValue() == v);
	}
	json_t* patch = m.toJson();
	auto copy = makeModule(m.model);
	copy->fromJson(patch);
	json_decref(patch);
	for (int i = m.firstMenu; i < int(m.params.size()); ++i)
		assert(m.params[i].getValue() == copy->params[i].getValue());
}

static int findParamOrNone(EpMenuModule& m, std::string name) {
	for (auto* q : m.paramQuantities)
		if (q->name == name) return q->paramId;
	return -1;
}

// A module that a version before 0.85 saved has no panel theme: it opens in Light. A later
// file with no theme (a factory preset) keeps the theme of the module.
static void checkTheme(Model* model) {
	auto load = [&](const char* version, bool dark, bool wanted) {
		auto m = makeModule(model);
		dynamic_cast<EpPanelModule*>(m.get())->darkPanel = dark;
		json_t* j = json_pack("{s:s,s:s,s:[],s:{}}", "plugin", "EntangledParticles", "model", model->slug.c_str(), "params", "data");
		if (version) json_object_set_new(j, "version", json_string(version));
		m->fromJson(j);
		json_decref(j);
		assert(dynamic_cast<EpPanelModule*>(m.get())->darkPanel == wanted);
	};
	load("2.0.8", true, false);
	load(nullptr, true, false);
	load("2.0.85", true, true);
	load("2.0.95", true, true);
	load("2.0.95", false, false);
	load("2.1.0", true, true);
}

// The factory presets: presets/<module slug>/<name>.vcvm. Each file must be for its module,
// have only panel parameters with values in their range, and come back unchanged after a load
// and a save. A parameter with a new number or a new range then fails here, not in the user's Rack.
// A factory preset changes only the sound: it has no look or voice assignment settings, and a
// load keeps them.
static size_t checkPresets(Plugin& plugin) {
	size_t count = 0;
	if (!system::isDirectory("presets")) return 0;
	for (const std::string& dir : system::getEntries("presets")) {
		std::string slug = system::getFilename(dir);
		if (slug[0] == '.') continue;
		Model* model = plugin.getModel(slug);
		if (!model) {
			std::fprintf(stderr, "presets/%s: no module has this slug\n", slug.c_str());
			std::abort();
		}
		for (const std::string& path : system::getEntries(dir)) {
			if (system::getExtension(path) != ".vcvm") continue;
			auto fail = [&](const std::string& why) {
				std::fprintf(stderr, "%s: %s\n", path.c_str(), why.c_str());
				std::abort();
			};
			json_error_t error;
			json_t* file = json_load_file(path.c_str(), 0, &error);
			if (!file) fail(error.text);
			if (std::string(json_string_value(json_object_get(file, "plugin"))) != plugin.slug) fail("wrong plugin");
			if (std::string(json_string_value(json_object_get(file, "model"))) != slug) fail("wrong model");
			if (json_object_get(file, "id") || json_object_get(file, "pos")) fail("has patch data (id or pos)");
			auto m = makeModule(model);
			std::set<int> ids;
			size_t index;
			json_t* item;
			json_t* params = json_object_get(file, "params");
			json_array_foreach(params, index, item) {
				int id = json_integer_value(json_object_get(item, "id"));
				if (id < 0 || id >= m->firstMenu) fail(string::f("parameter %d is not a panel parameter", id));
				if (!ids.insert(id).second) fail(string::f("parameter %d is there two times", id));
				double value = json_number_value(json_object_get(item, "value"));
				auto* q = m->paramQuantities[id];
				if (value < q->minValue || value > q->maxValue) fail(string::f("parameter %d (%s) is out of range", id, q->name.c_str()));
			}
			// The look of the module before the load: not the defaults.
			static const char* const look[] = {"darkPanel", "color", "spectrum", "voiceAssignment", "followPitch", "showFirstVoice"};
			static const char* const lookMenu[] = {"Menu: Panel theme", "Menu: Display color", "Menu: Show spectrum",
				"Menu: Voice assignment", "Menu: Pitch behavior", "Menu: Voice shown"};
			static const int lookValue[] = {0, 2, 1, 3, 1, 1};
			json_t* fileData = json_object_get(file, "data");
			for (int i = 0; i < 6; ++i) {
				if (json_object_get(fileData, look[i])) fail(string::f("has the look setting %s. Use tools/factory_presets.py", look[i]));
				int param = findParamOrNone(*m, lookMenu[i]);
				if (param >= 0) m->params[param].setValue(lookValue[i]);
			}
			m->stepMenus(nullptr);
			json_t* before = m->toJson();
			m->fromJson(file);
			json_array_foreach(params, index, item) {
				int id = json_integer_value(json_object_get(item, "id"));
				float value = json_number_value(json_object_get(item, "value"));
				if (m->params[id].getValue() != value) fail(string::f("parameter %d changed in the load", id));
			}
			json_t* saved = m->toJson();
			json_t* savedData = json_object_get(saved, "data");
			for (int i = 0; i < 6; ++i) {
				json_t* was = json_object_get(json_object_get(before, "data"), look[i]);
				if (!was) continue;
				if (i == 0 && json_is_true(was)) fail("the test did not set the Light theme");
				if (!json_equal(was, json_object_get(savedData, look[i]))) fail(string::f("the load changed the look setting %s", look[i]));
				json_object_del(savedData, look[i]);
			}
			if (!json_equal(savedData, fileData)) fail("the settings changed in a load and a save");
			json_decref(saved);
			json_decref(before);
			json_decref(file);
			++count;
		}
	}
	return count;
}

int main() {
	Context context;
	context.engine = new engine::Engine;
	contextSet(&context);
	Plugin plugin;
	plugin.slug = "EntangledParticles";
	plugin.version = "2.0.0";
	init(&plugin);
	rack::plugin::plugins.push_back(&plugin);
	std::vector<Owner> modules;
	size_t controls = 0;
	for (auto* model : plugin.models) {
		auto m = makeModule(model);
		assert(m);
		checkModel(*m);
		checkTheme(model);
		checkSettings(*m);
		controls += m->bindings.size();
		modules.push_back(std::move(m));
	}
	assert(modules.size() == 23);
	// The slugs are frozen since 2026-12-20 (before the public beta). A patch stores the slug,
	// so a change or a removal breaks the patches of each user. A new module adds a slug here.
	static const char* const FROZEN_SLUGS[] = {
		"Hosking", "HoskingCV", "HoskingMidi", "HoskingSnap", "Songz", "Placard", "SplineLab", "Impulse",
		"Spool", "Orbitz", "Bounce", "BounceView", "Quantizz", "QuantizzConvert", "OndeSpectrale",
		"OndeFormantique", "Growl", "Haas", "Squish", "Nob", "Loupe", "Label", "Spin",
	};
	assert(plugin.slug == "EntangledParticles");
	for (const char* slug : FROZEN_SLUGS) {
		if (!plugin.getModel(slug)) {
			std::printf("Frozen slug is missing: %s\n", slug);
			assert(false);
		}
	}
	json_t* manifest = json_load_file("plugin.json", 0, nullptr);
	assert(manifest);
	plugin.modulesFromJson(json_object_get(manifest, "modules"));
	json_decref(manifest);
	assert(!modelSplineLab2->hidden);
	assert(modelSplineLab2->name == "SplineLab");
	assert(plugin.getModel("SplineLab") && !plugin.getModel("SplineLab2"));
	checkSplineLab2Import();
	checkHosking();
	checkSpin();
	checkLabel();

	const int frames = 20000;
	auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < frames; ++i)
		for (auto& m : modules) m->stepMenus(nullptr);
	double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
	std::printf("%zu modules, %zu menu controls. Idle menu processing %.2f us/frame for the whole set.\n",
		modules.size(), controls, us / frames);
	std::printf("%zu factory presets load and save with no change.\n", checkPresets(plugin));
	rack::plugin::plugins.pop_back();
}
