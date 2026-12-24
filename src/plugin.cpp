#include "plugin.hpp"
Plugin* pluginInstance;

#ifdef EP_SCREENSHOTS
#include "EpDisplayColor.hpp"
#include <cstdlib>
// Build for the pictures of the manual (see tools/screenshots.sh). Do not install this build.
//
// The screenshot mode of Rack (Rack -t) makes each panel with no module, as in the module browser.
// In this build, each panel gets a real module with its default settings (the same as after
// Initialize), and the module runs for a moment, so that the displays show real values.
// An expander gets its main module at its side (the main module is not in the picture), so that
// the expander shows its connected state.
// The modules are not in the engine: this code calls process() itself, as the module tests do.
namespace {
// Keeps the module at the side of the module in the picture. It is a child of the panel, so Rack
// deletes it together with the panel.
struct ShotNeighbour : widget::Widget {
	engine::Module* neighbour = nullptr;
	~ShotNeighbour() {
		if (neighbour)
			neighbour->onRemove(engine::Module::RemoveEvent());
		delete neighbour;
	}
};

// The widget of the module in the picture. Rack deletes a module of a panel through the engine,
// but this module is not in the engine. Thus the panel lets go of the module first.
struct ShotOwner : widget::Widget {
	app::ModuleWidget* panel = nullptr;
	engine::Module* module = nullptr;
	~ShotOwner() {
		// The other children of the panel are deleted before this one or after it. They do not
		// use the module in their destructors.
		if (panel)
			panel->module = nullptr;
		if (module)
			module->onRemove(engine::Module::RemoveEvent());
		delete module;
	}
};

// What the engine does after each frame: the message of an expander goes to the other side.
void shotFlip(engine::Module::Expander& expander) {
	if (expander.messageFlipRequested) {
		std::swap(expander.producerMessage, expander.consumerMessage);
		expander.messageFlipRequested = false;
	}
}

struct ShotModel : plugin::Model {
	plugin::Model* inner = nullptr;
	plugin::Model* left = nullptr;   // module at the left side (the main module of an expander)
	plugin::Model* right = nullptr;  // module at the right side (an expander)

	engine::Module* createModule() override {
		return inner->createModule();
	}

	app::ModuleWidget* createModuleWidget(engine::Module* m) override {
		if (m)
			return inner->createModuleWidget(m);
		m = inner->createModule();
		m->id = 1;
		if (slug == "SquishLight")
			static_cast<EpDisplayModule*>(m)->darkPanel = false;
		// The second gallery shows the display colour option.
		if (std::getenv("EP_SCREENSHOT_CYAN")) {
			if (auto* display = dynamic_cast<EpDisplayModule*>(m))
				display->color = 2;  // Cyan in the Display color menu.
		}
		if (inner == modelLabel) {
			json_t* data = json_pack("{s:s}", "lastPath", "04 KICK - Thud");
			m->dataFromJson(data);
			json_decref(data);
		}
		if (inner == modelPlacard) {
			json_t* data = m->dataToJson();
			json_object_set_new(data, "slide", json_integer(2));
			json_object_set_new(data, "text", json_string("The bass\n===\n# Two voices, one clock\nThe bass leaves room for the **snare**.\n\n- Kick on the one\n> - Bass on the offbeat\n- Echo in *triplets*\n===\nThe end"));
			m->dataFromJson(data);
			json_decref(data);
		}
		engine::Module* sides[2] = {nullptr, nullptr};
		if (left) {
			sides[0] = left->createModule();
			sides[0]->id = 2;
			sides[0]->rightExpander.module = m;
			sides[0]->rightExpander.moduleId = m->id;
			m->leftExpander.module = sides[0];
			m->leftExpander.moduleId = sides[0]->id;
		}
		if (right) {
			sides[1] = right->createModule();
			sides[1]->id = 3;
			sides[1]->leftExpander.module = m;
			sides[1]->leftExpander.moduleId = m->id;
			m->rightExpander.module = sides[1];
			m->rightExpander.moduleId = sides[1]->id;
		}
		// Use the same example start on Bounce and its separately captured expander.
		if (inner == modelBounce || left == modelBounce) {
			Module* bounce = inner == modelBounce ? m : sides[0];
			json_t* data = bounce->dataToJson();
			json_object_set_new(data, "randomStarts", json_pack("[i]", 4821));
			bounce->dataFromJson(data);
			json_decref(data);
		}
		// In the order of the rack: left to right.
		engine::Module* all[3] = {sides[0], m, sides[1]};
		engine::Module::SampleRateChangeEvent rateEvent;
		rateEvent.sampleRate = 48000.f;
		rateEvent.sampleTime = 1.f / 48000.f;
		for (engine::Module* each : all) {
			if (!each)
				continue;
			each->onAdd(engine::Module::AddEvent());
			each->onSampleRateChange(rateEvent);
			engine::Module::ExpanderChangeEvent expanderEvent;
			expanderEvent.side = 0;
			if (each->leftExpander.module)
				each->onExpanderChange(expanderEvent);
			expanderEvent.side = 1;
			if (each->rightExpander.module)
				each->onExpanderChange(expanderEvent);
		}
		// Let Bounce View collect a trail at the default speed.
		engine::Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		const int frames = inner == modelBounceView ? 48000 * 16 : 24000;
		for (int64_t frame = 0; frame < frames; ++frame) {
			args.frame = frame;
			for (engine::Module* each : all)
				if (each)
					each->process(args);
			for (engine::Module* each : all) {
				if (!each)
					continue;
				shotFlip(each->leftExpander);
				shotFlip(each->rightExpander);
			}
		}
		app::ModuleWidget* mw = inner->createModuleWidget(m);
		ShotOwner* owner = new ShotOwner;
		owner->panel = mw;
		owner->module = m;
		mw->addChild(owner);
		for (engine::Module* side : sides) {
			if (!side)
				continue;
			ShotNeighbour* keeper = new ShotNeighbour;
			keeper->neighbour = side;
			mw->addChild(keeper);
		}
		return mw;
	}
};

// `slug` is the file name of the picture. A slug that is not in plugin.json gives an extra picture.
void addShot(Plugin* p, const char* slug, plugin::Model* inner, plugin::Model* left = nullptr, plugin::Model* right = nullptr) {
	ShotModel* shot = new ShotModel;
	shot->slug = slug;
	shot->name = slug;
	shot->inner = inner;
	shot->left = left;
	shot->right = right;
	inner->plugin = p;
	if (left)
		left->plugin = p;
	if (right)
		right->plugin = p;
	p->addModel(shot);
}
}

void init(Plugin* p) {
	pluginInstance = p;
	addShot(p, "Hosking", modelHosking);
	addShot(p, "HoskingCV", modelHoskingCV, modelHosking);
	addShot(p, "HoskingMidi", modelHoskingMidi, modelHosking);
	addShot(p, "HoskingSnap", modelHoskingSnap, modelHosking);
	addShot(p, "Songz", modelScore);
	addShot(p, "Placard", modelPlacard);
	addShot(p, "SplineLab", modelSplineLab2);
	addShot(p, "Impulse", modelImpulse);
	addShot(p, "Spool", modelSpool);
	addShot(p, "Orbitz", modelOrbitz);
	addShot(p, "Bounce", modelBounce);
	addShot(p, "BounceView", modelBounceView, modelBounce);
	addShot(p, "Quantizz", modelQuantizz);
	addShot(p, "QuantizzConvert", modelQuantizzConvert, modelQuantizz);
	addShot(p, "OndeSpectrale", modelFourier2);
	addShot(p, "OndeFormantique", modelRipple2);
	addShot(p, "Growl", modelGrowl);
	addShot(p, "Haas", modelHaas);
	addShot(p, "Squish", modelSquish);
	addShot(p, "SquishLight", modelSquish);
	addShot(p, "Nob", modelNob);
	addShot(p, "Loupe", modelLoupe);
	addShot(p, "Label", modelLabel);
	addShot(p, "Spin", modelSpin);
	// Quantizz as it looks with Quantizz Convert at its right side.
	addShot(p, "QuantizzWithConvert", modelQuantizz, nullptr, modelQuantizzConvert);
}

#else

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelHosking);
	p->addModel(modelHoskingCV);
	p->addModel(modelHoskingMidi);
	p->addModel(modelHoskingSnap);
	p->addModel(modelScore);
	p->addModel(modelPlacard);
	p->addModel(modelSplineLab2);
	p->addModel(modelImpulse);
	p->addModel(modelSpool);
	p->addModel(modelOrbitz);
	p->addModel(modelBounce);
	p->addModel(modelBounceView);
	p->addModel(modelQuantizz);
	p->addModel(modelQuantizzConvert);
	p->addModel(modelFourier2);
	p->addModel(modelRipple2);
	p->addModel(modelGrowl);
	p->addModel(modelHaas);
	p->addModel(modelSquish);
	p->addModel(modelNob);
	p->addModel(modelLoupe);
	p->addModel(modelLabel);
	p->addModel(modelSpin);
}

#endif
