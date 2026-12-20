#include "plugin.hpp"
#include "EpUi.hpp"
#include "SplineLab2Core.hpp"
#include <mutex>

namespace spline2 {
struct Osc : EpDisplayModule {
	enum { FREQ, MOD, OCT = MOD + 4, TYPE, LEVEL, FM_DEPTH, PARAMS };
	enum { PITCH, CV, SYNC = CV + 4, FM, VCA, INPUTS };
	struct Voice {
		double phase = 0;
		float dc = 0, power = 12.5f;
		Decimator4 decimator;
		dsp::SchmittTrigger sync;
	} voices[PORT_MAX_CHANNELS];
	std::mutex lock;
	Drawing editor, audio;
	std::atomic<bool> dirty{true}, slow{false}, compensate{true};
	static constexpr float MEDIUM = .5f;
	std::atomic<float> shown[4]{}, hz{261.6256f};

	Drawing get() {
		std::lock_guard<std::mutex> guard(lock);
		return editor;
	}
	void put(const Drawing& d) {
		std::lock_guard<std::mutex> guard(lock);
		editor = d;
		dirty = true;
	}
	void load(int index) {
		Drawing d;
		d.preset(index);
		put(d);
	}
	void clear(int index) {
		auto d = get();
		for (auto& row : d.routes)
			for (int k = 0; k < 4; ++k)
				if (index == k || index == 4) row[k] = {};
		put(d);
	}
	Osc() {
		load(0);
		menuToggle("LFO range", slow);
		menuToggle("Level compensation", compensate);
		menuEdit("Load waveform", Labels(names, names + PRESETS), [this](int v) { load(v - 1); });
		menuEdit("Clear assignments", {"A","B","C","D","All"}, [this](int v) { clear(v - 1); });
		configWithMenus(PARAMS, INPUTS, 1, 0);
		configParam(FREQ, -1.f, 1.f, 0.f, "Fine pitch", " semitones", 0, 12);
		for (int k = 0; k < 4; ++k) {
			std::string label = string::f("Mod %c", 'A' + k);
			configParam(MOD + k, 0, 1, 0, label + " position / CV depth", "%", 0, 100);
			configInput(CV + k, label + " (0–10 V)");
			shown[k] = 0;
		}
		// Keep raw 4 at unison so existing patches retain their pitch.
		configSwitch(OCT, 2, 6, 4, "Octave", {"-2","-1","0","+1","+2"});
		configSwitch(TYPE, 0, 2, 0, "Curve", {"Spline","Linear","Step"});
		configParam(LEVEL, 0, 1, .8f, "Level", "%", 0, 100);
		configParam(FM_DEPTH, 0, 1, 0, "Linear FM depth", "%", 0, 100);
		configInput(PITCH, "Pitch (1 V/oct)");
		configInput(SYNC, "Hard sync");
		configInput(FM, "Linear FM (±5 V)");
		configInput(VCA, "Level (0–10 V)");
		configOutput(0, "Waveform");
	}
	void onReset() override {
		EpDisplayModule::onReset();
		load(0);
		slow = false;
		compensate = true;
		for (auto& v : voices) v = Voice();
	}
	void process(const ProcessArgs& args) override {
		if (dirty && lock.try_lock()) {
			audio = editor;
			dirty = false;
			lock.unlock();
		}
		int n = 1;
		for (auto& port : inputs) n = std::max(n, port.getChannels());
		outputs[0].setChannels(n);
		bool lfo = slow, levelMatch = compensate && !lfo;
		float pitch = params[FREQ].getValue() + std::round(params[OCT].getValue()) - 4;
		int type = std::round(params[TYPE].getValue());
		constexpr float t = MEDIUM;
		for (int c = 0; c < n; ++c) {
			Voice& v = voices[c];
			Amounts amounts;
			for (int k = 0; k < 4; ++k) {
				auto& input = inputs[CV+k];
				float depth = math::clamp(params[MOD+k].getValue(), 0.f, 1.f);
				if (input.isConnected())
					depth *= math::clamp(input.getPolyVoltage(c) * .1f, 0.f, 1.f);
				amounts[k] = depth;
				if (!c) shown[k] = amounts[k];
			}
			Curve wave;
			float origin = audio.morph(wave, amounts);
			float rate = (lfo ? 1.f : 261.6256f) * std::exp2(math::clamp(pitch + inputs[PITCH].getPolyVoltage(c), -16.f, 16.f));
			rate *= 1.f + params[FM_DEPTH].getValue() * inputs[FM].getPolyVoltage(c) * .2f;
			rate = math::clamp(rate, -.45f * args.sampleRate, .45f * args.sampleRate);
			if (!c) hz = rate;
			if (v.sync.process(inputs[SYNC].getPolyVoltage(c), .1f, 1.f)) v.phase = 0;
			double advance = rate * args.sampleTime;
			auto read = [&](double offset) {
				return sample(wave, wrapPhase(v.phase + offset * advance - origin), type, t);
			};
			float signal;
			if (lfo) signal = read(0);
			else {
				float points[4];
				for (int j = 0; j < 4; ++j)
					points[j] = read(j / 4.);
				signal = v.decimator.process(points);
				v.dc += (signal - v.dc) * (2.f * M_PI * 5.f * args.sampleTime);
				signal -= v.dc;
				v.power += (signal * signal - v.power) * (10.f * args.sampleTime);
				if (levelMatch) signal *= math::clamp(std::sqrt(12.5f / (v.power + .001f)), .5f, 2.f);
			}
			v.phase += advance;
			v.phase -= std::floor(v.phase);
			float gain = params[LEVEL].getValue() * math::clamp(inputs[VCA].getNormalPolyVoltage(10.f, c) * .1f, 0.f, 1.f);
			outputs[0].setVoltage(math::clamp(signal, -10.f, 10.f) * gain, c);
		}
	}

	json_t* dataToJson() override {
		auto d = get();
		json_t* root = EpDisplayModule::dataToJson();
		json_object_set_new(root, "slow", json_boolean(slow.load()));
		json_object_set_new(root, "compensate", json_boolean(compensate.load()));
		json_t* nodes = json_array();
		for (int i = 0; i < d.base.count; ++i) {
			json_t* row = json_pack("[ff]", double(d.base.nodes[i].x), double(d.base.nodes[i].y));
			for (auto r : d.routes[i]) {
				json_array_append_new(row, json_real(r.x));
				json_array_append_new(row, json_real(r.y));
			}
			json_array_append_new(nodes, row);
		}
		json_object_set_new(root, "nodes", nodes);
		return root;
	}
	// The first prototype stored signed depths. Preserve negative manual
	// positions by reversing the corresponding arrows once on import.
	void fromJson(json_t* root) override {
		EpDisplayModule::fromJson(root);
		params[OCT].setValue(math::clamp(params[OCT].getValue(), 2.f, 6.f));
		params[FM_DEPTH].setValue(math::clamp(params[FM_DEPTH].getValue(), 0.f, 1.f));
		auto data = json_object_get(root, "data");
		if (!data) return;
		auto d = get();
		size_t index;
		json_t* item;
		json_array_foreach(json_object_get(root, "params"), index, item) {
			auto id = json_integer_value(json_object_get(item, "id"));
			double value = json_number_value(json_object_get(item, "value"));
			if (id < MOD || id >= MOD + 4 || value >= 0) continue;
			params[id].setValue(std::min(1., -value));
			for (int i = 0; i < d.base.count; ++i) {
				auto& r = d.routes[i][id - MOD];
				r.x = -r.x;
				r.y = -r.y;
			}
		}
		put(d);
	}
	void dataFromJson(json_t* root) override {
		EpDisplayModule::dataFromJson(root);
		slow = json_is_true(json_object_get(root, "slow"));
		compensate = !json_is_false(json_object_get(root, "compensate"));
		json_t* nodes = json_object_get(root, "nodes");
		if (json_array_size(nodes) < MIN_NODES || json_array_size(nodes) > MAX_NODES) return;
		Drawing d;
		d.base.count = json_array_size(nodes);
		for (int i = 0; i < d.base.count; ++i) {
			auto row = json_array_get(nodes, i);
			if (json_array_size(row) != 10) return;
			auto value = [row](int j) { return float(json_number_value(json_array_get(row, j))); };
			if (i && value(0) < d.base.nodes[i-1].x) return;
			d.base.set(i, value(0), value(1), GATE_OFF);
			for (int k = 0; k < 4; ++k) {
				d.routes[i][k].x = math::clamp(value(2+2*k), -1.f, 1.f);
				d.routes[i][k].y = math::clamp(value(3+2*k), -10.f, 10.f);
			}
		}
		d.base.sanitize();
		put(d);
	}
};
struct Edit {
	~Edit() { cancel(); }
	ModuleWidget* widget = nullptr;
	json_t* before = nullptr;

	void begin(Widget* from, ModuleWidget* moduleWidget = nullptr) {
		cancel();
		widget = moduleWidget ? moduleWidget : from->getAncestorOfType<ModuleWidget>();
		if (widget && widget->module)
			before = widget->toJson();
	}
	void commit(const std::string& name) {
		if (!before || !widget || !widget->module) {
			cancel();
			return;
		}
		history::ModuleChange* change = new history::ModuleChange;
		change->name = name;
		change->moduleId = widget->module->id;
		change->oldModuleJ = before;
		change->newModuleJ = widget->toJson();
		before = nullptr;
		APP->history->push(change);
	}
	void cancel() {
		if (before)
			json_decref(before);
		before = nullptr;
	}
};

static const NVGcolor colors[] = {nvgRGB(119,235,159), nvgRGB(111,187,255), nvgRGB(255,186,83), nvgRGB(206,148,255)};
struct Display : OpaqueWidget {
	Osc* osc = nullptr;
	int lane = -1, drag = -1;
	Vec press, cursor;
	Edit edit;
	bool changed = false;
	static Vec pixel(float x, float y) { return Vec(10 + x * 200, 60 - y * 10); }
	static Vec start(const Drawing& d, int i) { return pixel(d.base.nodes[i].x, d.base.nodes[i].y); }
	Vec end(const Drawing& d, int i) const {
		Route r = d.routes[i][lane];
		const Node& n = d.base.nodes[i];
		return pixel(n.x + r.x * d.travel(i, r.x), math::clamp(n.y + r.y, -5.f, 5.f));
	}
	int hit(const Drawing& d, Vec p, bool& tip) {
		float best = 8;
		int found = -1;
		tip = false;
		for (int i = 0; i < d.base.count; ++i) {
			float distance = p.minus(start(d,i)).norm();
			if (distance < best) {
				best = distance;
				found = i;
			}
		}
		if (found >= 0 || lane < 0) return found;
		for (int i = 0; i < d.base.count; ++i) {
			Vec a = start(d,i), delta = end(d,i).minus(a);
			if (delta.norm() < 1) continue;
			for (int wrap = -1; wrap <= 1; ++wrap) {
				Vec diff = p.minus(a).plus(Vec(200 * wrap, 0));
				float u = math::clamp(diff.dot(delta) / delta.dot(delta), 0.f, 1.f);
				float distance = diff.minus(delta.mult(u)).norm();
				if (distance < best) {
					best = distance;
					found = i;
					tip = true;
				}
			}
		}
		return found;
	}
	void change(Drawing d) {
		Edit action;
		action.begin(this);
		osc->put(d);
		action.commit("edit SplineLab waveform");
	}
	void onButton(const ButtonEvent& e) override {
		if (!osc || e.button != GLFW_MOUSE_BUTTON_LEFT || e.action != GLFW_PRESS)
			return OpaqueWidget::onButton(e);
		press = e.pos;
		drag = -1;
		changed = false;
		e.consume(this);
		if (press.y >= 137) {
			lane = math::clamp(int(press.x / 44), 0, 4) - 1;
			return;
		}
		auto d = osc->get();
		if (press.y >= 119) {
			if (std::abs(press.x - 205) < 10) {
				int i = d.base.addInWidestGap(std::round(osc->params[Osc::TYPE].getValue()), Osc::MEDIUM, 0, 0);
				if (i >= 0) { d.inserted(i); change(d); }
			}
			else if (std::abs(press.x - 132) < 10 && d.base.count > MIN_NODES) {
				d.remove(d.base.count - 1);
				change(d);
			}
			return;
		}
		bool tip;
		drag = hit(d, press, tip);
		if (drag >= 0) cursor = tip ? end(d,drag) : start(d,drag);
	}
	void onDragStart(const DragStartEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && drag >= 0) edit.begin(this);
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || drag < 0) return;
		auto d = osc->get();
		if (drag >= d.base.count) return;
		cursor = cursor.plus(e.mouseDelta.div(getAbsoluteZoom()));
		float y = math::clamp((60 - cursor.y) / 10, -5.f, 5.f);
		if (lane < 0) d.base.move(drag, (cursor.x - 10) / 200, y);
		else {
			Route& r = d.routes[drag][lane];
			Vec delta = cursor.minus(start(d,drag));
			float range = 200 * d.travel(drag, delta.x);
			r.x = range > 0 && std::abs(delta.x) > 1 ? math::clamp(delta.x / range, -1.f, 1.f) : 0;
			r.y = std::abs(delta.y) > 1 ? y - d.base.nodes[drag].y : 0;
		}
		osc->put(d);
		changed = true;
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		if (changed) edit.commit("move SplineLab node");
		else edit.cancel();
		changed = false;
		drag = -1;
	}
	void onDoubleClick(const DoubleClickEvent& e) override {
		if (!osc || press.y >= 119) return;
		auto d = osc->get();
		bool tip;
		int i = hit(d, press, tip);
		if (lane >= 0) {
			if (i < 0) return;
			d.routes[i][lane] = {};
		}
		else if (i >= 0) d.remove(i);
		else {
			int added = d.base.add((press.x - 10) / 200, (60 - press.y) / 10, GATE_OFF);
			if (added < 0) return;
			d.inserted(added);
		}
		change(d);
		e.consume(this);
	}
	void draw(const DrawArgs& args) override { epDrawLcdBody(args.vg, box.size, osc); }
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		const auto ink = epDisplayInk(osc).bright;
		Drawing d;
		Amounts mod{};
		if (osc) {
			d = osc->get();
			for (int k = 0; k < 4; ++k) mod[k] = osc->shown[k];
		}
		else d.preset(0);
		int type = osc ? std::round(osc->params[Osc::TYPE].getValue()) : 0;
		float t = Osc::MEDIUM;
		auto line = [&](Vec a, Vec b, NVGcolor color, float width) {
			nvgBeginPath(vg);
			nvgMoveTo(vg,a.x,a.y);
			nvgLineTo(vg,b.x,b.y);
			nvgStrokeColor(vg,color);
			nvgStrokeWidth(vg,width);
			nvgStroke(vg);
		};
		for (int i = 0; i <= 4; ++i) {
			auto grid = i == 2 ? nvgRGB(70,83,76) : nvgRGB(42,50,46);
			line(Vec(10+i*50,10),Vec(10+i*50,110),grid,.65f);
			line(Vec(10,10+i*25),Vec(210,10+i*25),grid,.65f);
		}
		auto trace = [&](Amounts values, NVGcolor color, float width) {
			Curve wave;
			float origin = d.morph(wave, values);
			nvgBeginPath(vg);
			for (int j = 0; j <= 400; ++j) {
				float x = j / 400.f;
				Vec p = pixel(x, sample(wave,wrapPhase(x-origin),type,t));
				if (!j) nvgMoveTo(vg,p.x,p.y);
				else nvgLineTo(vg,p.x,p.y);
			}
			nvgStrokeColor(vg,color);
			nvgStrokeWidth(vg,width);
			nvgStroke(vg);
		};
		trace(Amounts{},nvgRGB(138,144,141),1);
		trace(mod,ink,1.45f);
		if (lane >= 0) {
			nvgSave(vg);
			nvgIntersectScissor(vg, 9, 4, 202, 112);
			for (int i = 0; i < d.base.count; ++i) {
				Vec a = start(d,i), b = end(d,i);
				if (b.minus(a).norm() < 1) continue;
				Vec u = b.minus(a).normalize();
				for (int wrap = -1; wrap <= 1; ++wrap) {
					Vec offset(200*wrap,0), tip = b.plus(offset);
					line(a.plus(offset),tip,colors[lane],1.6f);
					for (int s : {-1,1})
						line(tip,tip.minus(u.mult(5)).plus(Vec(-u.y,u.x).mult(s*3)),colors[lane],1.6f);
				}
			}
			nvgRestore(vg);
		}
		for (int i = 0; i < d.base.count; ++i) {
			Vec p = start(d,i);
			nvgBeginPath(vg);
			nvgCircle(vg,p.x,p.y,3.8f);
			nvgFillColor(vg,lane < 0 ? ink : colors[lane]);
			nvgFill(vg);
			nvgStrokeColor(vg,EP_LCD_BACK);
			nvgStrokeWidth(vg,.9f);
			nvgStroke(vg);
		}
		nvgFontFaceId(vg,font->handle);
		nvgFontSize(vg,9);
		nvgTextAlign(vg,NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg,ink);
		nvgText(vg,44,127,string::f("%.2f HZ",osc ? osc->hz.load() : 261.63f).c_str(),nullptr);
		nvgText(vg,169,127,string::f("%d NODES",d.base.count).c_str(),nullptr);
		for (int x : {132,205}) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg,x-7,121,14,12,2);
			nvgStrokeColor(vg,ink);
			nvgStroke(vg);
			nvgText(vg,x,127,x == 132 ? "-" : "+",nullptr);
		}
		static const char* const tabs[] = {"DRAW","A","B","C","D"};
		for (int k = 0; k < 5; ++k) {
			NVGcolor color = k == 0 ? ink : colors[k-1];
			nvgBeginPath(vg);
			nvgRoundedRect(vg,4 + 43*k,138,40,16,2);
			nvgFillColor(vg,lane == k-1 ? color : nvgRGB(40,45,45));
			nvgFill(vg);
			nvgFillColor(vg,lane == k-1 ? EP_LCD_BACK : color);
			nvgText(vg,24 + 43*k,146,tabs[k],nullptr);
		}
	}
};

struct Artwork : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& palette) override {
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		epDrawOutputPlate(vg,palette.outputPlate,212,212,325);
		nvgFontFaceId(vg,font->handle);
		nvgTextAlign(vg,NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg,palette.label);
		nvgFontSize(vg,15);
		nvgText(vg,120,18,"splinelab",nullptr);
		nvgFontSize(vg,10);
		const char* knobs[] = {"FREQ","MOD A","MOD B","MOD C","MOD D"};
		const char* ports[] = {"SYNC","FM","FM AMT","VCA","OUT"};
		for (int i = 0; i < 5; ++i) {
			nvgText(vg,28+46*i,201,knobs[i],nullptr);
			nvgText(vg,28+46*i,243,i ? "CV" : "V/OCT",nullptr);
			nvgText(vg,28+46*i,325,ports[i],nullptr);
		}
		nvgText(vg,58,280,"OCTAVE",nullptr);
		nvgText(vg,146,280,"CURVE",nullptr);
		nvgText(vg,205,280,"LEVEL",nullptr);
	}
};
struct Depth : EpColorKnob {
	NVGcolor pointerColor() override { return colors[paramId - Osc::MOD]; }
	void draw(const DrawArgs& args) override {
		EpColorKnob::draw(args);
		auto m = static_cast<Osc*>(module);
		int k = paramId - Osc::MOD;
		if (m && m->inputs[Osc::CV+k].isConnected())
			epDrawKnobModulation(args.vg,this,m->params[paramId].getValue(),m->shown[k],1.6f);
	}
};
struct Octave : EpTextSwitch {
	Octave() {
		static const char* values[] = {"-2","-1","0","+1","+2"};
		labels = values;
		labelCount = 5;
		browserIndex = 2;
		box.size.x = 96;
	}
};
struct Shape : EpTextSwitch {
	Shape() {
		static const char* values[] = {"SPLINE","LINEAR","STEP"};
		labels = values;
		labelCount = 3;
	}
};
struct Panel : EpModuleWidget {
	Panel(Osc* m) {
		setModule(m);
		setPanel(createPanel(asset::plugin(pluginInstance,"res/SplineLab.svg")));
		auto art = new Artwork;
		art->box.size = box.size;
		addChild(art);
		auto screen = new Display;
		screen->box.pos = Vec(10,31);
		screen->box.size = Vec(220,158);
		screen->osc = m;
		addChild(screen);
		addParam(createParamCentered<EpColorKnob>(Vec(28,222),m,Osc::FREQ));
		for (int i = 0; i < 5; ++i) {
			float x = 28 + 46*i;
			if (i) addParam(createParamCentered<Depth>(Vec(x,222),m,Osc::MOD+i-1));
			addInput(createInputCentered<EpInputJack>(Vec(x,260),m,Osc::PITCH+i));
		}
		addParam(createParamCentered<Octave>(Vec(58,299),m,Osc::OCT));
		addParam(createParamCentered<Shape>(Vec(146,299),m,Osc::TYPE));
		addParam(createParamCentered<EpColorKnob>(Vec(205,301),m,Osc::LEVEL));
		addInput(createInputCentered<EpInputJack>(Vec(28,346),m,Osc::SYNC));
		addInput(createInputCentered<EpInputJack>(Vec(74,346),m,Osc::FM));
		addParam(createParamCentered<EpColorKnob>(Vec(120,346),m,Osc::FM_DEPTH));
		addInput(createInputCentered<EpInputJack>(Vec(166,346),m,Osc::VCA));
		addOutput(createOutputCentered<EpOutputJack>(Vec(212,346),m,0));
		epAddScrews(this);
	}
	void appendContextMenu(Menu* menu) override {
		auto m = static_cast<Osc*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Load waveform","",[=](Menu* sub) {
			for (int p = 0; p < PRESETS; ++p)
				sub->addChild(createMenuItem(names[p],"",[=]() {
					Edit edit;
					edit.begin(this,this);
					m->load(p);
					edit.commit("load SplineLab waveform");
				}));
		}));
		menu->addChild(createSubmenuItem("Clear assignments","",[=](Menu* sub) {
			for (int k = 0; k <= 4; ++k)
				sub->addChild(createMenuItem(k == 4 ? "All" : string::f("Mod %c",'A'+k),"",[=]() {
					Edit edit;
					edit.begin(this,this);
					m->clear(k);
					edit.commit("clear SplineLab assignments");
				}));
		}));
		menu->addChild(createBoolMenuItem("Level compensation","",
			[=]() { return m->compensate.load(); },[=](bool v) { m->compensate = v; }));
		menu->addChild(createBoolMenuItem("LFO range","",
			[=]() { return m->slow.load(); },[=](bool v) { m->slow = v; }));
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}
};
}
Model* modelSplineLab2 = createModel<spline2::Osc,spline2::Panel>("SplineLab2");
