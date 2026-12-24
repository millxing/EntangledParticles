#include "Label.hpp"
#include "EpUi.hpp"
#include <osdialog.h>

namespace {
struct LabelDisplay : TransparentWidget {
	LabelModule* label = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, label);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		auto font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const NVGcolor ink = epDisplayInk(label).bright;
		const char* text = label ? label->text.c_str() : LabelModule::hint();
		size_t digits = label ? label->trackLength() : 0;
		float top = 0.f;
		nvgSave(vg);
		nvgIntersectScissor(vg, 0, 0, box.size.x, box.size.y);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		if (digits) {
			// The number stays upright and on the same rail across a row of labels.
			epDrawPlate(vg, ink, 1.5f, 1.5f, box.size.x - 3.f, 24.f);
			nvgFillColor(vg, EP_LCD_BACK);
			nvgFontSize(vg, 20.f);
			nvgText(vg, box.size.x / 2.f, 13.5f, text, text + digits);
			top = 27.f;
			text += digits;
			while (*text == ' ' || *text == '\t')
				++text;
		}

		nvgTranslate(vg, box.size.x / 2.f, (box.size.y + top) / 2.f);
		nvgRotate(vg, label && label->topDown ? M_PI / 2.f : -M_PI / 2.f);
		nvgFillColor(vg, ink);
		const float available = box.size.y - top - 12.f;
		const float size = 25.f;
		nvgFontSize(vg, size);
		float width = nvgTextBounds(vg, 0, 0, text, nullptr, nullptr);
		if (width > available)
			nvgFontSize(vg, size * available / width);
		nvgText(vg, 0, 0, text, nullptr);
		nvgRestore(vg);
	}
};

struct LabelWidget : EpModuleWidget {
	LabelWidget(LabelModule* label) {
		setModule(label);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Label.svg")));
		auto* panel = new Panel;
		panel->box.size = box.size;
		addChild(panel);
		auto* display = new LabelDisplay;
		display->label = label;
		display->box.pos = Vec(2.f, 19.f);
		display->box.size = box.size.minus(display->box.pos.mult(2.f));
		addChild(display);
		epAddScrews(this);
	}

	struct Panel : EpPanelArtwork {
		void drawArtwork(const DrawArgs&, const EpPanelColors&) override {}
	};

	void edit() {
		auto* label = getModule<LabelModule>();
		if (!label)
			return;
		const auto& old = label->text;
		char* result = osdialog_prompt(OSDIALOG_INFO, "Enter label", old == LabelModule::hint() ? "" : old.c_str());
		if (!result)
			return;
		std::string text(result);
		std::free(result);
		if (text == old)
			return;
		auto* change = new history::ModuleChange;
		change->moduleId = label->id;
		change->name = "edit label";
		change->oldModuleJ = toJson();
		label->text = std::move(text);
		change->newModuleJ = toJson();
		APP->history->push(change);
	}

	void onDoubleClick(const DoubleClickEvent& e) override {
		e.consume(this);
		edit();
	}

	void appendContextMenu(Menu* menu) override {
		auto* label = getModule<LabelModule>();
		if (!label)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Enter label", "Double-click", [this]() { edit(); }));
		menu->addChild(createBoolPtrMenuItem("Highlight track number", "", &label->highlight));
		menu->addChild(createIndexSubmenuItem("Reading direction", {"Bottom to top", "Top to bottom"},
			[label]() { return int(label->topDown); },
			[label](int index) { label->topDown = index == 1; }));
		label->addPanelThemeMenu(menu);
		label->addDisplayColorMenu(menu);
	}
};
}

Model* modelLabel = createModel<LabelModule, LabelWidget>("Label");
