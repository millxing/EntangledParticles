// make test-menus. Use the same raw parameter writes as RackMCP. No window,
// audio device, MIDI connection or changes to the user's Rack folder.
#include "../src/EpPanelTheme.hpp"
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
}

// Cycle the persisted settings and compare the restored parameters for each model.
// Exclude transient hardware state, the temporary spelling buffer, and the settings of Score
// for listening (start bar, loop, solo, mute: a loaded patch always plays the full song from bar 1).
// tests/test_score_rack.cpp tests those.
static void checkSettings(EpMenuModule& m) {
	for (int i = m.firstMenu; i < int(m.params.size()); ++i) {
		auto* q = m.paramQuantities[i];
		if (q->name.find("Action: ") == 0 || q->name.find("Menu: Name character") == 0
				|| q->name == "Menu: Use the Twister" || q->name == "Menu: Start bar"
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
		checkSettings(*m);
		controls += m->bindings.size();
		modules.push_back(std::move(m));
	}
	assert(modules.size() == 22);
	checkHosking();
	checkSpin();

	const int frames = 20000;
	auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < frames; ++i)
		for (auto& m : modules) m->stepMenus(nullptr);
	double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
	std::printf("%zu modules, %zu menu controls. Idle menu processing %.2f us/frame for the whole set.\n",
		modules.size(), controls, us / frames);
	rack::plugin::plugins.pop_back();
}
