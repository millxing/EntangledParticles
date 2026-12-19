#pragma once
#include "EpUi.hpp"

// One writer (engine), one reader (panel). The engine can skip frames while
// the panel is hidden. Only the UI thread runs the FFT.
struct EpSpectrumModule : EpDisplayModule {
	static constexpr int N = 2048;
	std::atomic<bool> analyze{false}, ready{false};
	float samples[N]{};
	float rate = 48000.f;
	int cursor = 0;

	void record(float sample, float sampleRate) {
		if (!analyze.load(std::memory_order_relaxed)) {
			cursor = 0;
			return;
		}
		if (ready.load(std::memory_order_acquire)) return;
		samples[cursor++] = sample;
		if (cursor == N) {
			rate = sampleRate;
			cursor = 0;
			ready.store(true, std::memory_order_release);
		}
	}

	void commonMenuSettings() override {
		EpDisplayModule::commonMenuSettings();
		menuToggle("Show spectrum", analyze);
	}

	void addSpectrumMenu(Menu* menu, std::string source) {
		menu->addChild(createCheckMenuItem("Show spectrum of " + source, "",
			[this]() { return analyze.load(); }, [this]() { analyze = !analyze; }));
	}
	json_t* dataToJson() override {
		auto j = EpDisplayModule::dataToJson();
		json_object_set_new(j, "spectrum", json_boolean(analyze.load()));
		return j;
	}
	void dataFromJson(json_t* j) override {
		EpDisplayModule::dataFromJson(j);
		json_t* value = json_object_get(j, "spectrum");
		if (value)
			analyze = json_is_true(value);
	}
	void onReset() override {
		EpDisplayModule::onReset();
		analyze = false;
	}
};

struct EpSpectrumView : OpaqueWidget {
	static constexpr int N = EpSpectrumModule::N;
	static constexpr int columns = 96;
	EpSpectrumModule* m;
	std::string title;
	dsp::RealFFT fft{N};
	alignas(16) float input[N], output[2*N];
	float window[N], heights[columns]{};

	EpSpectrumView(EpSpectrumModule* owner, Vec pos, Vec size, std::string source)
		: m(owner), title(source + "   CH 1") {
		box.pos = pos;
		box.size = size;
		setVisible(m && m->analyze);
		for (int i = 0; i < N; ++i)
			window[i] = 0.5f - 0.5f * std::cos(2.f * M_PI * i / N);
	}

	// Nine octaves. The peak in each column is relative to a 5 V sine.
	static float position(float hz) { return std::log2(hz / 40.f) / 9.f; }
	void step() override {
		setVisible(m && m->analyze);
		if (!m || !m->ready.load(std::memory_order_acquire)) return;
		for (int i = 0; i < N; ++i) input[i] = window[i] * m->samples[i];
		float binHz = m->rate / N;
		m->ready.store(false, std::memory_order_release);
		if (!isVisible()) return;
		fft.rfft(input, output);
		float power[columns]{};
		for (int i = 1; i < N/2; ++i) {
			int x = int(columns * position(binHz * i));
			if (x >= columns) break;
			x = std::max(x, 0);
			float re = output[2*i], im = output[2*i+1];
			power[x] = std::max(power[x], re*re + im*im);
		}
		for (int x = 0; x < columns; ++x) {
			float db = 10.f * std::log10(std::max(1e-9f, power[x] * 16.f / (25.f*N*N)));
			heights[x] = math::clamp(1.f + db/60.f, 0.f, 1.f);
		}
	}
	void onButton(const ButtonEvent& e) override {
		if (m && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			m->analyze = false;
			e.consume(this);
		}
		else OpaqueWidget::onButton(e);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1 || !m) return;
		auto font = epFont();
		if (!font) return;
		auto vg = args.vg;
		epDrawLcdBody(vg, box.size, m);
		const auto& ink = epDisplayInk(m);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 9);
		nvgFillColor(vg, ink.bright);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, 8, 8, title.c_str(), nullptr);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ink.dim);
		nvgText(vg, box.size.x-8, 8, "CLICK TO RETURN", nullptr);
		float width = box.size.x-20, h = box.size.y-26;
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int i = 0; i < 10; ++i) {
			float x = 10 + i * width / 9.f;
			float hz = 40 * (1 << i);
			auto text = hz < 1000 ? string::f("%.0f", hz) : string::f("%.1fK", hz/1000);
			nvgText(vg, math::clamp(x, 15.f, box.size.x-15), box.size.y-6, text.c_str(), nullptr);
			nvgBeginPath(vg);
			nvgRect(vg, x, 14, 0.6f, h);
			nvgFillColor(vg, ink.shade(.28f));
			nvgFill(vg);
			nvgFillColor(vg, ink.dim);
		}
		nvgBeginPath(vg);
		for (int i = 0; i < columns; ++i)
			nvgRect(vg, 10+i*width/columns, 14+h*(1-heights[i]), width/columns-0.8f, heights[i]*h);
		nvgFillColor(vg, ink.bright);
		nvgFill(vg);
	}
};
