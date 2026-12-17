#include "plugin.hpp"
#include "EpUi.hpp"
#include "HoskingShared.hpp"

#include <atomic>

// Hosking CV: expander for Hosking. Put it directly to the right of Hosking.
// The TRACK knob selects one track. The ten inputs change the ten values of that track.
// A voltage adds to the knob value on Hosking: 10 V moves a value through its full range,
// and a negative voltage moves it down. Hosking reads this module, so process() here only
// finds out if a Hosking is connected.
// To change more than one track at the same time, put more Hosking CV modules in a row.
// Hosking MIDI expanders can be in the same row, in any order.

struct HoskingCV : EpPanelModule {
	enum ParamId {
		TRACK_PARAM = HOSKING_CV_TRACK_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		MOD_INPUT,  // 10 inputs, in the order of HoskingTrackParam
		INPUTS_LEN = MOD_INPUT + HOSKING_PARAMS_PER_TRACK
	};
	enum OutputId {
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	std::atomic<bool> linked{false};
	dsp::ClockDivider linkDivider;

	HoskingCV() {
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(TRACK_PARAM, 1.f, hosking::TRACK_COUNT, 1.f, "Track", {"1", "2", "3", "4"});
		for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i) {
			std::string name = HOSKING_PARAM_NAMES[i];
			name[0] = (char) std::toupper((unsigned char) name[0]);
			configInput(MOD_INPUT + i, name + " CV (adds to the knob; 10 V = full range)");
		}
		linkDivider.setDivision(256);
	}

	void process(const ProcessArgs&) override {
		if (linkDivider.process())
			linked = hoskingFindHost(this) != NULL;
	}
};

// Jack grid: two columns, five rows.
static const float HOSKING_CV_JACK_Y = 152.f;  // first row
static const float HOSKING_CV_ROW = 48.f;

struct HoskingCVLabels : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, colors.label);
		nvgFontSize(args.vg, 13);
		nvgText(args.vg, box.size.x / 2.f, 29, "hosking cv", nullptr);  // low: space below the screws
		nvgFontSize(args.vg, 10);
		nvgText(args.vg, box.size.x / 2.f, 78, "TRACK", nullptr);
		// Jack labels: a little smaller, to keep the bottom jacks out of the screw area.
		nvgFontSize(args.vg, 9);
		for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i)
			nvgText(args.vg, i % 2 == 0 ? 24.f : 66.f, HOSKING_CV_JACK_Y + (i / 2) * HOSKING_CV_ROW - 20.f, HOSKING_PARAM_LABELS[i], nullptr);
	}
};

// Small LCD: the selected track in the colour of that track, or a message if no Hosking is connected.
struct HoskingCVDisplay : TransparentWidget {
	HoskingCV* module = nullptr;

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			std::shared_ptr<window::Font> font = hoskingFont();
			if (font) {
				nvgFontFaceId(args.vg, font->handle);
				nvgFontSize(args.vg, 9);
				const NVGcolor labelColor = nvgRGB(128, 136, 131);
				if (module && !module->linked) {
					nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
					nvgFillColor(args.vg, labelColor);
					nvgText(args.vg, box.size.x / 2.f, box.size.y / 2.f, "NO HOSKING", nullptr);
				}
				else {
					int track = module ? (int) std::round(module->params[HoskingCV::TRACK_PARAM].getValue()) - 1 : 0;
					nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
					nvgFillColor(args.vg, labelColor);
					nvgText(args.vg, 6, box.size.y / 2.f, "TRACK", nullptr);
					nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
					nvgFillColor(args.vg, hoskingShade(hoskingTrackColor(track), 1.f));
					nvgText(args.vg, box.size.x - 6, box.size.y / 2.f, string::f("%d", hosking::clampValue(track, 0, 3) + 1).c_str(), nullptr);
				}
			}
		}
		Widget::drawLayer(args, layer);
	}
};

// Track selector. The pointer has the colour of the selected track.
struct HoskingCVTrackKnob : EpColorKnob {
	HoskingCVTrackKnob() {
		snap = true;
	}
	NVGcolor pointerColor() override {
		ParamQuantity* quantity = getParamQuantity();
		int track = quantity ? (int) std::round(quantity->getValue()) - 1 : 0;
		return hoskingShade(hoskingTrackColor(track), 1.f);
	}
};

struct HoskingCVWidget : EpModuleWidget {
	HoskingCVWidget(HoskingCV* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/HoskingCV.svg")));

		HoskingCVLabels* labels = new HoskingCVLabels;
		labels->box.size = box.size;
		addChild(labels);

		HoskingCVDisplay* display = new HoskingCVDisplay;
		display->module = module;
		display->box.pos = Vec(10, 44);
		display->box.size = Vec(70, 18);
		addChild(display);

		addParam(createParamCentered<HoskingCVTrackKnob>(Vec(45, 101), module, HoskingCV::TRACK_PARAM));
		for (int i = 0; i < HOSKING_PARAMS_PER_TRACK; ++i) {
			Vec pos(i % 2 == 0 ? 24.f : 66.f, HOSKING_CV_JACK_Y + (i / 2) * HOSKING_CV_ROW);
			addInput(createInputCentered<EpInputJack>(pos, module, HoskingCV::MOD_INPUT + i));
		}

		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		if (auto* m = dynamic_cast<HoskingCV*>(module)) {
			menu->addChild(new MenuSeparator);
			m->addPanelThemeMenu(menu);
		}
	}
};

Model* modelHoskingCV = createModel<HoskingCV, HoskingCVWidget>("HoskingCV");
