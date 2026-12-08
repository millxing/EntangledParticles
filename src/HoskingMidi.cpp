#include "plugin.hpp"
#include "HoskingShared.hpp"
#include "EpUi.hpp"

#include <atomic>

// Hosking MIDI: expander for Hosking. Put it to the right of Hosking.
// It shows the notes of all four tracks on a piano roll. Each track has its own colour.
// Pitch goes from bottom to top. There are two views (right-click menu):
//
// - Steps (default): the horizontal axis is the step number. The pattern of each track
//   does not move. Each track has a playhead in its colour, and the playheads move at the
//   speed of their tracks.
// - Time: the horizontal axis is time in clocks. One white line shows the position.
//   The page is as long as the longest loop.
//
// Click a track number at the top right to hide or show that track on the roll.
// The track continues to play. Hold the mouse on a note to see its track, step, and pitch.
// The module has no jacks. It does not send MIDI data.

struct HoskingMidi : Module {
	enum ParamId {
		PARAMS_LEN
	};
	enum InputId {
		INPUTS_LEN
	};
	enum OutputId {
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	enum View {
		VIEW_STEPS,
		VIEW_TIME,
		VIEW_COUNT
	};

	// Set from the interface, saved with the patch.
	std::atomic<int> view{VIEW_STEPS};
	std::atomic<bool> hidden[hosking::TRACK_COUNT];

	HoskingMidi() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			hidden[t] = false;
	}

	void onReset() override {
		view = VIEW_STEPS;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			hidden[t] = false;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "view", json_integer(view));
		json_t* hiddenJ = json_array();
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			json_array_append_new(hiddenJ, json_boolean(hidden[t]));
		json_object_set_new(rootJ, "hidden", hiddenJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* value = json_object_get(rootJ, "view");
		if (value)
			view = hosking::clampValue((int) json_integer_value(value), 0, VIEW_COUNT - 1);
		json_t* hiddenJ = json_object_get(rootJ, "hidden");
		if (hiddenJ && json_is_array(hiddenJ)) {
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				json_t* item = json_array_get(hiddenJ, t);
				if (item)
					hidden[t] = json_is_true(item);
			}
		}
	}
};

struct HoskingMidiLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, nvgRGB(25, 25, 25));
		nvgFontSize(args.vg, 15);
		nvgText(args.vg, box.size.x / 2.f, 20, "hosking midi", nullptr);
	}
};

// Engine for the module browser, where there is no Hosking: four tracks that are
// variations of the default theme, some clocks after the start.
static const hosking::Engine& hoskingMidiPreviewEngine() {
	static hosking::Engine engine;
	static bool ready = false;
	if (!ready) {
		ready = true;
		for (int t = 1; t < hosking::TRACK_COUNT; ++t) {
			hosking::TrackSettings track = engine.tracks[0];
			track.variation = 0.35 + 0.2 * t;
			track.steps = t == 2 ? 12 : 16;
			track.tempo = t == 3 ? 1 : 2;
			track.transpose = t == 1 ? 2 : 0;
			engine.setTrack(t, track);
		}
		for (int i = 0; i < 6; ++i) {
			engine.clockPulse();
			engine.processTime(0.5);
		}
	}
	return engine;
}

struct HoskingMidiDisplay : Widget {
	HoskingMidi* module = nullptr;

	// Area for the notes, inside the display.
	static constexpr float LEFT = 24.f;    // space for the note names
	static constexpr float RIGHT = 6.f;
	static constexpr float TOP = 17.f;     // space for the track numbers
	static constexpr float BOTTOM = 6.f;
	// Track numbers at the top right. Click one to hide or show the track.
	static constexpr float NUMBER_SPACING = 16.f;
	static constexpr float NUMBER_Y = 9.f;

	// The notes of the last drawn frame, for the tooltip.
	struct NoteBox {
		math::Rect rect;
		int track;
		int step;
		int midiNote;
	};
	std::vector<NoteBox> noteBoxes;
	math::Vec hoverPos;
	bool hovering = false;
	ui::Tooltip* tooltip = nullptr;

	~HoskingMidiDisplay() {
		setTooltip("");
	}

	bool isHidden(int t) const {
		return module && module->hidden[t];
	}

	float numberRight(int t) const {
		return box.size.x - RIGHT - (hosking::TRACK_COUNT - 1 - t) * NUMBER_SPACING;
	}

	// Track number under a point, or -1.
	int numberAt(math::Vec pos) const {
		if (pos.y > TOP)
			return -1;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			float right = numberRight(t);
			if (pos.x >= right - NUMBER_SPACING + 3.f && pos.x <= right + 3.f)
				return t;
		}
		return -1;
	}

	const hosking::Engine* findEngine() const {
		if (!module)
			return &hoskingMidiPreviewEngine();
		HoskingHostBase* host = hoskingFindHost(module);
		return host ? &host->engine : nullptr;
	}

	void draw(const DrawArgs& args) override {
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 3);
		nvgFillColor(args.vg, nvgRGB(15, 19, 17));
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, nvgRGB(136, 136, 136));
		nvgStrokeWidth(args.vg, 0.8f);
		nvgStroke(args.vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawRoll(args);
		Widget::drawLayer(args, layer);
	}

	void drawRoll(const DrawArgs& args) {
		NVGcontext* vg = args.vg;
		noteBoxes.clear();
		std::shared_ptr<window::Font> font = hoskingFont();
		if (!font)
			return;
		const NVGcolor labelColor = nvgRGB(128, 136, 131);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);

		const hosking::Engine* engine = findEngine();
		if (!engine) {
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(vg, labelColor);
			nvgText(vg, box.size.x / 2.f, box.size.y / 2.f, "NO HOSKING", nullptr);
			return;
		}
		bool stepView = !module || module->view == HoskingMidi::VIEW_STEPS;

		// A track is on the roll if it is not hidden and it can play notes.
		bool shown[hosking::TRACK_COUNT];
		for (int t = 0; t < hosking::TRACK_COUNT; ++t)
			shown[t] = !isHidden(t) && engine->tracks[t].density > 0.0;

		// Track numbers. Grey = hidden. Dim = the track is silent (density 0).
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (isHidden(t))
				nvgFillColor(vg, nvgRGB(84, 88, 86));
			else
				nvgFillColor(vg, hoskingShade(hoskingTrackColor(t), engine->tracks[t].density > 0.0 && !engine->muted[t] ? 1.f : 0.45f));
			nvgText(vg, numberRight(t), NUMBER_Y, string::f("%d", t + 1).c_str(), nullptr);
		}

		// Pitch range: all the notes of the loops of the tracks on the roll.
		int low = 127;
		int high = 0;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (!shown[t])
				continue;
			const hosking::TrackSettings& track = engine->tracks[t];
			for (int i = 0; i < track.steps; ++i) {
				const hosking::Step& step = engine->sequences[t][i];
				if (!step.gate)
					continue;
				int midi = hosking::midiNoteForDegree(engine->global, step.degree + track.transpose);
				low = std::min(low, midi);
				high = std::max(high, midi);
			}
		}
		if (low > high) {
			low = 48 + engine->global.root;
			high = low + 12;
		}
		low -= 1;
		high += 1;
		// Show a minimum of one octave.
		while (high - low < 12) {
			high++;
			if (high - low < 12)
				low--;
		}

		float x0 = LEFT;
		float y0 = TOP;
		float width = box.size.x - LEFT - RIGHT;
		float height = box.size.y - TOP - BOTTOM;
		int rows = high - low + 1;
		float rowHeight = height / rows;
		float noteHeight = math::clamp(rowHeight - 4.f, 2.f, 7.f);

		// Line and name for each root note.
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		for (int midi = low; midi <= high; ++midi) {
			if (hosking::positiveModulo(midi - engine->global.root, 12) != 0)
				continue;
			float y = y0 + (high - midi + 0.5f) * rowHeight;
			nvgBeginPath(vg);
			nvgMoveTo(vg, x0, y);
			nvgLineTo(vg, x0 + width, y);
			nvgStrokeColor(vg, nvgRGBA(128, 136, 131, 70));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
			nvgFillColor(vg, labelColor);
			nvgText(vg, x0 - 4.f, y, hosking::Engine::noteName(midi).c_str(), nullptr);
		}

		// Length of the horizontal axis.
		// Steps view: the largest number of steps of the tracks on the roll.
		// Time view: the longest loop of the tracks on the roll, in clocks.
		int units = 0;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			if (!shown[t])
				continue;
			int length = stepView ? engine->tracks[t].steps : (int) std::ceil(engine->loopClocks(t));
			units = std::max(units, length);
		}
		if (units <= 0)
			units = 16;

		// Vertical lines: one for each step or clock, and a brighter line at each fourth.
		// With a long axis, only some of the lines show.
		int minorEvery = units <= 32 ? 1 : 0;
		int majorEvery = units <= 128 ? 4 : 16;
		for (int c = 0; c <= units; ++c) {
			bool major = c % majorEvery == 0;
			if (!major && !minorEvery)
				continue;
			float x = x0 + width * c / units;
			nvgBeginPath(vg);
			nvgMoveTo(vg, x, y0);
			nvgLineTo(vg, x, y0 + height);
			nvgStrokeColor(vg, nvgRGBA(128, 136, 131, major ? 80 : 30));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
		}

		// Draws one note and keeps its position for the tooltip.
		// Each track is 1 pixel lower than the track before, so tracks that have the
		// same note at the same place are all visible.
		auto drawNote = [&](int t, int step, int midi, double start, double length, bool playing) {
			if (midi < low || midi > high)
				return;
			const HoskingColor& color = hoskingTrackColor(t);
			float x = x0 + width * (float) (start / units);
			float w = std::max(1.5f, width * (float) (length / units) - 0.5f);
			float y = y0 + (high - midi) * rowHeight + (rowHeight - noteHeight) / 2.f + (t - 1.5f);
			nvgBeginPath(vg);
			nvgRoundedRect(vg, x, y, w, noteHeight, 0.8f);
			// The notes of a track that is muted on Hosking are dim.
			if (engine->muted[t])
				nvgFillColor(vg, hoskingShade(color, 0.32f));
			else if (playing)
				nvgFillColor(vg, nvgRGB((color.r + 255) / 2, (color.g + 255) / 2, (color.b + 255) / 2));
			else
				nvgFillColor(vg, hoskingShade(color, 0.85f));
			nvgFill(vg);
			NoteBox noteBox;
			noteBox.rect = math::Rect(x, y, w, noteHeight);
			noteBox.track = t;
			noteBox.step = step;
			noteBox.midiNote = midi;
			noteBoxes.push_back(noteBox);
		};

		if (stepView) {
			for (int t = hosking::TRACK_COUNT - 1; t >= 0; --t) {
				if (!shown[t])
					continue;
				const hosking::TrackSettings& track = engine->tracks[t];
				const HoskingColor& color = hoskingTrackColor(t);
				// Mark the end of a loop that is shorter than the axis.
				if (track.steps < units) {
					float x = x0 + width * track.steps / units;
					nvgBeginPath(vg);
					nvgMoveTo(vg, x, y0);
					nvgLineTo(vg, x, y0 + height);
					nvgStrokeColor(vg, hoskingShade(color, 0.6f, 150));
					nvgStrokeWidth(vg, 0.8f);
					nvgStroke(vg);
				}
				int playingStep = engine->outputs[t].gate ? engine->sequenceIndex(t) : -1;
				for (int i = 0; i < track.steps; ++i) {
					const hosking::Step& step = engine->sequences[t][i];
					if (!step.gate)
						continue;
					int midi = hosking::midiNoteForDegree(engine->global, step.degree + track.transpose);
					drawNote(t, i, midi, (double) i, hosking::GATE_FRACTION, i == playingStep);
				}
			}
			// One playhead for each track, in the colour of the track. Each is 1 pixel to the
			// right of the one before, so playheads at the same place are all visible.
			for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
				if (!shown[t])
					continue;
				double position = engine->playheadSteps(t);
				if (position < 0.0)
					continue;
				float x = x0 + width * (float) (position / units) + (t - 1.5f);
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, y0);
				nvgLineTo(vg, x, y0 + height);
				nvgStrokeColor(vg, hoskingShade(hoskingTrackColor(t), engine->muted[t] ? 0.4f : 1.f, 215));
				nvgStrokeWidth(vg, 1.f);
				nvgStroke(vg);
			}
		}
		else {
			// Page that contains the clock that plays now.
			uint64_t clockCount = engine->clockCount();
			bool running = clockCount > 0;
			uint64_t lastClock = running ? clockCount - 1 : 0;
			uint64_t pageStart = lastClock / (uint64_t) units * (uint64_t) units;
			double position = running ? (double) (lastClock - pageStart) + engine->clockPhase() : -1.0;
			for (int t = hosking::TRACK_COUNT - 1; t >= 0; --t) {
				if (!shown[t])
					continue;
				engine->forEachNote(t, pageStart, units, [&](const hosking::RollNote& note) {
					bool playing = running && position >= note.start && position < note.start + note.length;
					drawNote(t, note.step, note.midiNote, note.start, note.length, playing);
				});
			}
			if (running) {
				float x = x0 + width * (float) (position / units);
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, y0);
				nvgLineTo(vg, x, y0 + height);
				nvgStrokeColor(vg, nvgRGBA(240, 240, 240, 190));
				nvgStrokeWidth(vg, 1.f);
				nvgStroke(vg);
			}
		}
	}

	// Text for the notes under a point: one line for each note.
	std::string noteTextAt(math::Vec pos) const {
		std::string text;
		for (int t = 0; t < hosking::TRACK_COUNT; ++t) {
			for (const NoteBox& noteBox : noteBoxes) {
				if (noteBox.track != t || !noteBox.rect.grow(math::Vec(2.f, 2.f)).contains(pos))
					continue;
				std::string line = string::f("Track %d, step %d, %s", t + 1, noteBox.step + 1, hosking::Engine::noteName(noteBox.midiNote).c_str());
				// In the time view a note shows again on each pass of the loop. One line is sufficient.
				if (text.find(line) != std::string::npos)
					continue;
				if (!text.empty())
					text += "\n";
				text += line;
			}
		}
		return text;
	}

	void setTooltip(const std::string& text) {
		if (text.empty()) {
			if (tooltip) {
				if (tooltip->parent)
					tooltip->parent->removeChild(tooltip);
				delete tooltip;
				tooltip = nullptr;
			}
			return;
		}
		if (!tooltip) {
			tooltip = new ui::Tooltip;
			APP->scene->addChild(tooltip);
		}
		tooltip->text = text;
	}

	void step() override {
		Widget::step();
		std::string text;
		if (hovering && settings::tooltips) {
			int number = numberAt(hoverPos);
			if (number >= 0 && module)
				text = string::f(isHidden(number) ? "Show track %d" : "Hide track %d", number + 1);
			else
				text = noteTextAt(hoverPos);
		}
		setTooltip(text);
	}

	void onHover(const HoverEvent& e) override {
		hoverPos = e.pos;
		hovering = true;
		e.consume(this);
	}

	void onLeave(const LeaveEvent& e) override {
		hovering = false;
		setTooltip("");
		Widget::onLeave(e);
	}

	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			int number = numberAt(e.pos);
			if (number >= 0) {
				module->hidden[number] = !module->hidden[number];
				e.consume(this);
				return;
			}
		}
		Widget::onButton(e);
	}
};

constexpr float HoskingMidiDisplay::LEFT;
constexpr float HoskingMidiDisplay::RIGHT;
constexpr float HoskingMidiDisplay::TOP;
constexpr float HoskingMidiDisplay::BOTTOM;
constexpr float HoskingMidiDisplay::NUMBER_SPACING;
constexpr float HoskingMidiDisplay::NUMBER_Y;

struct HoskingMidiWidget : ModuleWidget {
	HoskingMidiWidget(HoskingMidi* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/HoskingMidi.svg")));

		HoskingMidiLabels* labels = new HoskingMidiLabels;
		labels->box.size = box.size;
		addChild(labels);

		HoskingMidiDisplay* display = new HoskingMidiDisplay;
		display->module = module;
		display->box.pos = Vec(8, 34);
		display->box.size = Vec(box.size.x - 16, 328);  // ends at y = 362, above the screws
		addChild(display);

		epAddScrews(this);
	}

	void appendContextMenu(Menu* menu) override {
		HoskingMidi* m = dynamic_cast<HoskingMidi*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("View", {"Steps (a playhead for each track)", "Time (one playhead)"},
			[=]() { return (size_t) m->view.load(); },
			[=](size_t index) { m->view = (int) index; }));
	}
};

Model* modelHoskingMidi = createModel<HoskingMidi, HoskingMidiWidget>("HoskingMidi");
