#include "EpUi.hpp"
#include "SpoolLoader.hpp"
#include <osdialog.h>

struct Spool : EpDisplayModule {
	enum ParamId { SOURCE, SAMPLE, TUNE, START, END, LEVEL, MODE, REVERSE, PARAMS_LEN };
	enum InputId { PITCH_IN, START_IN, END_IN, LEVEL_IN, TRIG_IN, STOP_IN, INPUTS_LEN };
	enum OutputId { EOC_OUT, LEFT_OUT, RIGHT_OUT, OUTPUTS_LEN };
	enum Mode { ONCE, LOOP, GATE };
	enum Action { PREVIOUS, NEXT, RANDOM, PLAY, STOP, REFRESH };
	static constexpr int MAX_INDEX = 16777215; // consecutive integers representable by Rack's float

	// Paths and display strings live on the UI thread. Store the selection in
	// module data instead of storing a session-specific path ID in the patch.
	struct FileQuantity : ParamQuantity {
		std::string getDisplayValueString() override;
		void setDisplayValueString(std::string text) override;
		json_t* toJson() override { return nullptr; }
		void fromJson(json_t*) override {}
	};
	spool::Loader loader;
	spool::Selection selection;
	std::shared_ptr<const spool::Bank> bank;
	std::shared_ptr<const spool::Result> result;
	uint64_t waiting = 0;
	int lastIndex = 1;
	bool recursive = true;
	// The Bridge restores parameter values on Undo. Keep the requested file or
	// number with its source ID. Completing a disk read must not edit the patch.
	std::vector<spool::Selection> sources{1};
	int sourceId = 0;

	// Keep the theme, colour and De-click parameter IDs stable for RackMCP.
	enum { DEFAULT_DECLICK = 2, DEFAULT_SLEW = 3, MAX_TIME = 4 };
	std::atomic<int> declick{DEFAULT_DECLICK};
	std::atomic<int> levelSlew{DEFAULT_SLEW};
	static Labels timeLabels() { return {"Off", "1 ms", "3 ms", "5 ms", "10 ms"}; }
	void commonMenuSettings() override {
		EpDisplayModule::commonMenuSettings();
		menuChoice("De-click", declick, timeLabels());
		menuChoice("Level CV slew", levelSlew, timeLabels());
	}

	static float smooth(float x) { return x * x * (3.f - 2.f * x); }

	struct Voice {
		double position = 0;
		bool active = false;
		dsp::SchmittTrigger trigger, stop;
		dsp::PulseGenerator end;
		double levelCV = -1.; // Uninitialized until the first frame of this voice.
		bool wrapped = false;
		bool single = false; // Started by PLAY in GATE mode: play one time.
		float lastL = 0, lastR = 0, fromL = 0, fromR = 0;
		float remaining = 0, increment = 0;

		// Interpolate from the last output on a cut. A second cut starts
		// from the current mix so overlapping fades cannot build up gain.
		void transition(float& l, float& r, bool cut, float frames) {
			if (frames < 1.f) remaining = 0;
			else if (cut) {
				fromL = lastL;
				fromR = lastR;
				remaining = 1.f;
				increment = 1.f / frames;
			}
			if (remaining > 0.f) {
				float weight = smooth(remaining);
				l += (fromL - l) * weight;
				r += (fromR - r) * weight;
				remaining -= increment;
			}
			lastL = l;
			lastR = r;
		}
	};
	Voice voices[PORT_MAX_CHANNELS];
	uint64_t generation = 0;
	int channels = 0;
	std::atomic<int> transport{0};
	std::atomic<float> cursor{-1.f};
	std::atomic<float> used[4];
	std::atomic<bool> patched[4];

	Spool() {
		menuEdit("Previous sample", {"Previous"}, [this](int) { move(-1); });
		menuEdit("Next sample", {"Next"}, [this](int) { move(1); });
		menuEdit("Random sample", {"Random"}, [this](int) { move(0); });
		menuCommand("Play sample", {"Play"}, [this](ModuleWidget*, int) { transport = 1; });
		menuCommand("Stop playback", {"Stop"}, [this](ModuleWidget*, int) { transport = -1; });
		menuCommand("Rescan folder", {"Rescan"}, [this](ModuleWidget*, int) { request(true); });
		menuToggle("Include subfolders", recursive);
		configWithMenus(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, 0);
		auto* path = configParam<FileQuantity>(SOURCE, 0, MAX_INDEX, 0, "Folder or sample file path");
		path->description = "Use display text for an absolute path of a folder or of a WAV or AIFF file. Drop a folder or a file on the panel.";
		auto* file = configParam<FileQuantity>(SAMPLE, 1, MAX_INDEX, 1, "Sample number or name");
		file->description = "Use a 1-based number or send a relative filename as display text.";
		for (auto* q : {path, file}) {
			q->snapEnabled = true;
			q->randomizeEnabled = false;
			q->resetEnabled = false;
		}
		configParam(TUNE, -24, 24, 0, "Tune", " semitones");
		configParam(START, 0, 1, 0, "Start", "%", 0, 100);
		configParam(END, 0, 1, 1, "End", "%", 0, 100);
		configParam(LEVEL, 0, 1, 1, "Level", "%", 0, 100);
		configSwitch(MODE, 0, 2, ONCE, "Playback", {"One shot", "Loop", "Loop while gate is high"});
		configSwitch(REVERSE, 0, 1, 0, "Direction", {"Forward", "Reverse"});
		for (int id = START; id < PARAMS_LEN; ++id) paramQuantities[id]->randomizeEnabled = false;
		configInput(PITCH_IN, "Pitch (1 V/oct)");
		configInput(START_IN, "Start offset (10 V = full length)");
		configInput(END_IN, "End offset (10 V = full length)");
		configInput(LEVEL_IN, "Level (0 to 10 V)")->description =
			"Connect a velocity sequencer here. Set the full-range rise and fall time in Level CV slew.";
		configInput(TRIG_IN, "Trigger or gate (polyphonic)");
		configInput(STOP_IN, "Stop trigger");
		configOutput(EOC_OUT, "End of sample or loop (1 ms)");
		configOutput(LEFT_OUT, "Left or mono mix");
		configOutput(RIGHT_OUT, "Right");
		for (int i = 0; i < 4; ++i) { used[i] = 0; patched[i] = false; }
	}

	void request(bool scan = false) {
		selection.recursive = recursive;
		sources[sourceId] = selection;
		if (scan) bank.reset();
		result.reset();
		lastIndex = selection.number;
		params[SAMPLE].setValue(lastIndex);
		if (selection.folder.empty() && !loader.requested()) return;
		waiting = loader.load(selection, bank);
	}

	void openSource(std::string path) {
		while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) path.pop_back();
		selection = spool::Selection();
		if (spool::sampleExtension(system::getExtension(path))) {
			selection.folder = system::getDirectory(path);
			selection.file = system::getFilename(path);
		}
		else selection.folder = path;
		auto it = std::find_if(sources.begin(), sources.end(), [&](const spool::Selection& s) {
			return s.folder == selection.folder && s.file == selection.file && s.number == 1;
		});
		sourceId = int(it - sources.begin());
		if (it == sources.end()) sources.push_back(selection);
		params[SOURCE].setValue(sourceId);
		request(true);
	}

	void choose(int number) {
		selection.file.clear();
		selection.matchBasename = false;
		selection.number = number;
		if (bank && number >= 1 && size_t(number) <= bank->size())
			selection.file = (*bank)[number - 1];
		request();
	}

	void move(int delta) {
		if (!bank || bank->empty()) return;
		int count = int(bank->size());
		int i = math::clamp(selection.number - 1, 0, count - 1);
		if (!delta && count > 1) delta = 1 + int(random::u32() % (count - 1));
		choose(1 + (i + delta + count) % count);
	}

	// The Bridge can write raw values without going through ParamQuantity.
	void updateSelection() {
		int src = int(std::round(math::clamp(params[SOURCE].getValue(), 0.f, float(MAX_INDEX))));
		if (src != sourceId) {
			if (size_t(src) < sources.size()) {
				sourceId = src;
				selection = sources[src];
				request(true);
			}
			else params[SOURCE].setValue(sourceId);
		}
		if (selection.recursive != recursive) request(true);
		int number = int(std::round(math::clamp(params[SAMPLE].getValue(), 1.f, float(MAX_INDEX))));
		if (number != lastIndex) choose(number);
		if (!waiting) return;
		auto loaded = loader.poll(waiting);
		if (!loaded) return;
		waiting = 0;
		result = loaded;
		bank = loaded->bank;
		selection = loaded->selection;
		lastIndex = selection.number;
		params[SAMPLE].setValue(lastIndex);
	}

	using EpDisplayModule::onReset;
	void onReset() override {
		EpDisplayModule::onReset();
		recursive = true;
		declick = DEFAULT_DECLICK;
		levelSlew = DEFAULT_SLEW;
		transport = -1;
		openSource("");
	}
	json_t* dataToJson() override {
		updateSelection();
		auto* j = EpDisplayModule::dataToJson();
		const auto& saved = sources[sourceId];
		json_object_set_new(j, "folder", json_string(saved.folder.c_str()));
		json_object_set_new(j, "file", json_string(saved.file.c_str()));
		if (saved.matchBasename) json_object_set_new(j, "matchBasename", json_true());
		json_object_set_new(j, "number", json_integer(saved.number));
		json_object_set_new(j, "recursive", json_boolean(recursive));
		json_object_set_new(j, "declick", json_integer(declick.load()));
		json_object_set_new(j, "levelSlew", json_integer(levelSlew.load()));
		return j;
	}
	void dataFromJson(json_t* j) override {
		EpDisplayModule::dataFromJson(j);
		const char* folder = json_string_value(json_object_get(j, "folder"));
		const char* file = json_string_value(json_object_get(j, "file"));
		auto* fade = json_object_get(j, "declick");
		declick = json_is_integer(fade) ? math::clamp(int(json_integer_value(fade)), 0, int(MAX_TIME)) : DEFAULT_DECLICK;
		auto* slew = json_object_get(j, "levelSlew");
		levelSlew = json_is_integer(slew) ? math::clamp(int(json_integer_value(slew)), 0, int(MAX_TIME)) : DEFAULT_SLEW;
		recursive = !json_is_false(json_object_get(j, "recursive"));
		selection.folder = folder ? folder : "";
		selection.file = file ? file : "";
		selection.matchBasename = json_is_true(json_object_get(j, "matchBasename"));
		selection.number = math::clamp(int(json_integer_value(json_object_get(j, "number"))), 1, MAX_INDEX);
		sources.assign(1, spool::Selection());
		if (!selection.folder.empty()) sources.push_back(selection);
		sourceId = int(sources.size()) - 1;
		params[SOURCE].setValue(sourceId);
		transport = 0;
		request(true);
	}

	void process(const ProcessArgs& args) override;
};

// RackMCP limits parameter display text to 256 characters. Preserve the full
// UTF-8 path in module data and keep the filename visible in the parameter.
static std::string spoolDisplay(const std::string& path) {
	if (path.size() <= 230) return path;
	size_t i = path.size() - 227;
	while (i < path.size() && (path[i] & 0xc0) == 0x80) ++i;
	return "..." + path.substr(i);
}

std::string Spool::FileQuantity::getDisplayValueString() {
	auto* m = static_cast<Spool*>(module);
	if (paramId == SOURCE) return m->selection.folder.empty() ? "No folder" : spoolDisplay(m->selection.folder);
	if (m->waiting) return "Loading";
	if (!m->result) return "No sample";
	if (!m->result->error.empty()) return spoolDisplay(m->result->error);
	return string::f("%d/%d ", m->selection.number, int(m->bank->size())) + spoolDisplay(m->selection.file);
}

void Spool::FileQuantity::setDisplayValueString(std::string text) {
	auto* m = static_cast<Spool*>(module);
	if (paramId == SOURCE) m->openSource(text);
	else if (!text.empty()) {
		if (m->bank) {
			auto pos = std::lower_bound(m->bank->begin(), m->bank->end(), text);
			if (pos != m->bank->end() && *pos == text) {
				m->choose(int(pos - m->bank->begin()) + 1);
				return;
			}
		}
		m->selection.file = text;
		m->selection.matchBasename = text.find('/') == std::string::npos;
		m->request();
	}
}

// Hermite interpolation with endpoints clamped to the trimmed region.
static float spoolRead(const spool::Clip& clip, double position, int start, int end, int ch) {
	int i = int(position);
	float f = float(position - i);
	auto at = [&](int n) { return clip.samples[math::clamp(n, start, end - 1) * clip.channels + ch]; };
	float a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
	return b + 0.5f * f * (c - a + f * (2*a - 5*b + 4*c - d + f * (3*(b-c) + d-a)));
}

void Spool::process(const ProcessArgs& args) {
	const auto& clip = loader.audio();
	const uint64_t wanted = loader.requested();
	const bool changed = generation != wanted;
	generation = wanted;
	bool ready = clip.generation == wanted && clip.frames > 0;
	int command = 0;
	if (transport.load(std::memory_order_relaxed) && (clip.generation == wanted || transport < 0))
		command = transport.exchange(0);
	int n = std::max(1, std::max(inputs[TRIG_IN].getChannels(), inputs[PITCH_IN].getChannels()));
	for (auto& output : outputs) output.setChannels(n);
	int mode = int(std::round(params[MODE].getValue()));
	bool reverse = params[REVERSE].getValue() > 0.5f;
	bool stereo = outputs[RIGHT_OUT].isConnected();
	static const float seconds[] = {0.f, .001f, .003f, .005f, .010f};
	float fadeFrames = seconds[declick.load(std::memory_order_relaxed)] * args.sampleRate;
	float slewSeconds = seconds[levelSlew.load(std::memory_order_relaxed)];
	double maxChange = slewSeconds > 0.f ? args.sampleTime / slewSeconds : 1.;
	bool oneShot = mode == ONCE || (mode == GATE && !inputs[TRIG_IN].isConnected());
	float head = -1.f;
	for (int c = 0; c < n; ++c) {
		auto& v = voices[c];
		if (c >= channels) v = Voice();
		// Track velocity even between notes. Slew is the time for a full
		// 0-10 V change, with the same linear rate in either direction.
		double target = math::clamp(inputs[LEVEL_IN].getNormalPolyVoltage(10.f, c) * .1f, 0.f, 1.f);
		if (v.levelCV < 0.) v.levelCV = target;
		else v.levelCV += std::max(-maxChange, std::min(maxChange, target - v.levelCV));
		bool cut = v.wrapped;
		v.wrapped = false;
		if (changed) {
			cut = v.active || v.remaining > 0;
			v.active = false;
			v.end.reset();
		}
		float transitionFrames = fadeFrames;
		bool trigger = v.trigger.process(inputs[TRIG_IN].getPolyVoltage(c), 0.1f, 1.f);
		bool stop = v.stop.process(inputs[STOP_IN].getPolyVoltage(c), 0.1f, 1.f);
		float left = 0, right = 0;
		if (ready && (v.active || trigger || command == 1 || !c)) {
			float tune = math::clamp(params[TUNE].getValue() + 12.f * inputs[PITCH_IN].getPolyVoltage(c), -96.f, 96.f);
			float a = math::clamp(params[START].getValue() + inputs[START_IN].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			float b = math::clamp(params[END].getValue() + inputs[END_IN].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			float gain = params[LEVEL].getValue();
			if (!c && (args.frame & 63) == 0) {
				used[0] = math::clamp((tune + 24.f) / 48.f, 0.f, 1.f);
				used[1] = a; used[2] = b; used[3] = gain * v.levelCV;
				for (int i = 0; i < 4; ++i) patched[i] = inputs[i].isConnected();
			}
			int start = std::min(clip.frames - 1, int(std::min(a, b) * clip.frames));
			int end = math::clamp(int(std::max(a, b) * clip.frames), start + 1, clip.frames);
			if (trigger || command == 1) {
				cut |= v.active || v.remaining > 0;
				v.active = true;
				v.single = mode == GATE && !trigger;
				v.position = reverse ? end - 1 : start;
				v.end.reset();
			}
			const bool once = oneShot || (v.single && mode == GATE);
			if (v.active && (stop || command < 0 || (mode == GATE && !once && !v.trigger.isHigh()))) {
				cut = true;
				v.active = false;
			}
			if (v.active) {
				// The final frame occupies a full source sample in either direction.
				// Keep the fractional position for timing, clamp only the read head.
				if (v.position <= start - 1 || v.position >= end) {
					cut = true;
					v.position = reverse ? end - 1 : start;
				}
				double pos = std::max(double(start), std::min(v.position, double(end - 1)));
				double step = double(clip.rate) / args.sampleRate * std::exp2(tune / 12.f);
				// Limit fades to the last quarter of a short hit. Work in output
				// frames so pitch, reverse and sample-rate conversion keep the same timing.
				if (fadeFrames > 0 && (once || cut)) {
					double width = std::min(step * fadeFrames, (end - start) * .25);
					if (cut) transitionFrames = float(width / step);
					if (once) {
						double distance = reverse ? v.position - (start - 1) : end - v.position;
						if (distance < width + step && end - start > step)
							gain *= smooth(float(std::max(0., distance - step) / width));
					}
				}
				left = spoolRead(clip, pos, start, end, 0) * gain * 5.f;
				right = clip.channels == 2 ? spoolRead(clip, pos, start, end, 1) * gain * 5.f : left;
				if (head < 0.f) head = float(pos / clip.frames);
				v.position += reverse ? -step : step;
				if (reverse ? v.position <= start - 1 : v.position >= end) {
					v.end.trigger();
					if (once) v.active = false;
					else {
						v.wrapped = true;
						double length = end - start;
						v.position = reverse ? end - 1 - std::fmod(end - 1 - v.position, length)
							: start + std::fmod(v.position - start, length);
					}
				}
			}
		}
		v.transition(left, right, cut, transitionFrames);
		// Apply velocity after the playback transition, just like a downstream
		// VCA. A quiet step must attenuate the previous hit's tail too.
		left *= v.levelCV;
		right *= v.levelCV;
		outputs[LEFT_OUT].setVoltage(stereo ? left : (left + right) * 0.5f, c);
		outputs[RIGHT_OUT].setVoltage(right, c);
		outputs[EOC_OUT].setVoltage(v.end.process(args.sampleTime) ? 10.f : 0.f, c);
	}
	channels = n;
	if ((args.frame & 31) == 0) cursor = head;
}

// Panel ---------------------------------------------------------------------
namespace {
const float columns[] = {25.5f, 68.5f, 111.5f, 154.5f};
const float ports[] = {20, 55, 90, 125, 160};
const char* const modes[] = {"ONCE", "LOOP", "GATE"};
const char* const directions[] = {"FWD", "REV"};

struct SpoolArtwork : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override {
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		epDrawOutputPlate(vg, colors.outputPlate, ports[2], ports[4], 323);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, colors.label);
		nvgFontSize(vg, 13);
		nvgText(vg, 90, 27, "spool", nullptr);
		nvgFontSize(vg, 10);
		const char* knobs[] = {"TUNE", "START", "END", "LEVEL"};
		const char* cv[] = {"V/OCT", "START", "END", "LEVEL"};
		const char* jacks[] = {"TRIG", "STOP", "EOC", "L/M", "R"};
		for (int i = 0; i < 4; ++i) {
			nvgText(vg, columns[i], 180, knobs[i], nullptr);
			nvgText(vg, columns[i], 232, cv[i], nullptr);
		}
		for (int i = 0; i < 5; ++i)
			nvgText(vg, ports[i], 323, jacks[i], nullptr);
	}
};

struct SpoolKnob : EpColorKnob {
	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		auto* m = static_cast<Spool*>(module);
		int i = paramId - Spool::TUNE;
		if (m && m->patched[i]) {
			auto* q = getParamQuantity();
			epDrawKnobModulation(args.vg, this, (q->getValue() - q->minValue) / q->getRange(), m->used[i], 2.f);
		}
	}
};

// The same undo action covers browsing by file, folder, drop, or sample list.
static void loadPath(Spool* m, const std::string& path, int number = 0) {
	auto* change = new history::ModuleChange;
	change->name = "select Spool sample";
	change->moduleId = m->id;
	change->oldModuleJ = m->toJson();
	if (number > 0) m->choose(number);
	else m->openSource(path);
	change->newModuleJ = m->toJson();
	APP->history->push(change);
}

static void browse(Spool* m, bool folder) {
	std::string dir = m->selection.folder;
	osdialog_filters* filter = folder ? nullptr : osdialog_filters_parse("WAV or AIFF:wav,WAV,aif,AIF,aiff,AIFF,aifc,AIFC");
	char* path = osdialog_file(folder ? OSDIALOG_OPEN_DIR : OSDIALOG_OPEN,
		dir.empty() ? nullptr : dir.c_str(), nullptr, filter);
	if (filter) osdialog_filters_free(filter);
	if (!path) return;
	loadPath(m, path);
	std::free(path);
}

// Limit each submenu to 20 entries even with very large libraries.
static void fileMenu(Menu* menu, Spool* m, std::shared_ptr<const spool::Bank> bank, int first, int end) {
	int block = 1;
	while ((end - first + block - 1) / block > 20) block *= 20;
	for (int i = first; i < end; i += block) {
		if (block == 1) {
			menu->addChild(createCheckMenuItem(string::f("%d  ", i + 1) + (*bank)[i], "",
				[=]() { return m->selection.file == (*bank)[i]; },
				[=]() { if (bank == m->bank) loadPath(m, "", i + 1); }));
		}
		else {
			int limit = std::min(i + block, end);
			auto label = string::f("%d–%d  ", i + 1, limit) + string::ellipsize((*bank)[i], 30);
			menu->addChild(createSubmenuItem(label, "", [=](Menu* sub) { fileMenu(sub, m, bank, i, limit); }));
		}
	}
}

struct SpoolScreen : OpaqueWidget {
	Spool* m = nullptr;
	void onButton(const ButtonEvent& e) override {
		if (!m || e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		e.consume(this);
		if (e.action != GLFW_PRESS) return;
		if (e.pos.y < 19 || !m->bank || m->bank->empty()) browse(m, true);
		else fileMenu(createMenu(), m, m->bank, 0, int(m->bank->size()));
	}
	void draw(const DrawArgs& args) override { epDrawLcdBody(args.vg, box.size, m); }
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		const auto& ink = epDisplayInk(m);
		float w = box.size.x;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		auto text = [&](float x, float y, float size, NVGcolor color, const std::string& label) {
			nvgFontSize(vg, size);
			nvgFillColor(vg, color);
			nvgText(vg, x, y, label.c_str(), nullptr);
		};
		auto rect = [&](float x, float y, float width, float height, NVGcolor color) {
			nvgBeginPath(vg);
			nvgRect(vg, x, y, width, height);
			nvgFillColor(vg, color);
			nvgFill(vg);
		};
		nvgSave(vg);
		nvgIntersectScissor(vg, 3, 2, w - 6, box.size.y - 4);
		auto r = m ? m->result : nullptr;
		bool empty = !m || m->selection.folder.empty();
		std::string folder = empty ? "SAMPLE FOLDER" : system::getFilename(m->selection.folder);
		text(6, 10, 10, ink.dim, string::ellipsizePrefix(folder, 25));
		nvgBeginPath(vg);
		nvgMoveTo(vg, w - 14, 8);
		nvgLineTo(vg, w - 7, 8);
		nvgLineTo(vg, w - 10.5f, 12);
		nvgFillColor(vg, ink.dim);
		nvgFill(vg);
		rect(5, 18, w - 10, 0.7f, ink.shade(0.34f));
		if (empty || !r || !r->error.empty()) {
			std::string message = empty ? "Drop a file or folder" : r ? r->error : "Loading...";
			text(7, 34, 11, ink.bright, string::ellipsize(message, 24));
			// An empty display shows a dotted baseline until a sample is ready.
			for (int i = 7; i < w - 6; i += 4) rect(i, 58, 2, 1, ink.shade(0.5f));
			text(7, 85, 10, ink.dim, empty ? "OPEN TO BROWSE" : string::ellipsizePrefix(m->selection.file, 26));
		}
		else {
			text(6, 29, 11, ink.bright, string::ellipsizePrefix(system::getFilename(r->selection.file), 24));
			float first = m->params[Spool::START].getValue(), last = m->params[Spool::END].getValue();
			if (first > last) std::swap(first, last);
			float span = w - 12.f;
			float peak = std::max(0.001f, *std::max_element(r->peaks.begin(), r->peaks.end()));
			for (int x = 0; x < int(span); ++x) {
				int i = int(x * r->peaks.size() / span);
				int j = int((x + 1) * r->peaks.size() / span);
				float h = std::max(0.5f, 18.f * *std::max_element(r->peaks.begin() + i, r->peaks.begin() + j) / peak);
				rect(6 + x, 58 - h, 1, h * 2, x >= first * span && x <= last * span ? ink.bright : ink.shade(0.3f));
			}
			for (float v : {first, last}) rect(6 + span * v, 38, 1, 40, ink.dim);
			float pos = m->cursor;
			if (pos >= 0) rect(6 + span * pos, 38, 1.5f, 40, nvgRGB(255, 255, 255));
			text(6, 88, 10, ink.dim, string::f("%d/%d", r->selection.number, int(r->bank->size())));
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			text(w - 6, 88, 10, ink.dim, string::f("%.2fs %s", r->seconds, r->channels == 2 ? "ST" : "MO"));
		}
		nvgRestore(vg);
	}
};

struct SpoolButton : OpaqueWidget {
	Spool* m = nullptr;
	int action = -1;
	const char* text = nullptr;
	void onButton(const ButtonEvent& e) override {
		if (!m || e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		e.consume(this);
		if (e.action != GLFW_PRESS) return;
		if (action == -1) browse(m, true);
		else m->params[m->firstMenu + action].setValue(1);
	}
	void draw(const DrawArgs& args) override { epDrawLcdBody(args.vg, box.size, m); }
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		const auto& ink = epDisplayInk(m);
		bool active = action == Spool::PLAY && m && m->cursor >= 0;
		if (active) epDrawPlate(vg, ink.bright, 1, 1, box.size.x - 2, box.size.y - 2);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 10);
		nvgFillColor(vg, active ? EP_LCD_BACK : ink.bright);
		nvgText(vg, box.size.x / 2, box.size.y / 2, text, nullptr);
	}
};

struct SpoolWidget : EpModuleWidget {
	SpoolWidget(Spool* m) {
		setModule(m);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Spool.svg")));
		auto art = new SpoolArtwork;
		art->box.size = box.size;
		addChild(art);
		auto screen = new SpoolScreen;
		screen->m = m;
		screen->box.pos = Vec(7, 39);
		screen->box.size = Vec(166, 97);
		addChild(screen);
		auto button = [&](int col, float y, const char* label, int action) {
			auto* b = new SpoolButton;
			b->m = m;
			b->text = label;
			b->box.pos = Vec(columns[col] - 18.5f, y - 10);
			b->box.size = Vec(37, 20);
			b->action = action;
			addChild(b);
		};
		button(0, 153, "OPEN", -1);
		button(1, 153, "PREV", Spool::PREVIOUS);
		button(2, 153, "NEXT", Spool::NEXT);
		button(3, 153, "RAND", Spool::RANDOM);
		for (int i = 0; i < 4; ++i) {
			addParam(createParamCentered<SpoolKnob>(Vec(columns[i], 203), m, Spool::TUNE + i));
			addInput(createInputCentered<EpInputJack>(Vec(columns[i], 253), m, Spool::PITCH_IN + i));
		}
		button(0, 290, "PLAY", Spool::PLAY);
		button(1, 290, "STOP", Spool::STOP);
		for (int i = 0; i < 2; ++i) {
			auto* sw = createParam<EpTextSwitch>(Vec(columns[i + 2] - 18.5f, 280), m, Spool::MODE + i);
			sw->box.size.x = 37;
			sw->labels = i ? directions : modes;
			sw->labelCount = i ? 2 : 3;
			addParam(sw);
		}
		for (int i = 0; i < 2; ++i) addInput(createInputCentered<EpInputJack>(Vec(ports[i], 344), m, Spool::TRIG_IN + i));
		for (int i = 0; i < 3; ++i) addOutput(createOutputCentered<EpOutputJack>(Vec(ports[i + 2], 344), m, i));
		epAddScrews(this);
	}
	void step() override {
		EpModuleWidget::step();
		if (module) static_cast<Spool*>(module)->updateSelection();
	}
	void onPathDrop(const PathDropEvent& e) override {
		if (module && !e.paths.empty()) {
			loadPath(static_cast<Spool*>(module), e.paths.front());
			e.consume(this);
		}
	}
	void appendContextMenu(Menu* menu) override {
		auto* m = static_cast<Spool*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Open folder...", "", [=]() { browse(m, true); }));
		menu->addChild(createMenuItem("Open WAV or AIFF...", "", [=]() { browse(m, false); }));
		menu->addChild(createBoolPtrMenuItem("Include subfolders", "", &m->recursive));
		menu->addChild(createMenuItem("Rescan folder", "", [=]() { m->request(true); }));
		menu->addChild(createIndexSubmenuItem("Level CV slew", Spool::timeLabels(),
			[m]() { return m->levelSlew.load(); }, [m](int index) { m->levelSlew = index; }));
		menu->addChild(createIndexSubmenuItem("De-click", Spool::timeLabels(),
			[m]() { return m->declick.load(); }, [m](int index) { m->declick = index; }));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};
}
Model* modelSpool = createModel<Spool, SpoolWidget>("Spool");
