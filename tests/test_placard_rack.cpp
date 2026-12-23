// Tests of the Placard Rack module without the Rack window: parameters, slides from the input, save and load.
// Run with: make test-rack

#include "../src/Placard.cpp"
#include <cstdio>

Plugin* pluginInstance = nullptr;

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static int param(PlacardModule& m, const std::string& name) {
	for (size_t i = 0; i < m.paramQuantities.size(); ++i)
		if (m.paramQuantities[i]->name == "Menu: " + name)
			return i;
	return -1;
}

int main() {
	Module::ProcessArgs args{};
	// The parameter numbers are in docs/PLACARD.md. An agent uses them.
	{
		PlacardModule m;
		static const char* const NAMES[] = {"Width (HP)", "Font", "Auto-fit", "Text size (px)", "Align", "Vertical position", "Transition",
			"Typewriter speed (characters per second)", "Pin to screen", "Pinned: place", "Pinned: width (% of window)",
			"Pinned: text size (% of window height)", "File number", "Slide (with no cable at SLIDE)", "Panel theme", "Display color"};
		CHECK(m.params.size() == 16);
		for (int i = 0; i < 16; ++i)
			CHECK(param(m, NAMES[i]) == i);
		CHECK(m.paramQuantities[1]->getMaxValue() == placard::FONT_COUNT - 1);
		m.params[1].setValue(4);
		m.params[2].setValue(0);
		m.syncMenuSettings();
		CHECK(m.font == 4);
		CHECK(m.autoFit == FIT_OFF);
	}
	// Slides.
	{
		PlacardModule m;
		CHECK(!m.hasStrip());
		m.changeText("=== a\none\n=== b\ntwo\n=== c\nthree");
		CHECK(m.deck().count() == 3);
		CHECK(m.hasStrip());
		CHECK(m.shownSlide() == 1);
		m.slide = 9;
		CHECK(m.shownSlide() == 3);
		m.inputs[0].channels = 1;
		for (int n : {0, 1, 2, 3}) {
			m.inputs[0].setVoltage(0.1f * n);
			m.process(args);
			CHECK(m.shownSlide() == n);
		}
		// The slide of the cable is not in the saved data.
		json_t* before = m.dataToJson();
		m.inputs[0].setVoltage(0.1f);
		m.process(args);
		json_t* after = m.dataToJson();
		CHECK(json_equal(before, after));
		json_decref(before);
		json_decref(after);
		m.inputs[0].channels = 0;
		m.process(args);
		CHECK(m.shownSlide() == 3);
	}
	// Save and load, then Initialize.
	{
		PlacardModule a, b;
		a.changeText("# Title\n- caf\xc3\xa9");
		a.hp = 55;
		a.font = 5;
		a.autoFit = FIT_EACH;
		a.pinned = true;
		a.pinX = 0.25f;
		a.color = 3;
		a.darkPanel = false;
		json_t* saved = a.dataToJson();
		b.dataFromJson(saved);
		json_t* again = b.dataToJson();
		CHECK(json_equal(saved, again));
		CHECK(b.text == a.text);
		CHECK(b.hp == 55 && b.font == 5 && b.color == 3 && !b.darkPanel && b.pinned);
		json_decref(saved);
		json_decref(again);
		b.onReset(Module::ResetEvent());
		CHECK(b.text.empty() && b.hp == 24 && b.font == 0 && b.autoFit == FIT_ALL && b.color == 0 && !b.pinned);
		CHECK(b.params[0].getValue() == 24.f);
	}
	// Values that are wrong in a file stay in range.
	{
		PlacardModule m;
		json_t* bad = json_pack("{s:i, s:i, s:i, s:s, s:b}", "hp", 9999, "font", -4, "slide", 5000, "text", "x", "autoFit", 1);
		m.dataFromJson(bad);
		json_decref(bad);
		CHECK(m.hp == PLACARD_MAX_HP && m.font == 0 && m.slide == placard::SLIDES_MAX);
		CHECK(m.autoFit == FIT_ALL);
	}
	// A text with bytes that are not UTF-8, with a NUL, or cut in a character at the limit. Rack must be able to write
	// the patch and to read it again. (Rack does not check the result when it writes: a bad text loses the patch.)
	{
		std::string cut(PLACARD_MAX_BYTES - 1, 'x');
		cut += "\xc3\xa9";
		for (const std::string& text : {std::string("caf\xe9 au lait"), std::string("\xff\xfeH\0i\0", 6), std::string("a\0b", 3), cut, std::string("\xef\xbb\xbf# Title")}) {
			PlacardModule m;
			m.changeText(text);
			CHECK(m.text.size() <= PLACARD_MAX_BYTES);
			json_t* data = m.dataToJson();
			char* written = json_dumps(data, 0);
			CHECK(written);
			if (written) {
				json_error_t error;
				json_t* back = json_loads(written, 0, &error);
				CHECK(back);
				PlacardModule again;
				if (back)
					again.dataFromJson(back);
				CHECK(again.text == m.text);
				json_decref(back);
				free(written);
			}
			json_decref(data);
		}
		PlacardModule m;
		m.changeText("\xef\xbb\xbf# Title");
		CHECK(m.text == "# Title");
	}
	// The file functions of EpFile.hpp, with a path that has letters outside ASCII.
	{
		const std::string folder = system::join(system::getTempDirectory(), "ep-test-J\xc3\xbcrgen-\xe6\x97\xa5\xe6\x9c\xac");
		system::createDirectories(folder);
		const std::string path = system::join(folder, "s\xc3\xb8ng.placard");
		const std::string bytes("a\0b\r\n\xff end", 10);
		CHECK(epWriteFile(path, bytes));
		std::string back = "old";
		CHECK(epReadFile(path, back) && back == bytes);
		CHECK(epReadFile(path, back, 3) && back == std::string("a\0b", 3));
		CHECK(epWriteFile(path, "") && epReadFile(path, back) && back.empty());
		std::time_t changed = 0;
		CHECK(epFileTime(path, changed) && std::fabs(std::difftime(changed, std::time(nullptr))) < 60.0);
		CHECK(PlacardModule::readFile(path, back));
		CHECK(!PlacardModule::isOld(path));
		system::remove(path);
		back = "kept";
		CHECK(!epReadFile(path, back) && back == "kept");
		CHECK(!epFileTime(path, changed) && !PlacardModule::isOld(path));
		// A folder is not a file.
		CHECK(!epReadFile(folder, back) && back == "kept");
		CHECK(!epWriteFile(folder, "x"));
		// A big file comes back complete, and the limit cuts it.
		const std::string big(100000, 'z');
		CHECK(epWriteFile(path, big) && epReadFile(path, back) && back == big);
		CHECK(PlacardModule::readFile(path, back) && back.size() == PLACARD_MAX_BYTES + 3);
		system::remove(path);
		system::remove(folder);
	}
	std::printf(failures ? "placard rack tests: %d failures\n" : "placard rack tests passed\n", failures);
	return failures ? 1 : 0;
}
