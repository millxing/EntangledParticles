#pragma once
// Text engine of Placard: reads the marks in the text, breaks the lines, and finds the largest size that fits.
// No Rack code here, so that a test can run it alone.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace placard {

// The first font is the font of all Entangled Particles panels. Placard.cpp has the files and the sizes.
static const char* const FONT_NAMES[] = {"Mono", "Sans", "Condensed", "Clear", "Serif", "Display"};
static const int FONT_COUNT = 6;
// Mono has no bold of its own. A heading in it stands out by size and color, as the titles of the panels do.
static const bool FONT_BOLD_HEADING[] = {false, true, true, true, true, true};

enum Align { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };

struct Style {
	int font = 0;
	bool bold = false;
	bool italic = false;
	bool underline = false;
	bool heading = false;
	float size = 1.f;     // relative to the text size of the module
	int color = -1;       // 0xRRGGBB, or -1 for the color of the theme

	bool operator==(const Style& o) const {
		return font == o.font && bold == o.bold && italic == o.italic && underline == o.underline && heading == o.heading && size == o.size && color == o.color;
	}
};

struct Run {
	std::string text;
	Style style;
};

struct Line {
	enum Kind { TEXT, BLANK, RULE };
	Kind kind = TEXT;
	int level = 0;          // nesting of a list item
	bool bullet = false;
	std::string number;     // "1." for a numbered item
	bool heading = false;
	bool current = false;   // the line has a highlight
	int align = ALIGN_LEFT;
	Style style;            // style at the start of the line
	std::vector<Run> runs;
	std::string source;     // to see which lines a new text has in common with the old text
};

struct Doc {
	std::vector<Line> lines;
	int background = -1;    // 0xRRGGBB, or -1 for the theme
};

// Number of bytes of the UTF-8 character at `i`. A broken character counts as one byte.
inline size_t charBytes(const std::string& s, size_t i) {
	unsigned char c = s[i];
	size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
	if (i + n > s.size())
		return 1;
	for (size_t k = 1; k < n; ++k)
		if (((unsigned char) s[i + k] & 0xC0) != 0x80)
			return 1;
	return n;
}

inline int charCount(const std::string& s) {
	int n = 0;
	for (size_t i = 0; i < s.size(); i += charBytes(s, i))
		++n;
	return n;
}

// The first `count` characters.
inline std::string firstChars(const std::string& s, int count) {
	size_t i = 0;
	while (count-- > 0 && i < s.size())
		i += charBytes(s, i);
	return s.substr(0, i);
}

// Number of bytes of the correct UTF-8 character at `i`, or 0 if there is none. This is as strict as the JSON library
// of Rack. A NUL character counts as not correct, because Rack cannot load a patch that has one in a text.
inline size_t validBytes(const std::string& s, size_t i) {
	const unsigned char c = s[i];
	if (c == 0)
		return 0;
	if (c < 0x80)
		return 1;
	const size_t n = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
	if (!n || i + n > s.size())
		return 0;
	uint32_t value = c & (0xFF >> (n + 1));
	for (size_t k = 1; k < n; ++k) {
		const unsigned char next = s[i + k];
		if ((next & 0xC0) != 0x80)
			return 0;
		value = (value << 6) | (next & 0x3F);
	}
	if ((n == 3 && value < 0x800) || (n == 4 && value < 0x10000) || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
		return 0;
	return n;
}

// Makes a text safe for the module: correct UTF-8, no NUL character, and `limit` bytes at most (the cut is between two
// characters). The patch file is JSON. If a text has other bytes, Rack writes a patch file that stops in the middle, and
// the patch is lost. A text file from an old editor can have such bytes. A byte that is not UTF-8 is read as Latin-1,
// so that an accent stays an accent. A byte with no meaning there gives "?".
inline std::string cleanText(const std::string& raw, size_t limit) {
	size_t i = 0;
	// The mark that some editors put at the start of a file.
	if (raw.compare(0, 3, "\xEF\xBB\xBF") == 0)
		i = 3;
	else if (raw.compare(0, 2, "\xFF\xFE") == 0 || raw.compare(0, 2, "\xFE\xFF") == 0)
		i = 2;
	std::string out;
	out.reserve(std::min(raw.size(), limit));
	while (i < raw.size()) {
		const unsigned char c = raw[i];
		size_t n = validBytes(raw, i);
		std::string next;
		if (n)
			next = raw.substr(i, n);
		else {
			n = 1;
			if (c >= 0xA0) {
				next += (char) (0xC0 | (c >> 6));
				next += (char) (0x80 | (c & 0x3F));
			}
			else if (c != 0)
				next = "?";
		}
		if (out.size() + next.size() > limit)
			break;
		out += next;
		i += n;
	}
	return out;
}

inline std::string lower(std::string s) {
	for (char& c : s)
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
	return s;
}

inline bool isWord(char c) {
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (unsigned char) c >= 0x80;
}

// "#f80", "#ff8800" or a common name. Gives -1 if it is not a color.
inline int parseColor(const std::string& text) {
	static const struct { const char* name; int rgb; } NAMES[] = {
		// The display colors of the plugin, then more colors that are as light as these on a dark display.
		{"green", 0x8fe3a0}, {"amber", 0xffb040}, {"cyan", 0x60dcff}, {"magenta", 0xff6edc}, {"white", 0xebebeb}, {"red", 0xff5a50},
		{"yellow", 0xffe066}, {"orange", 0xff9350}, {"blue", 0x6fb6ff}, {"purple", 0xb79cff}, {"pink", 0xff9ec4}, {"gray", 0x808883}, {"black", 0x000000}};
	std::string s = lower(text);
	for (const auto& n : NAMES)
		if (s == n.name)
			return n.rgb;
	if (s.empty() || s[0] != '#' || (s.size() != 4 && s.size() != 7))
		return -1;
	int rgb = 0;
	for (size_t i = 1; i < s.size(); ++i) {
		char c = s[i];
		int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
		if (digit < 0)
			return -1;
		rgb = rgb * 16 + digit;
		if (s.size() == 4)
			rgb = rgb * 16 + digit;
	}
	return rgb;
}

struct Settings {
	int font = 0;
	float size = 24.f;
	int align = ALIGN_LEFT;
};

struct Parser {
	const Settings& settings;
	Style base;       // what `{...}` on a line of its own sets for the lines after it
	int align;
	Doc doc;

	Parser(const Settings& s) : settings(s) {
		resetBase();
	}

	void resetBase() {
		base = Style();
		base.font = settings.font;
		align = settings.align;
	}

	// Reads a `{key=value ...}` tag at `i`. A tag with an error stays in the text, so that you can see it.
	// `reset` is the style that `{/}` goes back to. On success, `i` is after the tag.
	bool readTag(const std::string& s, size_t& i, Style& style, int& lineAlign, const Style& reset, int resetAlign) {
		size_t end = s.find('}', i);
		if (s[i] != '{' || end == std::string::npos)
			return false;
		std::string body = s.substr(i + 1, end - i - 1);
		if (body == "/") {
			style = reset;
			lineAlign = resetAlign;
			i = end + 1;
			return true;
		}
		Style next = style;
		int nextAlign = lineAlign;
		int background = doc.background;
		size_t p = 0;
		int found = 0;
		while (p < body.size()) {
			if (body[p] == ' ' || body[p] == ',') {
				++p;
				continue;
			}
			size_t stop = body.find_first_of(" ,", p);
			if (stop == std::string::npos)
				stop = body.size();
			std::string item = body.substr(p, stop - p);
			p = stop;
			size_t eq = item.find('=');
			if (eq == std::string::npos)
				return false;
			std::string key = lower(item.substr(0, eq));
			std::string value = lower(item.substr(eq + 1));
			if (key == "color" || key == "background") {
				int rgb = parseColor(value);
				if (rgb < 0)
					return false;
				(key == "color" ? next.color : background) = rgb;
			}
			else if (key == "font") {
				int font = -1;
				for (int f = 0; f < FONT_COUNT; ++f)
					if (value == lower(FONT_NAMES[f]))
						font = f;
				if (font < 0)
					return false;
				next.font = font;
			}
			else if (key == "size") {
				char* tail = nullptr;
				float number = std::strtof(value.c_str(), &tail);
				bool percent = tail && *tail == '%';
				if (tail == value.c_str() || (*tail && std::string(tail) != "%") || !(number > 0.f))
					return false;
				float size = percent ? number / 100.f : number / settings.size;
				next.size = std::max(0.2f, std::min(size, 10.f));
			}
			else if (key == "align") {
				if (value == "left")
					nextAlign = ALIGN_LEFT;
				else if (value == "center")
					nextAlign = ALIGN_CENTER;
				else if (value == "right")
					nextAlign = ALIGN_RIGHT;
				else
					return false;
			}
			else
				return false;
			++found;
		}
		if (!found)
			return false;
		style = next;
		lineAlign = nextAlign;
		doc.background = background;
		i = end + 1;
		return true;
	}

	static bool startsWith(const std::string& s, size_t i, const char* what) {
		return s.compare(i, std::char_traits<char>::length(what), what) == 0;
	}

	// True if a closing mark (`stars` asterisks) comes later in the line.
	static bool closes(const std::string& s, size_t i, int stars) {
		for (; i < s.size(); ++i) {
			if (s[i] == '\\') {
				++i;
				continue;
			}
			if (s[i] != '*')
				continue;
			size_t n = 1;
			while (i + n < s.size() && s[i + n] == '*')
				++n;
			bool after = i > 0 && s[i - 1] != ' ';
			if (after && ((int) n == stars || n == 3))
				return true;
			i += n - 1;
		}
		return false;
	}

	// Splits one source line at each <br>, and reads the marks in it.
	void inlineMarks(Line line, const std::string& s, size_t i) {
		Style style = line.style;
		const Style start = style;
		const int startAlign = align;
		bool bold = false, italic = false;  // from asterisks
		std::string text;
		auto flush = [&]() {
			if (text.empty())
				return;
			Run run;
			run.text = text;
			run.style = style;
			run.style.bold = style.bold || bold;
			run.style.italic = style.italic || italic;
			line.runs.push_back(run);
			text.clear();
		};
		while (i < s.size()) {
			char c = s[i];
			if (c == '\\' && i + 1 < s.size() && std::string("\\*{}<>#-").find(s[i + 1]) != std::string::npos) {
				text += s[i + 1];
				i += 2;
				continue;
			}
			if (c == '*') {
				int n = 1;
				while (i + n < s.size() && s[i + n] == '*')
					++n;
				bool spaceBefore = i == 0 || s[i - 1] == ' ';
				bool spaceAfter = i + n >= s.size() || s[i + n] == ' ';
				bool wordBefore = i > 0 && isWord(s[i - 1]);
				bool isBold = n == 2 || n == 3, isItalic = n == 1 || n == 3;
				if (n <= 3 && !spaceBefore && (!isBold || bold) && (!isItalic || italic)) {
					flush();
					if (isBold) bold = false;
					if (isItalic) italic = false;
					i += n;
					continue;
				}
				if (n <= 3 && !spaceAfter && !wordBefore && !(isBold && bold) && !(isItalic && italic) && closes(s, i + n, n)) {
					flush();
					if (isBold) bold = true;
					if (isItalic) italic = true;
					i += n;
					continue;
				}
				text.append(n, '*');
				i += n;
				continue;
			}
			if (c == '{') {
				size_t j = i;
				Style next = style;
				int nextAlign = line.align;
				if (readTag(s, j, next, nextAlign, start, startAlign)) {
					flush();
					style = next;
					line.align = nextAlign;
					i = j;
					continue;
				}
			}
			if (c == '<') {
				static const struct { const char* tag; bool Style::*field; bool value; } TAGS[] = {
					{"<b>", &Style::bold, true}, {"</b>", &Style::bold, false},
					{"<i>", &Style::italic, true}, {"</i>", &Style::italic, false},
					{"<u>", &Style::underline, true}, {"</u>", &Style::underline, false}};
				bool found = false;
				for (const auto& t : TAGS) {
					if (!startsWith(s, i, t.tag))
						continue;
					flush();
					style.*t.field = t.value;
					i += std::char_traits<char>::length(t.tag);
					found = true;
					break;
				}
				if (found)
					continue;
				size_t br = startsWith(s, i, "<br>") ? 4 : startsWith(s, i, "<br/>") ? 5 : 0;
				if (br) {
					flush();
					doc.lines.push_back(line);
					// The next part keeps the indent of a list item, but it gets no second bullet.
					line.runs.clear();
					if (line.bullet || !line.number.empty())
						line.level++;
					line.bullet = false;
					line.number.clear();
					i += br;
					continue;
				}
			}
			text += c;
			++i;
		}
		flush();
		doc.lines.push_back(line);
	}

	void sourceLine(const std::string& raw) {
		std::string s = raw;
		for (size_t t = s.find('\t'); t != std::string::npos; t = s.find('\t'))
			s.replace(t, 1, "  ");
		while (!s.empty() && (s.back() == ' ' || s.back() == '\r'))
			s.pop_back();

		Line line;
		line.source = s;
		line.align = align;
		line.style = base;

		// "> " puts the highlight on the line.
		size_t i = 0;
		if (startsWith(s, 0, "> ")) {
			line.current = true;
			i = 2;
		}
		size_t indent = i;
		while (i < s.size() && s[i] == ' ')
			++i;
		int spaces = i - indent;
		if (i >= s.size()) {
			line.kind = Line::BLANK;
			doc.lines.push_back(line);
			return;
		}

		// A tag on a line of its own is for all lines after it.
		if (s[i] == '{') {
			Style next = base;
			int nextAlign = align;
			size_t j = i;
			Style plain;
			plain.font = settings.font;
			int keep = doc.background;
			bool ok = true;
			while (ok && j < s.size()) {
				if (s[j] == ' ')
					++j;
				else
					ok = readTag(s, j, next, nextAlign, plain, settings.align);
			}
			if (ok) {
				base = next;
				align = nextAlign;
				return;
			}
			doc.background = keep;
		}

		if (s.size() - i >= 3 && s.find_first_not_of('-', i) == std::string::npos) {
			line.kind = Line::RULE;
			doc.lines.push_back(line);
			return;
		}

		size_t hashes = 0;
		while (i + hashes < s.size() && s[i + hashes] == '#')
			++hashes;
		size_t digits = 0;
		while (i + digits < s.size() && s[i + digits] >= '0' && s[i + digits] <= '9')
			++digits;
		if (hashes >= 1 && hashes <= 3 && i + hashes < s.size() && s[i + hashes] == ' ') {
			static const float SCALE[] = {1.6f, 1.3f, 1.f};
			line.heading = true;
			line.style.bold = FONT_BOLD_HEADING[line.style.font];
			line.style.heading = true;
			line.style.size *= SCALE[hashes - 1];
			i += hashes + 1;
		}
		else if ((s[i] == '-' || s[i] == '*') && i + 1 < s.size() && s[i + 1] == ' ') {
			line.bullet = true;
			line.level = spaces / 2;
			i += 2;
		}
		else if (startsWith(s, i, "\xE2\x80\xA2")) {  // a bullet character that was pasted
			line.bullet = true;
			line.level = spaces / 2;
			i += 3;
		}
		else if (digits >= 1 && digits <= 3 && i + digits + 1 < s.size() && (s[i + digits] == '.' || s[i + digits] == ')') && s[i + digits + 1] == ' ') {
			line.number = s.substr(i, digits + 1);
			line.level = spaces / 2;
			i += digits + 2;
		}
		else
			i = indent;  // spaces at the start of a plain line stay
		while ((line.heading || line.bullet || !line.number.empty()) && i < s.size() && s[i] == ' ')
			++i;
		inlineMarks(line, s, i);
	}
};

inline Doc parse(const std::string& text, const Settings& settings) {
	Parser parser(settings);
	size_t start = 0;
	while (start < text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		parser.sourceLine(text.substr(start, end - start));
		start = end + 1;
	}
	// Empty lines at the end only make the text smaller.
	auto& lines = parser.doc.lines;
	while (!lines.empty() && lines.back().kind == Line::BLANK)
		lines.pop_back();
	return parser.doc;
}

// How many lines at the start are the same in both texts. The highlight does not count.
inline size_t sameLines(const Doc& a, const Doc& b) {
	auto plain = [](const Line& l) { return l.current ? l.source.substr(2) : l.source; };
	size_t n = 0;
	while (n < a.lines.size() && n < b.lines.size() && plain(a.lines[n]) == plain(b.lines[n]))
		++n;
	return n;
}

// A text can have more than one slide. A line that starts with "===" begins the next slide. The rest of that line is a
// label: "=== chorus". If only tags come before the first "===", they are for all slides and are not a slide.
struct Slide {
	std::string text;
	std::string label;
	size_t offset = 0;  // where the slide starts in the full text
};
struct Deck {
	std::string common;
	std::vector<Slide> slides;

	int count() const {
		return (int) slides.size();
	}
	// Slide 1 is the first. 0 is an empty page. After the last slide, the last slide stays.
	std::string text(int number) const {
		if (number <= 0 || slides.empty())
			return "";
		return common + slides[std::min(number, count()) - 1].text;
	}
	int slideAt(size_t position) const {
		int n = 1;
		for (int i = 0; i < count(); ++i)
			if (slides[i].offset <= position)
				n = i + 1;
		return n;
	}
};

inline Deck split(const std::string& text) {
	Deck deck;
	Slide slide;
	bool separated = false;
	size_t start = 0;
	auto finish = [&](size_t end) {
		slide.text = text.substr(slide.offset, end - slide.offset);
		deck.slides.push_back(slide);
	};
	while (start < text.size()) {
		size_t end = text.find('\n', start);
		size_t next = end == std::string::npos ? text.size() : end + 1;
		if (text.compare(start, 3, "===") == 0) {
			finish(start);
			separated = true;
			slide = Slide();
			slide.label = text.substr(start, (end == std::string::npos ? text.size() : end) - start);
			slide.label.erase(0, std::min(slide.label.find_first_not_of("= "), slide.label.size()));
			while (!slide.label.empty() && (slide.label.back() == '\r' || slide.label.back() == ' ' || slide.label.back() == '='))
				slide.label.pop_back();
			// Empty lines below the separator are only there to make the file easy to read.
			slide.offset = next;
			while (slide.offset < text.size() && (text[slide.offset] == '\n' || text[slide.offset] == '\r'))
				++slide.offset;
			next = slide.offset;
		}
		start = next;
	}
	finish(text.size());
	if (separated) {
		const std::string& first = deck.slides[0].text;
		Doc doc = parse(first, Settings());
		bool tags = first.find('{') != std::string::npos && doc.lines.empty();
		// A file can also start with "===": then nothing comes before slide 1.
		if (tags || first.find_first_not_of(" \r\n") == std::string::npos) {
			if (tags)
				deck.common = first;
			deck.slides.erase(deck.slides.begin());
		}
	}
	return deck;
}

// SLIDE input: 0.1 V for each slide. `now` is the slide that shows: a small error of the voltage does not change it.
static const int SLIDES_MAX = 100;
inline int slideOfVolts(float volts, int now) {
	float position = volts * 10.f;
	if (!(position > -1e6f && position < 1e6f))
		return std::max(now, 0);
	if (now >= 0 && std::fabs(position - now) <= 0.6f)
		return now;
	return std::max(0, std::min((int) std::floor(position + 0.5f), SLIDES_MAX));
}

inline int wordCount(const Line& line) {
	int words = 0;
	bool inside = false;
	for (const Run& run : line.runs)
		for (char c : run.text) {
			if (c != ' ' && !inside)
				++words;
			inside = c != ' ';
		}
	return words;
}

// Width of a text at size 1.
typedef std::function<float(const Style&, const std::string&)> Measure;

struct Piece {
	float x, baseline;
	float width;
	float underlineX;   // the underline also goes below the spaces between two underlined words
	std::string text;
	Style style;
	float size;         // px
	int firstChar;      // number of the first character, for the typewriter
	int chars;
	int line;
	bool number = false;  // the number of a numbered item
};
struct Mark {           // bullet, rule or highlight
	enum Kind { BULLET, RULE, HIGHLIGHT };
	Kind kind;
	float x, y, w, h;
	int level;
	int color;
	int firstChar;
	int line;
};
struct Page {
	std::vector<Piece> pieces;
	std::vector<Mark> marks;
	float height = 0.f;
	int chars = 0;
	std::vector<int> lineStart;  // the first character of each line of the document
	bool brokeWord = false;      // a word was wider than the page
	float size = 0.f;            // px of the normal text
};

struct Segment {        // a part of a word with one style
	std::string text;
	Style style;
	float width;
};
struct Word {
	std::vector<Segment> segments;
	float width = 0.f;
	float space = 0.f;  // before the word
	bool spaceUnderline = false;
};

// Rows that the words need in `width`, and the number of words in the last row. 0 rows: a word is too wide.
inline int countRows(const std::vector<Word>& words, float width, int& last) {
	int rows = 1;
	float x = 0.f;
	last = 0;
	for (const Word& word : words) {
		if (word.width > width)
			return 0;
		if (last && x + word.space + word.width > width + 0.01f) {
			++rows;
			last = 0;
			x = 0.f;
		}
		x += (last ? word.space : 0.f) + word.width;
		++last;
	}
	return rows;
}

// The width at which the lines break. A heading and centered text get rows of about the same length. Other text only
// avoids one lonely word in the last row. The number of rows does not change.
inline float wrapWidth(const std::vector<Word>& words, float room, bool balance) {
	int last = 0;
	const int rows = countRows(words, room, last);
	if (rows < 2)
		return room;
	int l = 0;
	if (balance) {
		float low = room * 0.4f, high = room;
		for (int i = 0; i < 8; ++i) {
			float middle = 0.5f * (low + high);
			(countRows(words, middle, l) == rows ? high : low) = middle;
		}
		return high;
	}
	if (last == 1)
		for (float width = room * 0.97f; width > room * 0.75f; width -= room * 0.03f)
			if (countRows(words, width, l) == rows && l > 1)
				return width;
	return room;
}

inline Page layout(const Doc& doc, float width, float px, const Measure& measure) {
	Page page;
	page.size = px;
	float y = 0.f;

	for (size_t l = 0; l < doc.lines.size(); ++l) {
		const Line& line = doc.lines[l];
		page.lineStart.push_back(page.chars);
		const float size = px * line.style.size;
		if (line.kind == Line::BLANK) {
			y += size * 0.7f;
			continue;
		}
		if (line.kind == Line::RULE) {
			float h = std::max(1.f, size * 0.05f);
			page.marks.push_back({Mark::RULE, 0.f, y + size * 0.35f, width, h, 0, line.style.color, page.chars, (int) l});
			y += size * 0.7f + h;
			continue;
		}
		if (line.heading && y > 0.f)
			y += size * 0.25f;

		// Words. A word can have more than one style, as in "**loud**!".
		std::vector<Word> words;
		Word word;
		float space = 0.f;
		bool spaceUnderline = false;
		auto endWord = [&]() {
			if (word.segments.empty())
				return;
			words.push_back(word);
			word = Word();
		};
		for (const Run& run : line.runs) {
			const float runPx = px * run.style.size;
			size_t i = 0;
			while (i < run.text.size()) {
				if (run.text[i] == ' ') {
					endWord();
					space += measure(run.style, " ") * runPx;
					spaceUnderline = run.style.underline;
					++i;
					continue;
				}
				size_t end = run.text.find(' ', i);
				if (end == std::string::npos)
					end = run.text.size();
				Segment segment;
				segment.text = run.text.substr(i, end - i);
				segment.style = run.style;
				segment.width = measure(run.style, segment.text) * runPx;
				if (word.segments.empty()) {
					word.space = space;
					word.spaceUnderline = spaceUnderline;
					space = 0.f;
					spaceUnderline = false;
				}
				word.width += segment.width;
				word.segments.push_back(segment);
				i = end;
			}
		}
		endWord();

		// Indent of a list.
		float left = line.level * size * 1.1f;
		float hang = left;
		if (line.bullet)
			hang += size * 0.9f;
		if (!line.number.empty())
			hang += std::max(size * 0.9f, (measure(line.style, line.number) + 0.35f) * size);
		if (hang > width * 0.6f) {
			left *= width * 0.6f / hang;
			hang = width * 0.6f;
		}
		const float room = std::max(width - hang, 1.f);
		const float wrap = wrapWidth(words, room, line.heading || line.align == ALIGN_CENTER);

		const float top = y;
		const int lineChar = page.chars;
		bool first = true;
		size_t w = 0;
		while (w < words.size() || first) {
			// Take as many words as fit in this row.
			std::vector<Word> row;
			float rowWidth = 0.f;
			float rowSize = size;
			while (w < words.size()) {
				Word& next = words[w];
				float lead = row.empty() && !first ? 0.f : next.space;
				if (rowWidth + lead + next.width <= (row.empty() ? room : wrap) + 0.01f) {
					if (row.empty() && !first)
						next.space = 0.f;
					rowWidth += lead + next.width;
					row.push_back(next);
					++w;
					continue;
				}
				if (!row.empty())
					break;
				// One word is wider than the row: break it between two characters.
				page.brokeWord = true;
				Word head;
				Word tail;
				head.space = std::min(lead, room * 0.5f);
				float used = head.space;
				for (const Segment& segment : next.segments) {
					if (!tail.segments.empty()) {
						tail.segments.push_back(segment);
						tail.width += segment.width;
						continue;
					}
					const float segPx = px * segment.style.size;
					size_t i = 0;
					while (i < segment.text.size()) {
						size_t n = charBytes(segment.text, i);
						float with = measure(segment.style, segment.text.substr(0, i + n)) * segPx;
						if (used + with > room && (i > 0 || !head.segments.empty()))
							break;
						i += n;
					}
					Segment part = segment;
					part.text = segment.text.substr(0, i);
					part.width = measure(part.style, part.text) * segPx;
					if (i > 0) {
						used += part.width;
						head.width += part.width;
						head.segments.push_back(part);
					}
					if (i < segment.text.size()) {
						part.text = segment.text.substr(i);
						part.width = measure(part.style, part.text) * segPx;
						tail.segments.push_back(part);
						tail.width += part.width;
					}
				}
				rowWidth = head.space + head.width;
				row.push_back(head);
				if (tail.segments.empty())
					++w;
				else
					next = tail;
				break;
			}
			for (const Word& r : row)
				for (const Segment& segment : r.segments)
					rowSize = std::max(rowSize, px * segment.style.size);
			const float rowHeight = rowSize * (line.heading ? 1.14f : 1.3f);
			const float baseline = y + rowHeight * 0.5f + rowSize * 0.31f;  // the capitals are in the middle of the row
			float shift = line.align == ALIGN_CENTER ? (room - rowWidth) * 0.5f : line.align == ALIGN_RIGHT ? room - rowWidth : 0.f;

			if (first && line.bullet) {
				float d = size * 0.24f;
				page.marks.push_back({Mark::BULLET, left + shift + size * 0.16f, baseline - size * 0.25f - d * 0.5f, d, d, line.level, line.style.color, page.chars, (int) l});
			}
			if (first && !line.number.empty()) {
				Piece piece;
				piece.x = left + shift;
				piece.baseline = baseline;
				piece.width = measure(line.style, line.number) * size;
				piece.underlineX = piece.x;
				piece.text = line.number;
				piece.style = line.style;
				piece.style.underline = false;
				piece.size = size;
				piece.firstChar = page.chars;
				piece.chars = charCount(line.number);
				piece.line = l;
				piece.number = true;
				page.chars += piece.chars;
				page.pieces.push_back(piece);
			}
			float x = hang + shift;
			bool lastUnderline = false;
			for (const Word& r : row) {
				float before = x;
				x += r.space;
				if (r.space > 0.f)
					page.chars++;
				bool join = lastUnderline && r.spaceUnderline;
				for (const Segment& segment : r.segments) {
					Piece piece;
					piece.x = x;
					piece.baseline = baseline;
					piece.width = segment.width;
					piece.underlineX = join && segment.style.underline ? before : x;
					join = false;
					piece.text = segment.text;
					piece.style = segment.style;
					piece.size = px * segment.style.size;
					piece.firstChar = page.chars;
					piece.chars = charCount(segment.text);
					piece.line = l;
					page.chars += piece.chars;
					page.pieces.push_back(piece);
					x += segment.width;
					lastUnderline = segment.style.underline;
				}
			}
			y += rowHeight;
			first = false;
		}
		page.chars++;  // the end of the line
		if (line.current)
			page.marks.push_back({Mark::HIGHLIGHT, 0.f, top, width, y - top, 0, -1, lineChar, (int) l});
		page.height = y;
		y += size * (line.heading ? 0.2f : 0.12f);
	}
	page.height = std::max(page.height, doc.lines.empty() || doc.lines.back().kind == Line::RULE ? y : page.height);
	page.lineStart.push_back(page.chars);
	return page;
}

// The largest text size from `low` to `high` that fits in width x height and breaks no word.
inline Page fit(const Doc& doc, float width, float height, float low, float high, const Measure& measure) {
	Page page = layout(doc, width, high, measure);
	if (page.height <= height && !page.brokeWord)
		return page;
	float a = low, b = high;
	Page best = layout(doc, width, low, measure);
	for (int i = 0; i < 12 && b - a > 0.1f; ++i) {
		float middle = 0.5f * (a + b);
		page = layout(doc, width, middle, measure);
		if (page.height <= height && !page.brokeWord) {
			a = middle;
			best = page;
		}
		else
			b = middle;
	}
	return best;
}

// One text size for all slides, so that the letters do not change from slide to slide.
inline float fitAll(const std::vector<Doc>& docs, float width, float height, float low, float high, const Measure& measure) {
	for (const Doc& doc : docs) {
		Page page = layout(doc, width, high, measure);
		if (page.height > height || page.brokeWord)
			high = fit(doc, width, height, low, high, measure).size;
	}
	return high;
}

}  // namespace placard
