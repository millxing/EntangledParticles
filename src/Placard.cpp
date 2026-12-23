#include "EpUi.hpp"
#include "PlacardCore.hpp"
#include <atomic>
#include <patch.hpp>
#include <sys/stat.h>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

// Placard: a display that shows formatted text, for narration in a video. Its panel can have any width.
// It reads a text file, <patch>.placard, and shows each change of that file. A person can also type on the panel.

static const int PLACARD_FILES = 8;
static const int PLACARD_MIN_HP = 6;
static const int PLACARD_MAX_HP = 200;
static const size_t PLACARD_MAX_BYTES = 64 * 1024;
// The display, as on Hosking MIDI. With slides, there is a strip below it for the SLIDE jack.
static const float PLACARD_SIDE = 8.f;
static const float PLACARD_TOP = 34.f;
static const float PLACARD_BOTTOM = 362.f;
static const float PLACARD_STRIP_BOTTOM = 324.f;
static const float PLACARD_JACK_Y = 344.f;
static const float PLACARD_MARGIN = 12.f;  // from the edge of the display to the text
static const float PLACARD_FIT_LOW = 7.f;
static const float PLACARD_FIT_HIGH = 64.f;
static const float PLACARD_FADE_SECONDS = 0.4f;

// A file for a patch without a name counts only if it is newer than this session of Rack.
static const std::time_t rackStart = std::time(nullptr);

enum Transition { TRANSITION_NONE, TRANSITION_FADE, TRANSITION_TYPE };
enum Place { PLACE_BOTTOM, PLACE_TOP, PLACE_MIDDLE, PLACE_BOTTOM_LEFT, PLACE_BOTTOM_RIGHT, PLACE_TOP_LEFT, PLACE_TOP_RIGHT, PLACE_FREE };

static const std::vector<std::string> ALIGN_NAMES = {"Left", "Center", "Right"};
static const std::vector<std::string> VERTICAL_NAMES = {"Top", "Middle"};
static const std::vector<std::string> TRANSITION_NAMES = {"Instant", "Fade", "Typewriter"};
static const std::vector<std::string> PLACE_NAMES = {"Bottom", "Top", "Middle", "Bottom left", "Bottom right", "Top left", "Top right", "Where I dragged it"};
static const std::vector<std::string> FIT_NAMES = {"Off", "Each slide by itself", "One size for all slides"};
enum Fit { FIT_OFF, FIT_EACH, FIT_ALL };

static std::vector<std::string> fontNames() {
	return std::vector<std::string>(placard::FONT_NAMES, placard::FONT_NAMES + placard::FONT_COUNT);
}

static NVGcolor placardColor(int rgb, float alpha = 1.f) {
	return nvgRGBAf((rgb >> 16) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, alpha);
}

static NVGcolor placardAlpha(NVGcolor color, float alpha) {
	color.a *= alpha;
	return color;
}

// Colors of the text. The headings, bullets and numbers have the display color, as the values on the other displays.
// The text itself is a light tint of it: small letters are easier to read, also after a video compresses the color.
struct PlacardInk {
	NVGcolor background, ink, body;

	PlacardInk(const Module* module, int documentBackground) {
		background = EP_LCD_BACK;
		ink = epDisplayInk(module).bright;
		body = nvgLerpRGBA(ink, nvgRGB(246, 247, 244), 0.6f);
		if (documentBackground < 0)
			return;
		background = placardColor(documentBackground);
		if (0.299f * background.r + 0.587f * background.g + 0.114f * background.b > 0.55f) {
			ink = nvgLerpRGBA(ink, nvgRGB(0, 0, 0), 0.72f);
			body = nvgRGB(20, 22, 21);
		}
	}
};


struct PlacardModule : EpDisplayModule {
	// Settings. Only the UI thread uses them.
	int hp = 24;
	int font = 0;
	int autoFit = FIT_ALL;
	int size = 24;
	int align = 0;
	int vertical = 0;
	int transition = TRANSITION_FADE;
	int typeSpeed = 45;    // characters per second
	bool pinned = false;
	int pinPlace = PLACE_BOTTOM;
	int pinWidth = 60;     // percent of the window width
	int pinSize = 4;       // percent of the window height
	float pinX = 0.5f;     // center of the caption, for PLACE_FREE
	float pinY = 0.85f;
	int fileNumber = 1;
	int slide = 1;         // with no cable at SLIDE
	// The slide from the SLIDE input, or -1 with no cable. The audio thread writes it. It is not in the saved data:
	// RackMCP sees a change of that data as a change of the patch, and then an edit during the song fails.
	std::atomic<int> cvSlide{-1};

	// The text, and what the file had when the module read it last.
	std::recursive_mutex mutex;
	std::string text;
	bool fileSeen = false;
	std::string filePath;
	std::string fileContent;
	bool emptyOnce = false;
	// The widget sets these. Before that, the module does not touch a file.
	bool attached = false;
	std::thread::id uiThread;
	// Undo, a preset or Initialize changed the text: the file must follow, or it would win at the next load.
	bool writeNeeded = false;

	PlacardModule() {
		configWithMenus(0, 1, 0, 0);
		configInput(0, "Slide (0.1 V for each slide, 0 V = empty)");
	}

	void process(const ProcessArgs& args) override {
		cvSlide = inputs[0].isConnected() ? placard::slideOfVolts(inputs[0].getVoltage(), cvSlide) : -1;
	}

	// The slides of the text. Only the UI thread uses them.
	placard::Deck deckCache;
	std::string deckText;
	bool deckReady = false;
	const placard::Deck& deck() {
		if (!deckReady || deckText != text) {
			deckCache = placard::split(text);
			deckText = text;
			deckReady = true;
		}
		return deckCache;
	}
	int shownSlide() {
		int cv = cvSlide;
		return cv >= 0 ? cv : math::clamp(slide, 1, std::max(1, deck().count()));
	}
	bool hasStrip() {
		return cvSlide >= 0 || deck().count() > 1;
	}

	void commonMenuSettings() override {
		menuNumber("Width (HP)", hp, PLACARD_MIN_HP, PLACARD_MAX_HP);
		menuChoice("Font", font, fontNames());
		menuChoice("Auto-fit", autoFit, FIT_NAMES);
		menuNumber("Text size (px)", size, 8, 120);
		menuChoice("Align", align, ALIGN_NAMES);
		menuChoice("Vertical position", vertical, VERTICAL_NAMES);
		menuChoice("Transition", transition, TRANSITION_NAMES);
		menuNumber("Typewriter speed (characters per second)", typeSpeed, 5, 200);
		menuToggle("Pin to screen", pinned);
		menuChoice("Pinned: place", pinPlace, PLACE_NAMES);
		menuNumber("Pinned: width (% of window)", pinWidth, 15, 100);
		menuNumber("Pinned: text size (% of window height)", pinSize, 1, 15);
		menuNumber("File number", fileNumber, 1, PLACARD_FILES);
		menuNumber("Slide (with no cable at SLIDE)", slide, 1, placard::SLIDES_MAX);
		EpDisplayModule::commonMenuSettings();
	}

	std::string currentPath() {
		std::string patch = APP && APP->patch ? APP->patch->path : std::string();
		std::string number = fileNumber > 1 ? string::f(".%d", fileNumber) : std::string();
		if (patch.empty())
			return asset::user(system::join("Placard", "untitled" + number + ".placard"));
		return system::join(system::getDirectory(patch), system::getStem(patch) + number + ".placard");
	}

	// The path for the saved data. The home folder is "~", so that a shared patch does not show a user name.
	std::string displayPath() {
		std::string path = currentPath();
		const char* home = std::getenv("HOME");
		if (home && *home && path.compare(0, std::strlen(home), home) == 0)
			return "~" + path.substr(std::strlen(home));
		return path;
	}

	static bool readFile(const std::string& path, std::string& content) {
		std::ifstream file(path.c_str(), std::ios::binary);
		if (!file)
			return false;
		// Three bytes more than the limit, so that the cut at the limit does not go through a character.
		std::string buffer(PLACARD_MAX_BYTES + 3, '\0');
		file.read(&buffer[0], buffer.size());
		buffer.resize(file.gcount());
		content = buffer;
		return true;
	}

	static bool isOld(const std::string& path) {
		struct stat info;
		return stat(path.c_str(), &info) == 0 && info.st_mtime < rackStart;
	}

	// Reads the file if it is new or changed.
	void poll() {
		std::lock_guard<std::recursive_mutex> lock(mutex);
		if (!attached || std::this_thread::get_id() != uiThread)
			return;
		if (writeNeeded) {
			writeNeeded = false;
			writeIfFile();
		}
		std::string path = currentPath();
		bool untitled = !APP->patch || APP->patch->path.empty();
		std::string content;
		if ((untitled && isOld(path)) || !readFile(path, content)) {
			// No file: the text that is saved in the patch stays.
			fileSeen = false;
			filePath = path;
			return;
		}
		if (fileSeen && path == filePath && content == fileContent) {
			emptyOnce = false;
			return;
		}
		// A program that writes a file often makes it empty first. Look again before the text goes away.
		if (content.empty() && !text.empty() && !emptyOnce) {
			emptyOnce = true;
			return;
		}
		emptyOnce = false;
		fileSeen = true;
		filePath = path;
		fileContent = content;
		// The file can have bytes that Rack cannot save in a patch (see cleanText).
		text = placard::cleanText(content, PLACARD_MAX_BYTES);
	}

	// If there is a file, it gets the text of the module.
	void writeIfFile() {
		std::string path = currentPath();
		std::string content;
		if ((APP->patch && APP->patch->path.empty() && isOld(path)) || !readFile(path, content))
			return;
		if (content != text) {
			std::ofstream file(path.c_str(), std::ios::binary | std::ios::trunc);
			file << text;
			file.close();
			if (!file) {
				WARN("Placard: cannot write %s", path.c_str());
				return;
			}
		}
		fileSeen = true;
		filePath = path;
		fileContent = text;
	}

	json_t* toJson() override {
		// RackMCP compares the patch before and after an edit. With the file read here, a new text cannot come between the two.
		poll();
		std::lock_guard<std::recursive_mutex> lock(mutex);
		return EpDisplayModule::toJson();
	}

	json_t* dataToJson() override {
		json_t* rootJ = EpDisplayModule::dataToJson();
		json_object_set_new(rootJ, "text", json_stringn_nocheck(text.data(), text.size()));
		json_object_set_new(rootJ, "file", json_string(displayPath().c_str()));
		json_object_set_new(rootJ, "slides", json_integer(placard::split(text).count()));
		json_object_set_new(rootJ, "slide", json_integer(slide));
		json_object_set_new(rootJ, "hp", json_integer(hp));
		json_object_set_new(rootJ, "font", json_integer(font));
		json_object_set_new(rootJ, "autoFit", json_integer(autoFit));
		json_object_set_new(rootJ, "size", json_integer(size));
		json_object_set_new(rootJ, "align", json_integer(align));
		json_object_set_new(rootJ, "vertical", json_integer(vertical));
		json_object_set_new(rootJ, "transition", json_integer(transition));
		json_object_set_new(rootJ, "typeSpeed", json_integer(typeSpeed));
		json_object_set_new(rootJ, "pinned", json_boolean(pinned));
		json_object_set_new(rootJ, "pinPlace", json_integer(pinPlace));
		json_object_set_new(rootJ, "pinWidth", json_integer(pinWidth));
		json_object_set_new(rootJ, "pinSize", json_integer(pinSize));
		json_object_set_new(rootJ, "pinX", json_real(pinX));
		json_object_set_new(rootJ, "pinY", json_real(pinY));
		json_object_set_new(rootJ, "fileNumber", json_integer(fileNumber));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		EpDisplayModule::dataFromJson(rootJ);
		std::lock_guard<std::recursive_mutex> lock(mutex);
		auto number = [&](const char* key, int& field, int low, int high) {
			json_t* j = json_object_get(rootJ, key);
			if (json_is_integer(j))
				field = (int) math::clamp((float) json_integer_value(j), (float) low, (float) high);
		};
		auto flag = [&](const char* key, bool& field) {
			json_t* j = json_object_get(rootJ, key);
			if (json_is_boolean(j))
				field = json_is_true(j);
		};
		auto fraction = [&](const char* key, float& field) {
			json_t* j = json_object_get(rootJ, key);
			if (json_is_number(j))
				field = math::clamp((float) json_number_value(j), 0.f, 1.f);
		};
		number("hp", hp, PLACARD_MIN_HP, PLACARD_MAX_HP);
		number("font", font, 0, placard::FONT_COUNT - 1);
		number("autoFit", autoFit, 0, FIT_NAMES.size() - 1);
		number("size", size, 8, 120);
		number("align", align, 0, ALIGN_NAMES.size() - 1);
		number("vertical", vertical, 0, VERTICAL_NAMES.size() - 1);
		number("transition", transition, 0, TRANSITION_NAMES.size() - 1);
		number("typeSpeed", typeSpeed, 5, 200);
		flag("pinned", pinned);
		number("pinPlace", pinPlace, 0, PLACE_NAMES.size() - 1);
		number("pinWidth", pinWidth, 15, 100);
		number("pinSize", pinSize, 1, 15);
		fraction("pinX", pinX);
		fraction("pinY", pinY);
		number("fileNumber", fileNumber, 1, PLACARD_FILES);
		number("slide", slide, 1, placard::SLIDES_MAX);
		json_t* textJ = json_object_get(rootJ, "text");
		if (json_is_string(textJ))
			changeText(std::string(json_string_value(textJ), json_string_length(textJ)));
	}

	void changeText(const std::string& s) {
		const std::string clean = placard::cleanText(s, PLACARD_MAX_BYTES);
		if (clean == text)
			return;
		text = clean;
		writeNeeded = attached;
	}

	using EpDisplayModule::onReset;
	void onReset() override {
		EpDisplayModule::onReset();
		std::lock_guard<std::recursive_mutex> lock(mutex);
		hp = 24;
		font = 0;
		autoFit = FIT_ALL;
		size = 24;
		align = vertical = 0;
		transition = TRANSITION_FADE;
		typeSpeed = 45;
		pinned = false;
		pinPlace = PLACE_BOTTOM;
		pinWidth = 60;
		pinSize = 4;
		pinX = 0.5f;
		pinY = 0.85f;
		fileNumber = 1;
		slide = 1;
		changeText("");
	}
};


// The fonts. `scale` makes the small letters of each font as high as those of Share Tech Mono, so that a change of the
// font does not change the apparent size, and two fonts agree in one line.
struct PlacardFace {
	const char* file;
	float scale;
};
static const PlacardFace FACES[placard::FONT_COUNT] = {
	{nullptr, 1.f},                    // Mono: Share Tech Mono, from Rack
	{"Share", 1.f},                    // Sans: the family that Share Tech Mono comes from
	{"BarlowCondensed", 1.05f},
	{"AtkinsonHyperlegible", 1.11f},   // Clear: made so that no two letters look alike
	{"IBMPlexSerif", 1.11f},
	{"ChakraPetch", 1.16f}             // Display
};

static const PlacardFace& placardFace(const placard::Style& style) {
	return FACES[math::clamp(style.font, 0, placard::FONT_COUNT - 1)];
}

static std::shared_ptr<window::Font> placardFont(const placard::Style& style) {
	const PlacardFace& face = placardFace(style);
	if (!face.file)
		return epFont();
	const char* cut = style.bold ? (style.italic ? "BoldItalic" : "Bold") : (style.italic ? "Italic" : "Regular");
	return APP->window->loadFont(asset::plugin(pluginInstance, string::f("res/fonts/%s-%s.ttf", face.file, cut)));
}

// Where each character of a text starts at size 1, and then where the text ends. The measurement does not depend on the
// zoom, so the lines do not break in other places when you zoom.
static const std::vector<float>& placardOffsets(const placard::Style& style, const std::string& s) {
	static std::map<std::string, std::vector<float>> cache;
	std::string key = string::f("%d%d%d%d", style.font, style.bold, style.italic, style.heading) + s;
	auto found = cache.find(key);
	if (found != cache.end())
		return found->second;
	const int count = placard::charCount(s);
	std::vector<float> offsets(count + 1);
	std::shared_ptr<window::Font> font = placardFont(style);
	const bool ready = font && font->handle >= 0;
	if (ready) {
		const float scale = placardFace(style).scale / 100.f;
		NVGcontext* vg = APP->window->vg;
		nvgSave(vg);
		nvgReset(vg);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 100.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		std::vector<NVGglyphPosition> glyphs(count + 1);
		int n = nvgTextGlyphPositions(vg, 0.f, 0.f, s.c_str(), nullptr, glyphs.data(), glyphs.size());
		for (int i = 0; i < count; ++i)
			offsets[i] = i < n ? glyphs[i].x * scale : 0.f;
		offsets[count] = nvgTextBounds(vg, 0.f, 0.f, s.c_str(), nullptr, nullptr) * scale;
		nvgRestore(vg);
		// Characters of one width look too far apart when they are large.
		if (style.heading && !placardFace(style).file)
			for (int i = 0; i <= count; ++i)
				offsets[i] -= 0.035f * i;
	}
	else
		for (int i = 0; i <= count; ++i)
			offsets[i] = 0.5f * i;
	if (cache.size() > 20000)
		cache.clear();
	std::vector<float>& kept = cache[ready ? key : std::string()];
	kept = offsets;
	return kept;
}

static float placardMeasure(const placard::Style& style, const std::string& s) {
	return placardOffsets(style, s).back();
}

// What to draw of a page: the lines from `fromLine` have `alpha`, and characters from `visible` are not there yet.
struct PlacardReveal {
	float alpha = 1.f;
	size_t fromLine = 0;
	int visible = INT_MAX;
};

// `left` and `right` are the ends of a highlight and of a rule.
static void placardDraw(NVGcontext* vg, const placard::Page& page, const PlacardInk& ink, const PlacardReveal& reveal, float left, float right) {
	auto alphaOf = [&](int line) { return (size_t) line >= reveal.fromLine ? reveal.alpha : 1.f; };
	for (const placard::Mark& mark : page.marks) {
		float alpha = alphaOf(mark.line);
		if (mark.firstChar >= reveal.visible || alpha <= 0.f)
			continue;
		NVGcolor color = placardAlpha(mark.color >= 0 ? placardColor(mark.color) : ink.ink, alpha);
		nvgBeginPath(vg);
		if (mark.kind == placard::Mark::HIGHLIGHT) {
			float pad = std::min(page.size * 0.3f, 8.f);
			nvgRoundedRect(vg, left - pad, mark.y, right - left + 2.f * pad, mark.h, 2.f);
			nvgFillColor(vg, placardAlpha(ink.ink, 0.2f * alpha));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, left - pad, mark.y, std::max(2.f, std::min(page.size * 0.1f, 4.f)), mark.h);
			nvgFillColor(vg, placardAlpha(ink.ink, alpha));
			nvgFill(vg);
		}
		else if (mark.kind == placard::Mark::RULE) {
			nvgRect(vg, left, mark.y, right - left, mark.h);
			nvgFillColor(vg, placardAlpha(color, 0.45f));
			nvgFill(vg);
		}
		else {
			// Square, as the marks on the switches of the other modules. The second level has a short bar.
			if (mark.level % 2)
				nvgRect(vg, mark.x, mark.y + mark.h * 0.35f, mark.w * 1.15f, mark.h * 0.36f);
			else
				nvgRect(vg, mark.x, mark.y, mark.w, mark.h);
			nvgFillColor(vg, color);
			nvgFill(vg);
		}
	}
	for (const placard::Piece& piece : page.pieces) {
		float alpha = alphaOf(piece.line);
		int count = std::min(piece.chars, reveal.visible - piece.firstChar);
		if (count <= 0 || alpha <= 0.f)
			continue;
		std::shared_ptr<window::Font> font = placardFont(piece.style);
		if (!font || font->handle < 0)
			continue;
		const bool bright = piece.style.heading || piece.number;
		const NVGcolor color = placardAlpha(piece.style.color >= 0 ? placardColor(piece.style.color) : bright ? ink.ink : ink.body, alpha);
		const bool oneCut = !placardFace(piece.style).file;  // Share Tech Mono has no bold and no italic
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, piece.size * placardFace(piece.style).scale);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgFillColor(vg, color);
		nvgTranslate(vg, piece.x, piece.baseline);
		if (piece.style.italic && oneCut)
			nvgSkewX(vg, -0.19f);
		// The font renderer rounds the width of each character to whole pixels. In a font with characters of one width,
		// all of these errors have the same direction and a word can fill the space after it. If the error is visible,
		// each character goes to its own place.
		const std::vector<float>& offsets = placardOffsets(piece.style, piece.text);
		const float end = offsets[count] * piece.size;
		const std::string part = count < piece.chars ? placard::firstChars(piece.text, count) : piece.text;
		float transform[6];
		nvgCurrentTransform(vg, transform);
		const float pixels = std::hypot(transform[0], transform[1]) * APP->window->pixelRatio;
		const bool exact = std::fabs(nvgTextBounds(vg, 0.f, 0.f, part.c_str(), nullptr, nullptr) - end) * pixels < 0.75f;
		auto write = [&](float x) {
			if (exact) {
				nvgText(vg, x, 0.f, part.c_str(), nullptr);
				return;
			}
			int n = 0;
			for (size_t i = 0; i < part.size(); ++n) {
				const size_t bytes = placard::charBytes(part, i);
				nvgText(vg, x + offsets[n] * piece.size, 0.f, part.c_str() + i, part.c_str() + i + bytes);
				i += bytes;
			}
		};
		write(0.f);
		if (piece.style.bold && oneCut) {
			// Bold: the strokes get wider to both sides. The width of the characters does not change.
			write(piece.size * 0.022f);
			write(piece.size * -0.022f);
		}
		nvgRestore(vg);
		if (piece.style.underline) {
			nvgBeginPath(vg);
			float right = count < piece.chars ? piece.x + end : piece.x + piece.width;
			nvgRect(vg, piece.underlineX, piece.baseline + piece.size * 0.11f, right - piece.underlineX, std::max(1.f, piece.size * 0.06f));
			nvgFillColor(vg, color);
			nvgFill(vg);
		}
	}
}


// The text on the screen now, and how far its transition is. The panel and the pinned caption use the same one.
struct PlacardShow {
	placard::Doc doc;
	placard::Doc oldDoc;
	size_t same = 0;       // lines that were there before
	double start = -1.0;   // -1: no transition
	int typedBefore = INT_MAX;
	int revision = 0;
	std::string text;
	placard::Settings settings;
	bool first = true;

	bool sameSettings(const placard::Settings& s) const {
		return s.font == settings.font && s.size == settings.size && s.align == settings.align;
	}

	void update(PlacardModule* m) {
		placard::Settings now;
		now.font = m->font;
		now.size = m->size;
		now.align = m->align;
		const std::string slideText = m->deck().text(m->shownSlide());
		bool newText = slideText != text;
		if (!first && !newText && sameSettings(now))
			return;
		if (newText && !first) {
			typedBefore = m->transition == TRANSITION_TYPE && start >= 0.0 ? typed(m, system::getTime()) : INT_MAX;
			oldDoc = doc;
		}
		doc = placard::parse(slideText, now);
		if (newText && !first) {
			same = placard::sameLines(oldDoc, doc);
			start = same < doc.lines.size() || typedBefore != INT_MAX ? system::getTime() : -1.0;
		}
		text = slideText;
		settings = now;
		first = false;
		++revision;
	}

	int typeStart = 0;  // the number of characters at `start`. The last page that was drawn sets it.
	int typed(PlacardModule* m, double now) const {
		return typeStart + (int) ((now - start) * m->typeSpeed);
	}

	// Gives what to show of `page`. True if the old text must be drawn below it, with `oldAlpha`.
	bool reveal(PlacardModule* m, const placard::Page& page, PlacardReveal& out, float& oldAlpha) {
		if (start < 0.0 || m->transition == TRANSITION_NONE)
			return false;
		double now = system::getTime();
		if (m->transition == TRANSITION_TYPE) {
			size_t line = std::min(same, page.lineStart.size() - 1);
			typeStart = std::min(page.lineStart[line], typedBefore);
			out.visible = typed(m, now);
			if (out.visible >= page.chars) {
				out.visible = INT_MAX;
				start = -1.0;
			}
			return false;
		}
		float t = (now - start) / PLACARD_FADE_SECONDS;
		if (t >= 1.f) {
			start = -1.0;
			return false;
		}
		out.fromLine = same;
		if (same > 0) {
			out.alpha = t;
			return false;
		}
		// All of the text is new: the old text goes first, so that the two are never on top of each other.
		out.alpha = std::max(0.f, 2.f * t - 1.f);
		oldAlpha = std::max(0.f, 1.f - 2.f * t);
		return true;
	}
};


struct PlacardWidget;

// The panel itself. There is no SVG file, because the width can change.
struct PlacardPanel : EpPanelArtwork {
	void drawArtwork(const DrawArgs& args, const EpPanelColors& colors) override;
};

// The display with the text.
struct PlacardView : widget::TransparentWidget {
	PlacardWidget* owner = nullptr;
	placard::Page page, oldPage;
	int revision = -1;
	Vec pageSize;
	int pageFit = -1;
	float pageAll = 0.f;
	// The text size for all slides, and what it was calculated from.
	float allSize = PLACARD_FIT_HIGH;
	std::string allText;
	placard::Settings allSettings;
	Vec allRoom;

	float sizeForAll(PlacardModule* m, Vec room);
	void draw(const DrawArgs& args) override;
	void drawLayer(const DrawArgs& args, int layer) override;
	void drawText(NVGcontext* vg);
};

// The number of the slide, on a small display.
struct PlacardCounter : widget::TransparentWidget {
	PlacardWidget* owner = nullptr;
	void draw(const DrawArgs& args) override;
	void drawLayer(const DrawArgs& args, int layer) override;
};

// The pinned caption. It is a child of the scene, above the patch and below the menus.
struct PlacardCaption : widget::OpaqueWidget {
	PlacardWidget* owner = nullptr;
	placard::Page page, oldPage;
	int revision = -1;
	Vec pageSize;
	float left = 0.f, right = 0.f, oldLeft = 0.f, oldRight = 0.f;
	bool dragging = false;

	~PlacardCaption() override;
	void step() override;
	void draw(const DrawArgs& args) override;
	void onButton(const ButtonEvent& e) override;
	void onDragStart(const DragStartEvent& e) override;
	void onDragMove(const DragMoveEvent& e) override;
	void onDragEnd(const DragEndEvent& e) override;
};

// The corner that changes the width.
struct PlacardGrip : widget::OpaqueWidget {
	PlacardWidget* owner = nullptr;
	bool hovered = false;
	float startMouse = 0.f;
	int startHp = 0;
	bool dragging = false;

	PlacardGrip() {
		box.size = Vec(14.f, 14.f);
	}
	void draw(const DrawArgs& args) override;
	void onEnter(const EnterEvent& e) override { hovered = true; }
	void onLeave(const LeaveEvent& e) override { hovered = false; }
	void onDragStart(const DragStartEvent& e) override;
	void onDragMove(const DragMoveEvent& e) override;
	void onDragEnd(const DragEndEvent& e) override;
};

// Editor on the panel: it breaks long lines, scrolls with the cursor, and the Up and Down keys work.
struct PlacardEditor : ui::TextField {
	PlacardWidget* owner = nullptr;
	Module* module = nullptr;
	bool finished = false;
	int idle = 0;
	float scroll = 0.f;
	int lastCursor = -1;
	struct Row {
		int start, end, next;
	};
	std::vector<Row> rows;
	std::string rowsText;
	float rowsWidth = -1.f;

	static constexpr float SIZE = 13.f;
	static constexpr float LEADING = 17.f;
	static constexpr float PAD = 10.f;

	PlacardEditor() {
		multiline = true;
	}
	bool setFont(NVGcontext* vg) {
		placard::Style style;
		std::shared_ptr<window::Font> font = placardFont(style);
		if (!font || font->handle < 0)
			return false;
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, SIZE);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		return true;
	}
	// This font gives each character the same width, except for characters from a fallback font.
	float xOf(const Row& row, int position) {
		std::string part = text.substr(row.start, std::max(0, std::min(position, row.end) - row.start));
		placard::Style style;
		float x = 0.f;
		for (size_t i = 0; i < part.size();) {
			size_t n = placard::charBytes(part, i);
			x += placardMeasure(style, part.substr(i, n)) * SIZE;
			i += n;
		}
		return x;
	}
	void breakRows() {
		if (rowsText == text && rowsWidth == box.size.x && !rows.empty())
			return;
		rowsText = text;
		rowsWidth = box.size.x;
		rows.clear();
		const float room = std::max(box.size.x - 2.f * PAD, 20.f);
		placard::Style style;
		int start = 0, space = -1;
		float x = 0.f;
		for (int i = 0; i < (int) text.size();) {
			if (text[i] == '\n') {
				rows.push_back({start, i, i + 1});
				start = ++i;
				space = -1;
				x = 0.f;
				continue;
			}
			int n = placard::charBytes(text, i);
			float w = placardMeasure(style, text.substr(i, n)) * SIZE;
			if (x + w > room && i > start && text[i] != ' ') {
				int cut = space > start ? space : i;
				rows.push_back({start, cut, cut});
				start = cut;
				i = cut;
				space = -1;
				x = 0.f;
				continue;
			}
			x += w;
			if (text[i] == ' ')
				space = i + 1;
			i += n;
		}
		rows.push_back({start, (int) text.size(), (int) text.size() + 1});
	}
	int rowOf(int position) {
		for (size_t r = 0; r < rows.size(); ++r)
			if (position < rows[r].next)
				return r;
		return (int) rows.size() - 1;
	}
	int positionAt(int r, float x) {
		const Row& row = rows[math::clamp(r, 0, (int) rows.size() - 1)];
		int position = row.start;
		while (position < row.end) {
			int next = position + placard::charBytes(text, position);
			if (x < 0.5f * (xOf(row, position) + xOf(row, next)))
				break;
			position = next;
		}
		// The end of a row that continues is the same place as the start of the next row.
		if (position == row.next && position > row.start && row.next < (int) text.size())
			--position;
		return position;
	}
	int getTextPosition(math::Vec mousePos) override {
		breakRows();
		return positionAt((int) std::floor((mousePos.y - PAD + scroll) / LEADING), mousePos.x - PAD);
	}
	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS || e.action == GLFW_REPEAT) {
			if (e.key == GLFW_KEY_ESCAPE) {
				finished = true;
				e.consume(this);
				return;
			}
			if (e.key == GLFW_KEY_UP || e.key == GLFW_KEY_DOWN) {
				breakRows();
				int r = rowOf(cursor);
				int to = r + (e.key == GLFW_KEY_UP ? -1 : 1);
				if (to < 0)
					cursor = 0;
				else if (to >= (int) rows.size())
					cursor = text.size();
				else
					cursor = positionAt(to, xOf(rows[r], cursor));
				if (!(e.mods & GLFW_MOD_SHIFT))
					selection = cursor;
				e.consume(this);
				return;
			}
		}
		TextField::onSelectKey(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		scroll -= e.scrollDelta.y;
		e.consume(this);
	}
	void step() override;
	void draw(const DrawArgs& args) override {
		epDrawLcdBody(args.vg, box.size, module);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		breakRows();
		const float view = box.size.y - 2.f * PAD;
		if (cursor != lastCursor) {
			lastCursor = cursor;
			float y = rowOf(cursor) * LEADING;
			scroll = std::max(std::min(scroll, y), y + LEADING - view);
		}
		scroll = std::max(0.f, std::min(scroll, rows.size() * LEADING - view));

		const EpDisplayInk& ink = epDisplayInk(module);
		if (!setFont(vg))
			return;
		nvgSave(vg);
		nvgIntersectScissor(vg, 0.f, PAD - 2.f, box.size.x, view + 4.f);
		int from = std::min(cursor, selection), to = std::max(cursor, selection);
		placard::Style style;
		for (int r = 0; r < (int) rows.size(); ++r) {
			const Row& row = rows[r];
			float y = PAD + r * LEADING - scroll;
			if (y > box.size.y || y + LEADING < 0.f)
				continue;
			if (to > from && to > row.start && from < row.next) {
				float x0 = xOf(row, std::max(from, row.start));
				float x1 = xOf(row, to) + (to > row.end && row.next > row.end ? 5.f : 0.f);
				nvgBeginPath(vg);
				nvgRect(vg, PAD + x0, y, x1 - x0, LEADING);
				nvgFillColor(vg, ink.shade(0.42f));
				nvgFill(vg);
			}
			setFont(vg);
			nvgFillColor(vg, nvgLerpRGBA(ink.bright, nvgRGB(246, 247, 244), 0.6f));
			std::string part = text.substr(row.start, row.end - row.start);
			float x = PAD;
			for (size_t i = 0; i < part.size();) {
				size_t n = placard::charBytes(part, i);
				std::string c = part.substr(i, n);
				if (c != " ")
					nvgText(vg, x, y + 12.5f, c.c_str(), nullptr);
				x += placardMeasure(style, c) * SIZE;
				i += n;
			}
			if (rowOf(cursor) == r && std::fmod(system::getTime(), 1.0) < 0.6) {
				nvgBeginPath(vg);
				nvgRect(vg, PAD + xOf(row, cursor) - 0.7f, y + 1.f, 1.4f, LEADING - 2.f);
				nvgFillColor(vg, ink.bright);
				nvgFill(vg);
			}
		}
		nvgRestore(vg);
	}
};
constexpr float PlacardEditor::SIZE;
constexpr float PlacardEditor::LEADING;
constexpr float PlacardEditor::PAD;


struct PlacardWidget : EpModuleWidget {
	PlacardShow show;
	PlacardPanel* panelArt;
	PlacardView* view;
	PlacardCounter* counter;
	PlacardGrip* grip;
	app::PortWidget* jack = nullptr;
	std::vector<EpScrew*> screws;
	PlacardCaption* caption = nullptr;
	PlacardEditor* editor = nullptr;
	double nextPoll = 0.0;

	PlacardModule* placardModule() {
		return static_cast<PlacardModule*>(module);
	}

	PlacardWidget(PlacardModule* m) {
		setModule(m);
		box.size = Vec((m ? m->hp : 24) * RACK_GRID_WIDTH, RACK_GRID_HEIGHT);
		panelArt = new PlacardPanel;
		addChild(panelArt);
		view = new PlacardView;
		view->owner = this;
		view->box.pos = Vec(PLACARD_SIDE, PLACARD_TOP);
		addChild(view);
		counter = new PlacardCounter;
		counter->owner = this;
		counter->hide();
		addChild(counter);
		if (m) {
			jack = createInputCentered<EpInputJack>(Vec(24.f, PLACARD_JACK_Y), m, 0);
			addInput(jack);
			jack->hide();
		}
		epAddScrews(this);
		for (widget::Widget* child : children)
			if (EpScrew* screw = dynamic_cast<EpScrew*>(child))
				screws.push_back(screw);
		grip = new PlacardGrip;
		grip->owner = this;
		addChild(grip);
		arrange();
		if (m) {
			m->attached = true;
			m->uiThread = std::this_thread::get_id();
			system::createDirectories(asset::user("Placard"));
			m->poll();
			show.update(m);
		}
		else {
			const char* sample = "# Two voices, one clock\nThe bass leaves room for the **snare**.\n\n- Kick on the one\n> - Bass on the offbeat\n- Echo in *triplets*";
#ifdef PLACARD_SAMPLE_FILE
			std::string test;
			if (PlacardModule::readFile(PLACARD_SAMPLE_FILE, test))
				sample = strdup(test.c_str());
#endif
			placard::Settings plain;
			show.doc = placard::parse(sample, plain);
			show.revision = 1;
		}
	}

	~PlacardWidget() override {
		if (caption) {
			caption->owner = nullptr;
			caption->requestDelete();
		}
		if (module)
			placardModule()->attached = false;
	}

	// Puts all parts in place for the width of the panel.
	void arrange() {
		PlacardModule* m = placardModule();
		const bool strip = m && m->hasStrip();
		const float width = box.size.x;
		panelArt->box.size = box.size;
		view->box.size = Vec(width - 2.f * PLACARD_SIDE, (strip ? PLACARD_STRIP_BOTTOM : PLACARD_BOTTOM) - PLACARD_TOP);
		if (editor)
			editor->box = view->box;
		counter->box.size = Vec(std::min(52.f, width - 2.f * PLACARD_SIDE - 34.f), 20.f);
		counter->box.pos = Vec(width - PLACARD_SIDE - counter->box.size.x, PLACARD_JACK_Y - 10.f);
		counter->setVisible(strip);
		if (jack)
			jack->setVisible(strip);
		for (EpScrew* screw : screws)
			if (screw->box.pos.x > RACK_GRID_WIDTH)
				screw->box.pos.x = width - 2.f * RACK_GRID_WIDTH;
		grip->box.pos = box.size.minus(grip->box.size);
	}

	// Another module can be in the way. Then the panel gets as wide as it can.
	void changeWidth(int hp) {
		hp = math::clamp(hp, PLACARD_MIN_HP, PLACARD_MAX_HP);
		int now = (int) std::round(box.size.x / RACK_GRID_WIDTH);
		if (hp != now) {
			int step = hp > now ? -1 : 0;
			for (; hp != now; hp += step) {
				box.size.x = hp * RACK_GRID_WIDTH;
				if (!step || !APP->scene || !parent || APP->scene->rack->requestModulePos(this, box.pos))
					break;
			}
			box.size.x = hp * RACK_GRID_WIDTH;
			arrange();
		}
		placardModule()->hp = hp;
	}

	void step() override {
		EpModuleWidget::step();
		PlacardModule* m = placardModule();
		if (!m)
			return;
		if (system::getTime() >= nextPoll) {
			nextPoll = system::getTime() + 0.1;
			m->poll();
		}
		if (m->hp * RACK_GRID_WIDTH != box.size.x)
			changeWidth(m->hp);
		show.update(m);
		// One slide needs no jack.
		arrange();

		if (editor && editor->finished)
			closeEditor();
		if (m->pinned && !caption && APP->scene) {
			caption = new PlacardCaption;
			caption->owner = this;
			APP->scene->addChildAbove(caption, APP->scene->rackScroll);
		}
		else if (!m->pinned && caption) {
			caption->owner = nullptr;
			caption->requestDelete();
			caption = nullptr;
		}
	}

	void openEditor() {
		PlacardModule* m = placardModule();
		if (!m || editor)
			return;
		m->poll();
		editor = new PlacardEditor;
		editor->owner = this;
		editor->module = m;
		editor->box = view->box;
		editor->text = m->text;
		// The editor has all slides. It starts at the end of the slide that shows.
		const placard::Deck& deck = m->deck();
		int n = math::clamp(m->shownSlide(), 1, deck.count());
		const placard::Slide& slide = deck.slides[n - 1];
		size_t end = slide.offset + slide.text.size();
		while (n < deck.count() && end > slide.offset && (m->text[end - 1] == '\n' || m->text[end - 1] == '\r'))
			--end;
		editor->cursor = editor->selection = end;
		addChildBelow(editor, grip);
		APP->event->setSelectedWidget(editor);
	}

	void closeEditor() {
		PlacardModule* m = placardModule();
		std::string text = editor->text;
		size_t position = editor->cursor;
		if (APP->event->selectedWidget == editor)
			APP->event->setSelectedWidget(nullptr);
		editor->owner = nullptr;
		editor->requestDelete();
		editor = nullptr;
		if (text == m->text)
			return;
		auto* change = new history::ModuleChange;
		change->name = "edit Placard text";
		change->moduleId = m->id;
		change->oldModuleJ = toJson();
		{
			std::lock_guard<std::recursive_mutex> lock(m->mutex);
			m->changeText(text);
			if (m->cvSlide < 0)
				m->slide = std::min(m->deck().slideAt(position), placard::SLIDES_MAX);
		}
		m->poll();
		change->newModuleJ = toJson();
		APP->history->push(change);
	}

	void onDoubleClick(const DoubleClickEvent& e) override {
		openEditor();
		e.consume(this);
	}

	// Makes the file, if there is none, and shows its folder.
	static const char* showFileName() {
#if defined ARCH_MAC
		return "Show the text file in Finder";
#elif defined ARCH_WIN
		return "Show the text file in Explorer";
#else
		return "Show the folder of the text file";
#endif
	}
	void showFile() {
		PlacardModule* m = placardModule();
		std::string path = m->currentPath();
		if (!system::isFile(path) || (APP->patch->path.empty() && PlacardModule::isOld(path))) {
			std::ofstream file(path.c_str(), std::ios::binary | std::ios::trunc);
			file << m->text;
		}
		m->poll();
		system::openDirectory(system::getDirectory(path));
	}

	void appendContextMenu(ui::Menu* menu) override {
		PlacardModule* m = placardModule();
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Edit text", "double-click", [=]() { openEditor(); }));
		if (m->deck().count() > 1) {
			std::vector<std::string> names;
			for (int i = 0; i < m->deck().count() && i < placard::SLIDES_MAX; ++i) {
				const placard::Slide& slide = m->deck().slides[i];
				std::string name = slide.label;
				placard::Doc doc = placard::parse(slide.text, placard::Settings());
				for (size_t l = 0; l < doc.lines.size() && name.empty(); ++l)
					for (const placard::Run& run : doc.lines[l].runs)
						name += run.text;
				if (placard::charCount(name) > 32)
					name = placard::firstChars(name, 30) + "...";
				names.push_back(string::f("%d  ", i + 1) + name);
			}
			bool cable = m->cvSlide >= 0;
			menu->addChild(createSubmenuItem(cable ? "Slide (from the cable)" : "Slide", string::f("%d of %d", m->shownSlide(), m->deck().count()), [=](ui::Menu* menu) {
				for (size_t i = 0; i < names.size(); ++i)
					menu->addChild(createCheckMenuItem(names[i], "", [=]() { return m->shownSlide() == (int) i + 1; }, [=]() { m->slide = i + 1; }));
			}, cable));
		}
		menu->addChild(createMenuItem(showFileName(), system::getFilename(m->currentPath()), [=]() { showFile(); }));
		std::vector<std::string> numbers;
		for (int i = 1; i <= PLACARD_FILES; ++i)
			numbers.push_back(string::f("%d", i));
		menu->addChild(createIndexSubmenuItem("File number", numbers, [=]() { return m->fileNumber - 1; }, [=](int i) { m->fileNumber = i + 1; }));

		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createIndexPtrSubmenuItem("Font", fontNames(), &m->font));
		menu->addChild(createIndexPtrSubmenuItem("Auto-fit", FIT_NAMES, &m->autoFit));
		menu->addChild(choices("Text size", " px", {10, 12, 14, 16, 18, 20, 24, 28, 32, 36, 42, 48, 60, 72, 96, 120}, &m->size));
		menu->addChild(createIndexPtrSubmenuItem("Align", ALIGN_NAMES, &m->align));
		menu->addChild(createIndexPtrSubmenuItem("Vertical position", VERTICAL_NAMES, &m->vertical));

		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createIndexPtrSubmenuItem("Transition", TRANSITION_NAMES, &m->transition));
		menu->addChild(choices("Typewriter speed", " characters per second", {15, 25, 35, 45, 60, 90, 120, 200}, &m->typeSpeed));

		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Pin to screen", "", &m->pinned));
		menu->addChild(createIndexPtrSubmenuItem("Pinned: place", PLACE_NAMES, &m->pinPlace));
		menu->addChild(choices("Pinned: width", "% of the window", {25, 33, 40, 50, 60, 70, 80, 90, 100}, &m->pinWidth));
		menu->addChild(choices("Pinned: text size", "% of the window height", {1, 2, 3, 4, 5, 6, 8, 10, 12, 15}, &m->pinSize));

		menu->addChild(new ui::MenuSeparator);
		m->addPanelThemeMenu(menu);
		m->addDisplayColorMenu(menu);
	}

	static ui::MenuItem* choices(std::string name, std::string unit, std::vector<int> values, int* field) {
		return createSubmenuItem(name, string::f("%d", *field), [=](ui::Menu* menu) {
			for (int value : values)
				menu->addChild(createCheckMenuItem(string::f("%d", value) + unit, "", [=]() { return *field == value; }, [=]() { *field = value; }));
		});
	}
};


void PlacardEditor::step() {
	TextField::step();
	// A click on another place ends the edit. The context menu of the editor does not.
	bool menuOpen = false;
	for (widget::Widget* w : APP->scene->children)
		menuOpen = menuOpen || (w->isVisible() && dynamic_cast<ui::MenuOverlay*>(w));  // the hidden module browser is one too
	idle = APP->event->selectedWidget == this || menuOpen ? 0 : idle + 1;
	if (idle > 3)
		finished = true;
}


void PlacardPanel::drawArtwork(const DrawArgs& args, const EpPanelColors& colors) {
	NVGcontext* vg = args.vg;
	PlacardWidget* owner = getAncestorOfType<PlacardWidget>();
	PlacardModule* m = owner->placardModule();
	if (!epDarkPanel(m)) {
		nvgBeginPath(vg);
		nvgRect(vg, 0.f, 0.f, box.size.x, box.size.y);
		nvgFillColor(vg, colors.background);
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f);
		nvgStrokeColor(vg, nvgRGBAf(0.5f, 0.5f, 0.5f, 0.5f));  // as Rack draws it on the other panels
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
	}
	std::shared_ptr<window::Font> font = epFont();
	if (!font || font->handle < 0)
		return;
	nvgFontFaceId(vg, font->handle);
	nvgTextLetterSpacing(vg, 0.f);
	nvgFillColor(vg, colors.label);
	nvgFontSize(vg, 15.f);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgText(vg, box.size.x / 2.f, 20.f, "placard", nullptr);
	if (m && m->hasStrip() && box.size.x >= 9 * RACK_GRID_WIDTH) {
		nvgFontSize(vg, 11.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, 42.f, PLACARD_JACK_Y, "SLIDE", nullptr);
	}
}


void PlacardCounter::draw(const DrawArgs& args) {
	epDrawLcdBody(args.vg, box.size, owner->module);
}

void PlacardCounter::drawLayer(const DrawArgs& args, int layer) {
	PlacardModule* m = owner->placardModule();
	std::shared_ptr<window::Font> font = epFont();
	if (layer != 1 || !m || !font || font->handle < 0)
		return;
	NVGcontext* vg = args.vg;
	nvgFontFaceId(vg, font->handle);
	nvgFontSize(vg, 11.f);
	nvgTextLetterSpacing(vg, 0.f);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, epDisplayInk(m).bright);
	nvgText(vg, box.size.x / 2.f, box.size.y / 2.f, string::f("%d/%d", m->shownSlide(), m->deck().count()).c_str(), nullptr);
}


// Two lines across the corner.
void PlacardGrip::draw(const DrawArgs& args) {
	nvgBeginPath(args.vg);
	for (float d : {4.f, 8.f}) {
		nvgMoveTo(args.vg, box.size.x - 3.f, box.size.y - 3.f - d);
		nvgLineTo(args.vg, box.size.x - 3.f - d, box.size.y - 3.f);
	}
	nvgStrokeWidth(args.vg, 1.2f);
	nvgStrokeColor(args.vg, placardAlpha(epPanelColors(epDarkPanel(owner->module)).label, hovered || dragging ? 1.f : 0.5f));
	nvgStroke(args.vg);
}

void PlacardGrip::onDragStart(const DragStartEvent& e) {
	if (e.button != GLFW_MOUSE_BUTTON_LEFT || !owner->module || settings::lockModules)
		return;
	startMouse = APP->scene->rack->getMousePos().x;
	startHp = owner->placardModule()->hp;
	dragging = true;
}

void PlacardGrip::onDragMove(const DragMoveEvent& e) {
	if (!dragging)
		return;
	float moved = APP->scene->rack->getMousePos().x - startMouse;
	owner->changeWidth(startHp + (int) std::round(moved / RACK_GRID_WIDTH));
}

// Only the width: Undo of a resize must not bring back an old text.
struct PlacardResize : history::ModuleAction {
	int oldHp = 0, newHp = 0;
	void apply(int hp) {
		PlacardWidget* w = dynamic_cast<PlacardWidget*>(APP->scene->rack->getModule(moduleId));
		if (w)
			w->changeWidth(hp);
	}
	void undo() override { apply(oldHp); }
	void redo() override { apply(newHp); }
};

void PlacardGrip::onDragEnd(const DragEndEvent& e) {
	if (!dragging)
		return;
	dragging = false;
	int hp = owner->placardModule()->hp;
	if (hp == startHp)
		return;
	auto* change = new PlacardResize;
	change->name = "resize Placard";
	change->moduleId = owner->module->id;
	change->oldHp = startHp;
	change->newHp = hp;
	APP->history->push(change);
}


float PlacardView::sizeForAll(PlacardModule* m, Vec room) {
	const placard::Settings& now = owner->show.settings;
	if (allText == m->text && allRoom.equals(room) && allSettings.font == now.font && allSettings.align == now.align)
		return allSize;
	std::vector<placard::Doc> docs;
	for (int i = 1; i <= m->deck().count(); ++i)
		docs.push_back(placard::parse(m->deck().text(i), now));
	allSize = placard::fitAll(docs, room.x, room.y, PLACARD_FIT_LOW, PLACARD_FIT_HIGH, placardMeasure);
	allText = m->text;
	allRoom = room;
	allSettings = now;
	return allSize;
}

void PlacardView::draw(const DrawArgs& args) {
	epDrawLcdBody(args.vg, box.size, owner->module, PlacardInk(owner->module, owner->show.doc.background).background);
}

void PlacardView::drawLayer(const DrawArgs& args, int layer) {
	if (layer == 1 && !owner->editor)
		drawText(args.vg);
}

void PlacardView::drawText(NVGcontext* vg) {
	PlacardModule* m = owner->placardModule();
	PlacardShow& show = owner->show;
	const PlacardInk ink(m, show.doc.background);
	if (show.doc.background >= 0) {
		// A display with a color gives light too. Thus dark letters stay clear when the room brightness is low.
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.5f);
		nvgFillColor(vg, ink.background);
		nvgFill(vg);
	}
	const float width = box.size.x - 2.f * PLACARD_MARGIN;
	const float height = box.size.y - 2.f * PLACARD_MARGIN;
	const Vec room(width, height);
	if (m && m->text.empty() && show.start < 0.0) {
		static const placard::Doc hint = placard::parse("Double-click to write here.\nOr let an agent write the text file.", placard::Settings());
		placard::Page small = placard::layout(hint, width, 12.f, placardMeasure);
		PlacardInk faint = ink;
		faint.body = epDisplayInk(m).dim;
		nvgSave(vg);
		nvgIntersectScissor(vg, 1.f, 1.f, box.size.x - 2.f, box.size.y - 2.f);
		nvgTranslate(vg, PLACARD_MARGIN, PLACARD_MARGIN);
		placardDraw(vg, small, faint, PlacardReveal(), 0.f, width);
		nvgRestore(vg);
		return;
	}

	const int fit = m ? m->autoFit : FIT_EACH;
	const float all = fit == FIT_ALL ? sizeForAll(m, room) : 0.f;
	if (revision != show.revision || !pageSize.equals(room) || pageFit != fit || pageAll != all) {
		auto make = [&](const placard::Doc& doc) {
			if (fit == FIT_EACH)
				return placard::fit(doc, width, height, PLACARD_FIT_LOW, PLACARD_FIT_HIGH, placardMeasure);
			return placard::layout(doc, width, fit == FIT_ALL ? all : m->size, placardMeasure);
		};
		if (revision != show.revision && show.start >= 0.0)
			oldPage = make(show.oldDoc);
		page = make(show.doc);
		revision = show.revision;
		pageSize = room;
		pageFit = fit;
		pageAll = all;
	}

	const bool middle = m && m->vertical == 1;
	auto drawPage = [&](const placard::Page& p, const PlacardReveal& reveal) {
		nvgSave(vg);
		nvgIntersectScissor(vg, 1.f, 1.f, box.size.x - 2.f, box.size.y - 2.f);
		nvgTranslate(vg, PLACARD_MARGIN, PLACARD_MARGIN + (middle ? std::max(0.f, 0.5f * (height - p.height)) : 0.f));
		placardDraw(vg, p, ink, reveal, 0.f, width);
		nvgRestore(vg);
	};
	PlacardReveal reveal;
	float oldAlpha = 0.f;
	if (m && show.reveal(m, page, reveal, oldAlpha)) {
		PlacardReveal old;
		old.alpha = oldAlpha;
		drawPage(oldPage, old);
	}
	drawPage(page, reveal);

	// Text that is too long at a fixed size: three marks at the bottom.
	if (page.height > height + 1.f) {
		nvgBeginPath(vg);
		for (int i = -1; i <= 1; ++i)
			nvgRect(vg, box.size.x * 0.5f + i * 7.f - 1.5f, box.size.y - 7.f, 3.f, 3.f);
		nvgFillColor(vg, ink.ink);
		nvgFill(vg);
	}
}


PlacardCaption::~PlacardCaption() {
	if (owner)
		owner->caption = nullptr;
}

static void placardEnds(const placard::Page& page, float& left, float& right) {
	left = INFINITY;
	right = -INFINITY;
	for (const placard::Piece& piece : page.pieces) {
		left = std::min(left, piece.x);
		right = std::max(right, piece.x + piece.width);
	}
	for (const placard::Mark& mark : page.marks) {
		if (mark.kind == placard::Mark::BULLET)
			left = std::min(left, mark.x);
	}
	if (left > right)
		left = right = 0.f;
}

void PlacardCaption::step() {
	OpaqueWidget::step();
	if (!owner)
		return;
	PlacardModule* m = owner->placardModule();
	PlacardShow& show = owner->show;
	const Vec window = APP->scene->box.size;
	const float px = std::max(8.f, window.y * m->pinSize / 100.f);
	const float pad = px * 0.7f;
	const Vec wanted(window.x * m->pinWidth / 100.f - 2.f * pad, px);
	if (revision != show.revision || !pageSize.equals(wanted)) {
		auto make = [&](const placard::Doc& doc) {
			return placard::fit(doc, std::max(wanted.x, 40.f), window.y * 0.8f, 6.f, px, placardMeasure);
		};
		if (revision != show.revision && show.start >= 0.0) {
			oldPage = make(show.oldDoc);
			placardEnds(oldPage, oldLeft, oldRight);
		}
		page = make(show.doc);
		placardEnds(page, left, right);
		revision = show.revision;
		pageSize = wanted;
	}
	visible = !page.pieces.empty() || show.start >= 0.0;
	// When all of the text changes, the box keeps the old size until the old text is gone.
	bool old = show.start >= 0.0 && m->transition == TRANSITION_FADE && show.same == 0 && !oldPage.pieces.empty()
		&& (page.pieces.empty() || system::getTime() - show.start < 0.5 * PLACARD_FADE_SECONDS);
	float width = old ? oldRight - oldLeft : right - left;
	box.size = Vec(width + 2.f * pad, (old ? oldPage : page).height + 1.4f * pad);

	float top = APP->scene->menuBar && APP->scene->menuBar->isVisible() ? APP->scene->menuBar->box.size.y : 0.f;
	float gap = window.y * 0.03f;
	Vec low(gap, top + gap), high = window.minus(box.size).minus(Vec(gap, gap)), mid = low.plus(high).div(2.f);
	switch (m->pinPlace) {
		case PLACE_BOTTOM: box.pos = Vec(mid.x, high.y); break;
		case PLACE_TOP: box.pos = Vec(mid.x, low.y); break;
		case PLACE_MIDDLE: box.pos = mid; break;
		case PLACE_BOTTOM_LEFT: box.pos = Vec(low.x, high.y); break;
		case PLACE_BOTTOM_RIGHT: box.pos = high; break;
		case PLACE_TOP_LEFT: box.pos = low; break;
		case PLACE_TOP_RIGHT: box.pos = Vec(high.x, low.y); break;
		default:
			box.pos = Vec(m->pinX * window.x, m->pinY * window.y).minus(box.size.div(2.f));
			box.pos.x = std::max(0.f, std::min(box.pos.x, window.x - box.size.x));
			box.pos.y = std::max(top, std::min(box.pos.y, window.y - box.size.y));
	}
}

void PlacardCaption::draw(const DrawArgs& args) {
	if (!owner)
		return;
	NVGcontext* vg = args.vg;
	PlacardModule* m = owner->placardModule();
	PlacardShow& show = owner->show;
	const PlacardInk ink(m, show.doc.background);
	PlacardReveal reveal;
	float oldAlpha = 0.f;
	bool old = show.reveal(m, page, reveal, oldAlpha);
	// The box itself fades only when the caption comes or goes.
	float boxAlpha = 1.f;
	if (old && page.pieces.empty())
		boxAlpha = oldAlpha;
	else if (old && oldPage.pieces.empty())
		boxAlpha = reveal.alpha;
	else if (page.pieces.empty())
		boxAlpha = 0.f;
	float pad = std::max(8.f, APP->scene->box.size.y * m->pinSize / 100.f) * 0.7f;
	nvgBeginPath(vg);
	nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 4.f);
	nvgFillColor(vg, placardAlpha(ink.background, 0.96f * boxAlpha));
	nvgFill(vg);
	nvgStrokeWidth(vg, 1.f);
	nvgStrokeColor(vg, placardAlpha(epPanelColors(true).lcdBorder, 0.7f * boxAlpha));
	nvgStroke(vg);
	auto drawPage = [&](const placard::Page& p, const PlacardReveal& r, float from, float to) {
		nvgSave(vg);
		nvgIntersectScissor(vg, 0.f, 0.f, box.size.x, box.size.y);
		nvgTranslate(vg, pad - from, 0.7f * pad);
		placardDraw(vg, p, ink, r, from, to);
		nvgRestore(vg);
	};
	if (old) {
		PlacardReveal r;
		r.alpha = oldAlpha;
		drawPage(oldPage, r, oldLeft, oldRight);
	}
	drawPage(page, reveal, left, right);
}

void PlacardCaption::onButton(const ButtonEvent& e) {
	OpaqueWidget::onButton(e);
	if (owner && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_RIGHT) {
		owner->createContextMenu();
		e.consume(this);
	}
}

void PlacardCaption::onDragStart(const DragStartEvent& e) {
	dragging = owner && e.button == GLFW_MOUSE_BUTTON_LEFT;
}

void PlacardCaption::onDragMove(const DragMoveEvent& e) {
	if (!dragging || !owner)
		return;
	PlacardModule* m = owner->placardModule();
	const Vec window = APP->scene->box.size;
	if (m->pinPlace != PLACE_FREE || window.x <= 0.f || window.y <= 0.f) {
		Vec center = box.getCenter();
		m->pinX = center.x / window.x;
		m->pinY = center.y / window.y;
		m->pinPlace = PLACE_FREE;
	}
	m->pinX = math::clamp(m->pinX + e.mouseDelta.x / window.x, 0.f, 1.f);
	m->pinY = math::clamp(m->pinY + e.mouseDelta.y / window.y, 0.f, 1.f);
}

void PlacardCaption::onDragEnd(const DragEndEvent& e) {
	dragging = false;
}


Model* modelPlacard = createModel<PlacardModule, PlacardWidget>("Placard");
