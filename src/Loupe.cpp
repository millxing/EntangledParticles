#include "plugin.hpp"
#include "EpUi.hpp"
#include "LoupeCore.hpp"

// Loupe: a magnifying glass for modules.
//
// While a Loupe is in the patch, the module below the mouse pointer shows a small circle in its
// top right corner. A click on the circle shows that module at a larger size, on top of the
// rack. A click, or mouse movement off the image, removes the image. The right-click menu of the
// Loupe sets which mouse button opens the image (left is the default).
//
// The module has no audio function. All the work is in LoupeOverlay, an invisible widget that
// Loupe puts on top of the rack view.

struct Loupe : EpDisplayModule {
	enum ParamId {
		FACTOR_PARAM,
		ICON_PARAM,  // 1: the circle shows on the modules; 0: no circle (Loupe does nothing)
		PARAMS_LEN
	};

	Loupe() {
		menuSetting("Open the image with", 0, 1, [this]() { return !leftClick; },
			[this](int v) { leftClick = v == 0; }, {"Left-click", "Right-click"});
		configWithMenus(PARAMS_LEN, 0, 0, 0);
		configSwitch(FACTOR_PARAM, 0.f, LOUPE_FACTOR_COUNT - 1, LOUPE_FACTOR_DEFAULT, "Zoom",
			{"1.5x", "2x", "3x", "4x"});
		getParamQuantity(FACTOR_PARAM)->randomizeEnabled = false;
		configSwitch(ICON_PARAM, 0.f, 1.f, 1.f, "Circle on the modules", {"Off", "On"});
		getParamQuantity(ICON_PARAM)->randomizeEnabled = false;
	}

	bool iconOn() {
		return params[ICON_PARAM].getValue() > 0.5f;
	}

	// Right-click menu: the mouse button that opens the image. Rack saves it with the patch.
	// The interface thread writes it and reads it. The audio thread does not use it.
	bool leftClick = true;

	float factor() {
		int index = (int) std::round(params[FACTOR_PARAM].getValue());
		return LOUPE_FACTORS[math::clamp(index, 0, LOUPE_FACTOR_COUNT - 1)];
	}

	void onReset() override {
		EpDisplayModule::onReset();
		leftClick = true;
	}

	json_t* dataToJson() override {
		json_t* root = EpDisplayModule::dataToJson();
		json_object_set_new(root, "leftClick", json_boolean(leftClick));
		return root;
	}

	void dataFromJson(json_t* root) override {
		EpDisplayModule::dataFromJson(root);
		json_t* value = json_object_get(root, "leftClick");
		if (json_is_boolean(value))
			leftClick = json_is_true(value);
	}
};


// The green disc with two small dark triangles that point away from each other (the "make larger"
// symbol of a Mac window). The overlay and the panel of the module use the same picture.
// `hot` is true when the mouse pointer is on the disc.
static const float LOUPE_ICON_CORNER = 0.47f;  // distance from the centre to each square corner, on each axis
static const float LOUPE_ICON_LEG = 0.66f;     // length of the two short sides of each triangle
static void loupeDrawButton(NVGcontext* vg, float x, float y, float radius, bool hot) {
	// Dark edge, thus the disc is clear on a light panel and on a dark panel.
	nvgBeginPath(vg);
	nvgCircle(vg, x, y, radius);
	nvgFillColor(vg, EP_LCD_BACK);
	nvgFill(vg);
	nvgBeginPath(vg);
	nvgCircle(vg, x, y, radius - 1.f);
	nvgFillColor(vg, hot ? nvgRGB(200, 255, 212) : EP_LCD_GREEN);
	nvgFill(vg);
	// Two triangles: one with its square corner at the top left, one at the bottom right.
	const float corner = radius * LOUPE_ICON_CORNER;
	const float leg = radius * LOUPE_ICON_LEG;
	nvgBeginPath(vg);
	nvgMoveTo(vg, x - corner, y - corner);
	nvgLineTo(vg, x - corner + leg, y - corner);
	nvgLineTo(vg, x - corner, y - corner + leg);
	nvgClosePath(vg);
	nvgMoveTo(vg, x + corner, y + corner);
	nvgLineTo(vg, x + corner - leg, y + corner);
	nvgLineTo(vg, x + corner, y + corner - leg);
	nvgClosePath(vg);
	nvgFillColor(vg, EP_LCD_BACK);
	nvgFill(vg);
}


struct LoupeOverlay;

// Draws the module that the loupe shows. It is the child of the framebuffer of the overlay, thus
// Rack draws the module at the full resolution of the zoomed image.
struct LoupeImageSource : widget::Widget {
	LoupeOverlay* overlay = nullptr;
	void draw(const DrawArgs& args) override;
};


// Invisible widget on top of the rack view. One for each Rack window, shared by all Loupe modules.
// It draws the circle and the zoomed image, and it gets the mouse events before the rack.
struct LoupeOverlay : widget::Widget {
	// Number of Loupe modules in the rack.
	int users = 0;
	// A Loupe that is not bypassed sets this each frame. The overlay does nothing when it is 0.
	int activeFrames = 0;
	// Settings of the Loupe module: the zoom, and the mouse button that opens the image.
	float factor = LOUPE_FACTORS[LOUPE_FACTOR_DEFAULT];
	int openButton = GLFW_MOUSE_BUTTON_LEFT;

	// Module below the mouse pointer (-1 = none), and its button.
	// The overlay keeps module IDs and not pointers, because the user can delete a module.
	int64_t hoverId = -1;
	LoupeButton button;

	// Module in the zoomed image (-1 = the image is closed).
	int64_t shownId = -1;
	LoupeImage image;
	// The overlay used the press of this mouse button, thus it also uses the release.
	int usedButton = -1;

	widget::FramebufferWidget* fb;
	LoupeImageSource* source;

	LoupeOverlay() {
		fb = new widget::FramebufferWidget;
		addChild(fb);
		source = new LoupeImageSource;
		source->overlay = this;
		fb->addChild(source);
		box = math::Rect(math::Vec(0, 0), math::Vec(0, 0));
	}

	// The overlay of this Rack window. Makes one if there is none.
	static LoupeOverlay* get() {
		for (widget::Widget* child : APP->scene->children) {
			LoupeOverlay* overlay = dynamic_cast<LoupeOverlay*>(child);
			if (overlay && !overlay->requestedDelete)
				return overlay;
		}
		LoupeOverlay* overlay = new LoupeOverlay;
		// Above the rack, but below the menu bar, the module browser, and the menus.
		APP->scene->addChildAbove(overlay, APP->scene->rackScroll);
		return overlay;
	}

	bool active() {
		return users > 0 && activeFrames > 0;
	}

	static app::ModuleWidget* moduleFor(int64_t id) {
		if (id < 0)
			return nullptr;
		return APP->scene->rack->getModule(id);
	}

	app::ModuleWidget* shownModule() {
		return moduleFor(shownId);
	}

	// The rack module below the mouse pointer.
	static app::ModuleWidget* hoveredModule() {
		widget::Widget* hovered = APP->event->hoveredWidget;
		if (!hovered)
			return nullptr;
		app::ModuleWidget* mw = dynamic_cast<app::ModuleWidget*>(hovered);
		if (!mw)
			mw = hovered->getAncestorOfType<app::ModuleWidget>();
		if (!mw || !mw->module)
			return nullptr;
		// Only a module in the rack. The module browser also has module widgets.
		if (APP->scene->rack->getModule(mw->module->id) != mw)
			return nullptr;
		return mw;
	}

	static float rackZoom(app::ModuleWidget* mw) {
		return mw->getRelativeZoom(APP->scene->rackScroll);
	}

	// Rectangle of a module on the screen, in the coordinates of this overlay.
	static LoupeRect moduleRect(app::ModuleWidget* mw) {
		const float zoom = rackZoom(mw);
		const math::Vec pos = mw->getRelativeOffset(math::Vec(0, 0), APP->scene->rackScroll);
		LoupeRect rect;
		rect.x = pos.x;
		rect.y = pos.y;
		rect.w = mw->box.size.x * zoom;
		rect.h = mw->box.size.y * zoom;
		return rect;
	}

	LoupeRect viewRect() {
		LoupeRect view;
		view.w = box.size.x;
		view.h = box.size.y;
		return view;
	}

	math::Vec mousePos() {
#ifdef LOUPE_SELFTEST
		// Rack reads the position of the real mouse each frame. The test uses its own position.
		if (testMouseOn)
			return testMouse;
#endif
		return APP->scene->getMousePos().minus(box.pos);
	}

	// Finds the module below the mouse pointer and the position of its button.
	void updateHover() {
		hoverId = -1;
		button = LoupeButton();
		// No button while the image is open, or while the user drags a knob, a cable, or a module.
		if (!active() || shownId >= 0 || APP->event->draggedWidget)
			return;
		app::ModuleWidget* mw = hoveredModule();
		if (!mw)
			return;
		button = loupeButton(moduleRect(mw), viewRect(), rackZoom(mw));
		if (button.visible)
			hoverId = mw->module->id;
	}

	bool open(int64_t id, math::Vec mouse) {
		app::ModuleWidget* mw = moduleFor(id);
		if (!mw)
			return false;
		image = loupeImage(moduleRect(mw), rackZoom(mw), factor, viewRect(), mouse.x, mouse.y);
		// Whole pixels give a sharp edge.
		image.rect.x = std::round(image.rect.x);
		image.rect.y = std::round(image.rect.y);
		fb->box.size = mw->box.size;
		source->box.size = mw->box.size;
		fb->deleteFramebuffer();
		fb->setDirty();
		shownId = id;
		hoverId = -1;
		button = LoupeButton();
		return true;
	}

	void close() {
		shownId = -1;
		// Give the graphics memory back.
		fb->deleteFramebuffer();
	}

	bool imageContains(math::Vec pos) {
		return shownId >= 0 && image.rect.contains(pos.x, pos.y);
	}

	void step() override {
		// Same area as the rack view. Then the image cannot cover the menu bar.
		box = APP->scene->rackScroll->box;

		if (shownId >= 0) {
			app::ModuleWidget* mw = shownModule();
			const math::Vec mouse = mousePos();
			bool keep = active() && mw
				&& mw->box.size.equals(source->box.size)
				&& image.rect.contains(mouse.x, mouse.y)
				&& !APP->scene->browser->isVisible();
			if (keep)
				fb->setDirty();  // the image is live: draw the module again each frame
			else
				close();
		}
#ifdef LOUPE_SELFTEST
		if (testHoldHover)
			APP->event->handleHover(testMouse.plus(box.pos), math::Vec(0, 0));
#endif
		updateHover();
		if (activeFrames > 0)
			activeFrames--;
		Widget::step();
#ifdef LOUPE_SELFTEST
		selfTest();
#endif
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		if (shownId >= 0) {
			if (!shownModule())
				return;
			const LoupeRect& r = image.rect;
			// Shadow around the image.
			nvgBeginPath(vg);
			nvgRect(vg, r.x - 40.f, r.y - 40.f, r.w + 80.f, r.h + 80.f);
			nvgRect(vg, r.x, r.y, r.w, r.h);
			nvgPathWinding(vg, NVG_HOLE);
			nvgFillPaint(vg, nvgBoxGradient(vg, r.x, r.y + 3.f, r.w, r.h, 4.f, 28.f,
				nvgRGBAf(0, 0, 0, 0.6f), nvgRGBAf(0, 0, 0, 0)));
			nvgFill(vg);

			// The module. The framebuffer reads the scale from the transform, thus it draws
			// the module with all the pixels of the larger size.
			nvgSave(vg);
			nvgTranslate(vg, r.x, r.y);
			nvgScale(vg, image.scale, image.scale);
			DrawArgs fbArgs = args;
			fbArgs.clipBox = fb->box.zeroPos();
			if (!fb->getFramebuffer()) {
				// First frame: draw now. Rack can delay a framebuffer when a frame is slow,
				// and the image would be empty for a moment.
				float t[6];
				nvgCurrentTransform(vg, t);
				math::Vec offset = math::Vec(t[4], t[5]);
				fb->render(math::Vec(t[0], t[3]), offset.minus(offset.floor()), fbArgs.clipBox);
			}
#ifdef LOUPE_SELFTEST
			const double drawStart = system::getTime();
#endif
			fb->draw(fbArgs);
#ifdef LOUPE_SELFTEST
			testDrawSeconds += system::getTime() - drawStart;
			testDrawCount++;
#endif
			nvgRestore(vg);

			// Frame.
			nvgBeginPath(vg);
			nvgRect(vg, r.x - 0.75f, r.y - 0.75f, r.w + 1.5f, r.h + 1.5f);
			nvgStrokeColor(vg, EP_LCD_GREEN);
			nvgStrokeWidth(vg, 1.5f);
			nvgStroke(vg);
			return;
		}
		if (hoverId >= 0 && button.visible) {
			const math::Vec mouse = mousePos();
			loupeDrawButton(vg, button.x, button.y, button.radius, button.contains(mouse.x, mouse.y));
		}
		// No Widget::draw(): the overlay draws its framebuffer itself, at the zoomed size.
	}

	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_RELEASE) {
			// The release of a click that the overlay used must not go to the module below.
			if (e.button == usedButton) {
				usedButton = -1;
				e.consume(this);
			}
			return;
		}
		if (e.action != GLFW_PRESS)
			return;
		usedButton = -1;
		if (shownId >= 0) {
			// Any click closes the image. The click does not go to the modules below the image.
			if (imageContains(e.pos)) {
				close();
				usedButton = e.button;
				e.consume(this);
			}
			return;
		}
		// A click on the circle with the selected mouse button opens the image. All other clicks go to the rack.
		if (e.button == openButton && active() && hoverId >= 0 && button.contains(e.pos.x, e.pos.y)) {
			if (open(hoverId, e.pos)) {
				usedButton = e.button;
				e.consume(this);
			}
		}
	}

	// While the image is open, the modules below the image get no mouse and key events.
	// The user cannot see them, thus a tooltip or a key command there would be an error.
	void onHover(const HoverEvent& e) override {
		if (imageContains(e.pos))
			e.consume(this);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (imageContains(e.pos))
			e.consume(this);
	}
	void onHoverText(const HoverTextEvent& e) override {
		if (imageContains(e.pos))
			e.consume(this);
	}
	void onHoverKey(const HoverKeyEvent& e) override {
		if (!imageContains(e.pos))
			return;
		if (e.action == GLFW_PRESS && e.key == GLFW_KEY_ESCAPE)
			close();
		e.consume(this);
	}
	void onDragHover(const DragHoverEvent& e) override {
		if (imageContains(e.pos))
			e.consume(this);
	}
	void onPathDrop(const PathDropEvent& e) override {
		if (imageContains(e.pos))
			e.consume(this);
	}

#ifdef LOUPE_SELFTEST
	bool testMouseOn = false;
	math::Vec testMouse;
	// Sends the test mouse position to Rack again each frame, as the real mouse does.
	bool testHoldHover = false;
	double testDrawSeconds = 0.;
	int testDrawCount = 0;
	void selfTest();
#endif
};


void LoupeImageSource::draw(const DrawArgs& args) {
	app::ModuleWidget* mw = overlay ? overlay->shownModule() : nullptr;
	if (!mw)
		return;
	NVGcontext* vg = args.vg;
	DrawArgs moduleArgs = args;
	moduleArgs.clipBox = mw->box.zeroPos();

	// Dark background, because a bypassed module is partly transparent.
	nvgBeginPath(vg);
	nvgRect(vg, 0, 0, box.size.x, box.size.y);
	nvgFillColor(vg, nvgRGB(0x30, 0x30, 0x30));
	nvgFill(vg);

	nvgSave(vg);
	mw->draw(moduleArgs);
	nvgRestore(vg);

	// View > Room brightness: the same darkness that the rack has at the mouse pointer.
	const float dark = 1.f - settings::rackBrightness - settings::spotlightBrightness;
	if (dark > 0.f) {
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, box.size.x, box.size.y);
		nvgFillColor(vg, nvgRGBAf(0, 0, 0, std::min(dark, 1.f)));
		nvgFill(vg);
	}

	// Lights and lit displays (Rack draws them in layer 1, after the darkness).
	nvgSave(vg);
	mw->drawLayer(moduleArgs, 1);
	nvgRestore(vg);
}


// Panel layout (3 HP). Three groups (button, ICON switch, zoom) with four equal spaces of about
// 40 px: below the title, between the groups, and above the bottom screw.
static const float LOUPE_TITLE_Y = 29.f;   // the same as the other narrow modules (space below the screw)
static const float LOUPE_BUTTON_Y = 85.f;
static const float LOUPE_ICON_LABEL_Y = 171.f;
static const float LOUPE_ICON_SWITCH_Y = 179.f;  // top edge of the ICON switch
static const float LOUPE_ZOOM_LABEL_Y = 244.f;
static const float LOUPE_SELECTOR_Y = 254.f;  // top edge of the zoom selector

struct LoupeLabels : EpPanelArtwork {
	Loupe* module = nullptr;

	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		std::shared_ptr<window::Font> font = epFont();
		if (!font)
			return;
		NVGcontext* vg = args.vg;
		const float cx = box.size.x / 2.f;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, cx, LOUPE_TITLE_Y, "loupe", nullptr);

		// The same circle that shows on the modules, and how to use it. It is faint while ICON is off.
		const bool on = !module || module->iconOn();
		nvgSave(vg);
		nvgGlobalAlpha(vg, on ? 1.f : 0.3f);
		loupeDrawButton(vg, cx, LOUPE_BUTTON_Y, 11.f, false);
		nvgRestore(vg);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 10);
		nvgText(vg, cx, LOUPE_BUTTON_Y + 24.f, (!module || module->leftClick) ? "LEFT" : "RIGHT", nullptr);
		nvgText(vg, cx, LOUPE_BUTTON_Y + 36.f, "CLICK", nullptr);
		nvgText(vg, cx, LOUPE_ICON_LABEL_Y, "ICON", nullptr);
		nvgText(vg, cx, LOUPE_ZOOM_LABEL_Y, "ZOOM", nullptr);
	}
};


// Zoom selector: a vertical LCD with one row for each zoom. Click a row to select it.
// The row in use is bright, with a bar at its left side.
static const char* const LOUPE_FACTOR_LABELS[LOUPE_FACTOR_COUNT] = {"1.5x", "2x", "3x", "4x"};
struct LoupeZoomSelector : app::ParamWidget {
	static constexpr float ROW = 16.f;
	static constexpr float PAD = 3.f;

	LoupeZoomSelector() {
		box.size = Vec(35.f, LOUPE_FACTOR_COUNT * ROW + 2 * PAD);
	}

	int index() {
		engine::ParamQuantity* quantity = getParamQuantity();
		int i = quantity ? (int) std::round(quantity->getValue()) : LOUPE_FACTOR_DEFAULT;
		return math::clamp(i, 0, LOUPE_FACTOR_COUNT - 1);
	}

	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		std::shared_ptr<window::Font> font = epFont();
		if (layer == 1 && font) {
			NVGcontext* vg = args.vg;
			const auto& ink = epDisplayInk(module);
			const int current = index();
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 10);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			for (int i = 0; i < LOUPE_FACTOR_COUNT; ++i) {
				const float top = PAD + i * ROW;
				if (i == current) {
					nvgBeginPath(vg);
					nvgRoundedRect(vg, 3.f, top + 1.f, box.size.x - 6.f, ROW - 2.f, 2.f);
					nvgFillColor(vg, ink.shade(0.21f));
					nvgFill(vg);
					nvgBeginPath(vg);
					nvgRect(vg, 3.f, top + 3.f, 1.6f, ROW - 6.f);
					nvgFillColor(vg, ink.bright);
					nvgFill(vg);
				}
				nvgFillColor(vg, i == current ? ink.bright : ink.dim);
				nvgText(vg, box.size.x / 2.f + 1.f, top + ROW / 2.f, LOUPE_FACTOR_LABELS[i], nullptr);
			}
		}
		ParamWidget::drawLayer(args, layer);
	}

	void onButton(const ButtonEvent& e) override {
		engine::ParamQuantity* quantity = getParamQuantity();
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && quantity) {
			const int row = math::clamp((int) ((e.pos.y - PAD) / ROW), 0, LOUPE_FACTOR_COUNT - 1);
			const float oldValue = quantity->getValue();
			if (oldValue != row) {
				quantity->setValue(row);
				history::ParamChange* change = new history::ParamChange;
				change->name = "change zoom";
				change->moduleId = module->id;
				change->paramId = paramId;
				change->oldValue = oldValue;
				change->newValue = row;
				APP->history->push(change);
			}
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);  // right-click menu of the parameter
	}
};


// ICON switch: a small LCD that shows ON or OFF. Click it to change.
static const char* const LOUPE_ICON_LABELS[2] = {"OFF", "ON"};
struct LoupeIconSwitch : EpTextSwitch {
	LoupeIconSwitch() {
		labels = LOUPE_ICON_LABELS;
		labelCount = 2;
		browserIndex = 1;
		box.size.x = 35.f;
	}
};


struct LoupeWidget : EpModuleWidget {
	// The overlay stays alive while `users` is not 0, thus this pointer is safe.
	LoupeOverlay* overlay = nullptr;

	LoupeWidget(Loupe* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Loupe.svg")));

		LoupeLabels* labels = new LoupeLabels;
		labels->box.size = box.size;
		labels->module = module;
		addChild(labels);

		LoupeIconSwitch* iconSwitch = createParam<LoupeIconSwitch>(Vec(0, LOUPE_ICON_SWITCH_Y), module, Loupe::ICON_PARAM);
		iconSwitch->box.pos.x = (box.size.x - iconSwitch->box.size.x) / 2.f;
		addParam(iconSwitch);

		LoupeZoomSelector* selector = createParam<LoupeZoomSelector>(Vec(0, LOUPE_SELECTOR_Y), module, Loupe::FACTOR_PARAM);
		selector->box.pos.x = (box.size.x - selector->box.size.x) / 2.f;
		addParam(selector);

		epAddScrews(this);

		// No overlay for the picture in the module browser (it has no module).
		if (module && APP->scene) {
			overlay = LoupeOverlay::get();
			overlay->users++;
		}
	}

	~LoupeWidget() {
		// The rack view deletes the overlay in its next frame. This is safe when Rack closes also.
		if (overlay && --overlay->users == 0)
			overlay->requestDelete();
	}

	void step() override {
		Loupe* loupe = dynamic_cast<Loupe*>(module);
		if (overlay && loupe && !loupe->isBypassed() && loupe->iconOn()) {
			overlay->activeFrames = 2;
			overlay->factor = loupe->factor();
			overlay->openButton = loupe->leftClick ? GLFW_MOUSE_BUTTON_LEFT : GLFW_MOUSE_BUTTON_RIGHT;
		}
		EpModuleWidget::step();
	}

	void appendContextMenu(Menu* menu) override {
		Loupe* loupe = dynamic_cast<Loupe*>(module);
		if (!loupe)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Open the image with", {"Left-click", "Right-click"},
			[=]() { return loupe->leftClick ? 0 : 1; },
			[=](int index) { loupe->leftClick = index == 0; }));
		loupe->addPanelThemeMenu(menu);
		loupe->addDisplayColorMenu(menu);
	}
};

Model* modelLoupe = createModel<Loupe, LoupeWidget>("Loupe");


#ifdef LOUPE_SELFTEST
// Test of the overlay in a real Rack window. A normal build does not contain this code.
//
// How to run it:
// 1. Build with `make dist EXTRA_FLAGS=-DLOUPE_SELFTEST` (first `touch src/Loupe.cpp`).
// 2. Put dist/EntangledParticles in the plugins folder of a temporary Rack user folder. Do not
//    use your usual Rack folder: the test deletes modules.
// 3. Write autosave/patch.json there, with two other modules first and then one Loupe.
// 4. Start Rack with `Rack -u <temporary folder>`. The test starts after 80 frames.
//
// The test sends mouse and key events through the event system of Rack, the same path that the
// real mouse uses. It writes the results to log.txt ("LOUPE SELFTEST") and pictures to
// <temporary folder>/loupe-selftest/. After the test, build again without the flag.
#include <stb_image_write.h>

static int loupeTestFailures = 0;
#define LOUPE_CHECK(condition) \
	do { \
		if (!(condition)) { \
			WARN("LOUPE SELFTEST FAIL line %d: %s", __LINE__, #condition); \
			loupeTestFailures++; \
		} \
	} while (0)

static void loupeSavePixels(const std::string& path, int width, int height) {
	std::vector<uint8_t> pixels((size_t) width * height * 4);
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	std::vector<uint8_t> flipped(pixels.size());
	for (int y = 0; y < height; ++y)
		std::memcpy(&flipped[(size_t) y * width * 4], &pixels[(size_t) (height - 1 - y) * width * 4], (size_t) width * 4);
	stbi_write_png(path.c_str(), width, height, 4, flipped.data(), width * 4);
}

// The module browser is a MenuOverlay also, and it is always a child of the scene. It is not a menu.
static bool loupeMenuIsOpen() {
	for (widget::Widget* child : APP->scene->children)
		if (child != APP->scene->browser && dynamic_cast<ui::MenuOverlay*>(child))
			return true;
	return false;
}

static void loupeCloseMenus() {
	for (widget::Widget* child : APP->scene->children)
		if (child != APP->scene->browser && dynamic_cast<ui::MenuOverlay*>(child))
			child->requestDelete();
}

void LoupeOverlay::selfTest() {
	static int frame = 0;
	static int64_t targetIds[2] = {-1, -1};
	static int64_t loupeId = -1;
	static size_t moduleCount = 0;
	static std::string dir;
	frame++;

	// Scene position of a point of this overlay.
	auto scenePos = [this](float x, float y) { return math::Vec(x, y).plus(box.pos); };
	auto hover = [&](float x, float y) {
		testMouseOn = true;
		testMouse = math::Vec(x, y);
		APP->event->handleHover(scenePos(x, y), math::Vec(0, 0));
		updateHover();
	};
	auto click = [&](float x, float y, int mouseButton) {
		APP->event->handleButton(scenePos(x, y), mouseButton, GLFW_PRESS, 0);
		APP->event->handleButton(scenePos(x, y), mouseButton, GLFW_RELEASE, 0);
	};
	// Moves the mouse to the module, then to its button, and clicks the button.
	auto openOn = [&](int64_t id) {
		app::ModuleWidget* mw = moduleFor(id);
		if (!mw)
			return false;
		LoupeRect r = moduleRect(mw);
		hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
		if (hoverId != id || !button.visible)
			return false;
		LoupeButton b = button;
		hover(b.x, b.y);
		click(b.x, b.y, openButton);
		return shownId == id;
	};
	auto saveImage = [&](const std::string& name) {
		if (!fb->getFramebuffer()) {
			WARN("LOUPE SELFTEST: no framebuffer for %s", name.c_str());
			loupeTestFailures++;
			return;
		}
		int width, height;
		nvgImageSize(APP->window->vg, fb->getImageHandle(), &width, &height);
		nvgluBindFramebuffer(fb->getFramebuffer());
		loupeSavePixels(dir + name + "-image.png", width, height);
		nvgluBindFramebuffer(NULL);
		glfwGetFramebufferSize(APP->window->win, &width, &height);
		glReadBuffer(GL_FRONT);
		loupeSavePixels(dir + name + "-window.png", width, height);
		glReadBuffer(GL_BACK);
		INFO("LOUPE SELFTEST: saved %s, image rect %g %g %g %g scale %g, view %g %g, pixel ratio %g", name.c_str(),
			image.rect.x, image.rect.y, image.rect.w, image.rect.h, image.scale, box.size.x, box.size.y, APP->window->pixelRatio);
		INFO("LOUPE SELFTEST: drawing of the image: %.2f ms for each frame (%d frames)",
			testDrawCount ? 1000. * testDrawSeconds / testDrawCount : 0., testDrawCount);
		testDrawSeconds = 0.;
		testDrawCount = 0;
	};
	auto saveWindow = [&](const std::string& name) {
		int width, height;
		glfwGetFramebufferSize(APP->window->win, &width, &height);
		glReadBuffer(GL_FRONT);
		loupeSavePixels(dir + name + "-window.png", width, height);
		glReadBuffer(GL_BACK);
	};

	switch (frame) {
		case 80: {
			// Put the modules in the view, at a rack zoom of 100%.
			APP->scene->rackScroll->zoomToModules();
			APP->scene->rackScroll->setZoom(1.f);
			// A new Rack user folder can show a dialog at the start. It would get all the mouse events.
			for (widget::Widget* child : APP->scene->children) {
				INFO("LOUPE SELFTEST: scene child %s visible %d", typeid(*child).name(), (int) child->isVisible());
				for (widget::Widget* grandchild : child->children)
					INFO("LOUPE SELFTEST:     %s", typeid(*grandchild).name());
			}
			loupeCloseMenus();
			dir = asset::user("loupe-selftest/");
			system::createDirectories(dir);
		} break;

		case 83: {
			// Pictures of the button: mouse on the module, then mouse on the button.
			app::ModuleWidget* mw = APP->scene->rack->getModules().front();
			LoupeRect r = moduleRect(mw);
			hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
			testHoldHover = true;
		} break;

		case 86: {
			LOUPE_CHECK(hoverId >= 0 && button.visible);
			saveWindow("0-button");
			hover(button.x + 2.f, button.y + 1.f);
		} break;

		case 89: {
			LOUPE_CHECK(hoverId >= 0 && button.visible);
			saveWindow("0-button-mouse-on-it");
			testHoldHover = false;
		} break;

		case 90: {
			for (app::ModuleWidget* mw : APP->scene->rack->getModules()) {
				if (dynamic_cast<Loupe*>(mw->module))
					loupeId = mw->module->id;
				else if (targetIds[0] < 0)
					targetIds[0] = mw->module->id;
				else if (targetIds[1] < 0)
					targetIds[1] = mw->module->id;
			}
			moduleCount = APP->scene->rack->getModules().size();
			INFO("LOUPE SELFTEST: start, %d modules, targets %lld %lld, loupe %lld", (int) moduleCount,
				(long long) targetIds[0], (long long) targetIds[1], (long long) loupeId);
			LOUPE_CHECK(targetIds[0] >= 0 && targetIds[1] >= 0 && loupeId >= 0);
			LOUPE_CHECK(users == 1);
			LOUPE_CHECK(active());

			// 1. The button shows on the module below the mouse, in its top right corner.
			app::ModuleWidget* mw = moduleFor(targetIds[0]);
			LoupeRect r = moduleRect(mw);
			hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
			LOUPE_CHECK(hoverId == targetIds[0]);
			LOUPE_CHECK(button.visible);
			LOUPE_CHECK(button.x > r.x + r.w - 30.f && button.x < r.x + r.w && button.y > r.y && button.y < r.y + 30.f);
			INFO("LOUPE SELFTEST: module rect %g %g %g %g, button %g %g r %g", r.x, r.y, r.w, r.h, button.x, button.y, button.radius);

			// 2. No button on the rack background.
			hover(box.size.x - 20.f, box.size.y - 20.f);
			LOUPE_CHECK(hoverId == -1);

			// 3. The default is the left mouse button. A right-click on the button goes to the rack:
			// it does not open the image.
			LOUPE_CHECK(openButton == GLFW_MOUSE_BUTTON_LEFT);
			hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
			LoupeButton b = button;
			hover(b.x, b.y);
			LOUPE_CHECK(hoverId == targetIds[0]);
			APP->event->handleButton(scenePos(b.x, b.y), GLFW_MOUSE_BUTTON_RIGHT, GLFW_PRESS, 0);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(APP->event->draggedWidget != this);
			APP->event->handleButton(scenePos(b.x, b.y), GLFW_MOUSE_BUTTON_RIGHT, GLFW_RELEASE, 0);
			LOUPE_CHECK(shownId == -1);
			// With no licence, the right-click goes through the module to the rack, and the rack
			// opens the module browser (see check 11).
			APP->scene->browser->hide();
			loupeCloseMenus();
		} break;

		case 92: {
			// 4. A left-click on the button opens the image. No context menu opens, and no drag starts.
			LOUPE_CHECK(openOn(targetIds[0]));
			LOUPE_CHECK(!loupeMenuIsOpen());
			LOUPE_CHECK(APP->event->draggedWidget == nullptr);
			const math::Vec mouse = mousePos();
			LOUPE_CHECK(image.rect.contains(mouse.x, mouse.y));
			LOUPE_CHECK(image.scale > 1.99f && image.scale < 2.01f);
		} break;

		case 96: {
			// 5. The image is still open after some frames, and Rack has drawn it.
			LOUPE_CHECK(shownId == targetIds[0]);
			if (shownId < 0)
				WARN("LOUPE SELFTEST: the image closed early. The real mouse possibly moved in the test window.");
			saveImage("1-" + moduleFor(targetIds[0])->model->slug);

			// 6. The modules below the image get no hover, scroll, and key events.
			float cx = image.rect.x + image.rect.w / 2.f, cy = image.rect.y + image.rect.h / 2.f;
			hover(cx, cy);
			LOUPE_CHECK(APP->event->hoveredWidget == this);
			LOUPE_CHECK(shownId == targetIds[0]);
			math::Vec offset = APP->scene->rackScroll->offset;
			LOUPE_CHECK(APP->event->handleScroll(scenePos(cx, cy), math::Vec(0, -50)));
			LOUPE_CHECK(APP->scene->rackScroll->offset.equals(offset));
			APP->event->handleKey(scenePos(cx, cy), GLFW_KEY_BACKSPACE, 0, GLFW_PRESS, 0);
			APP->event->handleKey(scenePos(cx, cy), GLFW_KEY_BACKSPACE, 0, GLFW_RELEASE, 0);
			LOUPE_CHECK(APP->scene->rack->getModules().size() == moduleCount);
			LOUPE_CHECK(shownId == targetIds[0]);

			// 7. A left-click closes the image, and does nothing else.
			click(cx, cy, GLFW_MOUSE_BUTTON_LEFT);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(!loupeMenuIsOpen());
			LOUPE_CHECK(APP->event->draggedWidget == nullptr);
			LOUPE_CHECK(fb->getFramebuffer() == nullptr);
		} break;

		case 98: {
			// 8. A right-click also closes the image, with no context menu.
			LOUPE_CHECK(openOn(targetIds[0]));
			click(image.rect.x + image.rect.w / 2.f, image.rect.y + image.rect.h / 2.f, GLFW_MOUSE_BUTTON_RIGHT);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(!loupeMenuIsOpen());
			// 9. Escape closes the image.
			LOUPE_CHECK(openOn(targetIds[0]));
			const math::Vec mouse = mousePos();
			APP->event->handleKey(scenePos(mouse.x, mouse.y), GLFW_KEY_ESCAPE, 0, GLFW_PRESS, 0);
			APP->event->handleKey(scenePos(mouse.x, mouse.y), GLFW_KEY_ESCAPE, 0, GLFW_RELEASE, 0);
			LOUPE_CHECK(shownId == -1);
			// 10. Mouse movement off the image closes it (in the next frame).
			LOUPE_CHECK(openOn(targetIds[0]));
			testMouse = math::Vec(image.rect.x + image.rect.w + 30.f, image.rect.y + image.rect.h / 2.f);
			APP->event->handleHover(scenePos(testMouse.x, testMouse.y), math::Vec(0, 0));
			LOUPE_CHECK(shownId == targetIds[0]);
		} break;

		case 100: {
			LOUPE_CHECK(shownId == -1);
			// 11. Clicks on the module, not on the button, go to the rack. The overlay does not use them.
			// First a left-click, then a right-click.
			// (The test cannot check that the context menu opens: Rack Pro opens no module menu in a
			// user folder that has no licence, and the test folder has none.)
			app::ModuleWidget* mw = moduleFor(targetIds[0]);
			LoupeRect r = moduleRect(mw);
			hover(r.x + 4.f, r.y + r.h - 4.f);
			LOUPE_CHECK(hoverId == targetIds[0]);
			APP->event->handleButton(scenePos(r.x + 4.f, r.y + r.h - 4.f), GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(APP->event->draggedWidget != nullptr && APP->event->draggedWidget != this);
			APP->event->handleButton(scenePos(r.x + 4.f, r.y + r.h - 4.f), GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
			LOUPE_CHECK(shownId == -1);
			APP->event->handleButton(scenePos(r.x + 4.f, r.y + r.h - 4.f), GLFW_MOUSE_BUTTON_RIGHT, GLFW_PRESS, 0);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(APP->event->draggedWidget != nullptr && APP->event->draggedWidget != this);
			APP->event->handleButton(scenePos(r.x + 4.f, r.y + r.h - 4.f), GLFW_MOUSE_BUTTON_RIGHT, GLFW_RELEASE, 0);
			LOUPE_CHECK(shownId == -1);
			// With no licence, the click goes through the module to the rack, and the rack opens the module browser.
			APP->scene->browser->hide();
			loupeCloseMenus();
		} break;

		case 104: {
			// 12. The second module, at the 4x setting. The image must fit in the view.
			LOUPE_CHECK(!loupeMenuIsOpen());
			moduleFor(loupeId)->module->params[Loupe::FACTOR_PARAM].setValue(3.f);
		} break;

		case 106: {
			LOUPE_CHECK(factor == 4.f);
			LOUPE_CHECK(openOn(targetIds[1]));
			app::ModuleWidget* mw = moduleFor(targetIds[1]);
			const float fit = std::min((box.size.x - 2.f * LOUPE_VIEW_MARGIN) / mw->box.size.x,
				(box.size.y - 2.f * LOUPE_VIEW_MARGIN) / mw->box.size.y);
			LOUPE_CHECK(std::fabs(image.scale - std::min(4.f * rackZoom(mw), fit)) < 0.01f);
			LOUPE_CHECK(image.rect.x >= 0.f && image.rect.y >= 0.f
				&& image.rect.x + image.rect.w <= box.size.x + 0.5f && image.rect.y + image.rect.h <= box.size.y + 0.5f);
		} break;

		case 110: {
			LOUPE_CHECK(shownId == targetIds[1]);
			saveImage("2-" + moduleFor(targetIds[1])->model->slug);
			// 13. The user deletes the module in the image: the image closes, with no crash.
			moduleFor(targetIds[1])->removeAction();
		} break;

		case 112: {
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(APP->scene->rack->getModules().size() == moduleCount - 1);
			moduleFor(loupeId)->module->params[Loupe::FACTOR_PARAM].setValue(1.f);
			// 14. Rack zoom 50%: a 2x image is the module at 100%.
			APP->scene->rackScroll->setZoom(0.5f);
		} break;

		case 114: {
			LOUPE_CHECK(openOn(targetIds[0]));
			LOUPE_CHECK(std::fabs(image.scale - 1.f) < 0.01f);
		} break;

		case 118: {
			LOUPE_CHECK(shownId == targetIds[0]);
			saveImage("3-rack-zoom-50");
			click(image.rect.x + 10.f, image.rect.y + 10.f, GLFW_MOUSE_BUTTON_LEFT);
			APP->scene->rackScroll->setZoom(1.f);
			// 15. A bypassed Loupe switches the function off.
			APP->engine->bypassModule(moduleFor(loupeId)->module, true);
		} break;

		case 122: {
			LOUPE_CHECK(!active());
			app::ModuleWidget* mw = moduleFor(targetIds[0]);
			LoupeRect r = moduleRect(mw);
			hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
			LOUPE_CHECK(hoverId == -1);
			APP->engine->bypassModule(moduleFor(loupeId)->module, false);
		} break;

		case 126: {
			LOUPE_CHECK(active());
			// 16. The module browser has module pictures also. They must not get a button.
			LOUPE_CHECK(openOn(targetIds[0]));
			APP->scene->browser->show();
		} break;

		case 128: {
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(APP->scene->browser->isVisible());
			hover(box.size.x / 2.f, box.size.y / 2.f);
			LOUPE_CHECK(hoverId == -1);
			APP->scene->browser->hide();
		} break;

		case 132: {
			// 18. Menu setting "Right-click": only the right mouse button opens the image.
			Loupe* loupe = dynamic_cast<Loupe*>(moduleFor(loupeId)->module);
			LOUPE_CHECK(loupe && loupe->leftClick);
			if (loupe)
				loupe->leftClick = false;
		} break;

		case 136: {
			LOUPE_CHECK(openButton == GLFW_MOUSE_BUTTON_RIGHT);
			app::ModuleWidget* mw = moduleFor(targetIds[0]);
			LoupeRect r = moduleRect(mw);
			hover(r.x + r.w / 2.f, r.y + r.h / 2.f);
			LoupeButton b = button;
			hover(b.x, b.y);
			LOUPE_CHECK(hoverId == targetIds[0]);
			click(b.x, b.y, GLFW_MOUSE_BUTTON_LEFT);
			LOUPE_CHECK(shownId == -1);
			LOUPE_CHECK(openOn(targetIds[0]));
			LOUPE_CHECK(!loupeMenuIsOpen());
			LOUPE_CHECK(!APP->scene->browser->isVisible());
			click(image.rect.x + image.rect.w / 2.f, image.rect.y + image.rect.h / 2.f, GLFW_MOUSE_BUTTON_LEFT);
			LOUPE_CHECK(shownId == -1);
			// The setting goes into the patch file, and comes back from it.
			Loupe* loupe = dynamic_cast<Loupe*>(moduleFor(loupeId)->module);
			json_t* data = loupe->dataToJson();
			loupe->leftClick = true;
			loupe->dataFromJson(data);
			json_decref(data);
			LOUPE_CHECK(!loupe->leftClick);
			loupe->onReset();
			LOUPE_CHECK(loupe->leftClick);
			loupe->leftClick = false;
		} break;

		case 140: {
			// 17. The user deletes the Loupe while the image is open: Rack deletes the overlay, with no crash.
			LOUPE_CHECK(openOn(targetIds[0]));
			INFO("LOUPE SELFTEST DONE: %d failure(s)", loupeTestFailures);
			moduleFor(loupeId)->removeAction();
		} break;
	}
}
#endif
