// Tests of the Placard text engine. Needs no Rack.
#include "PlacardCore.hpp"
#include <cstdio>
using namespace placard;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// Each character is half as wide as the text size.
static float mono(const Style&, const std::string& s) { return 0.5f * charCount(s); }
static Doc doc(const std::string& s) { return parse(s, Settings()); }
static std::string plain(const Line& l) { std::string s; for (auto& r : l.runs) s += r.text; return s; }

int main() {
	// Marks in a line
	Doc d = doc("a **bold** and *slanted* and <u>under</u> and ***both***!");
	CHECK(d.lines.size() == 1);
	CHECK(plain(d.lines[0]) == "a bold and slanted and under and both!");
	CHECK(d.lines[0].runs[1].text == "bold" && d.lines[0].runs[1].style.bold && !d.lines[0].runs[1].style.italic);
	CHECK(d.lines[0].runs[3].style.italic && !d.lines[0].runs[3].style.bold);
	CHECK(d.lines[0].runs[5].style.underline);
	CHECK(d.lines[0].runs[7].style.bold && d.lines[0].runs[7].style.italic);
	CHECK(plain(doc("**bold *both* bold**").lines[0]) == "bold both bold");
	CHECK(doc("**bold *both* bold**").lines[0].runs[1].style.italic);

	// Text that only looks like a mark stays as it is
	for (const char* s : {"2 * 3 * 4", "2*3*4", "a ** b", "*open", "**open", "{what}", "{color=nope}", "a < b > c", "{", "C#4 to G#4", "-5 V", "10 V", "#hashtag", "****", "a {size=} b"})
		CHECK(doc(s).lines.size() == 1 && plain(doc(s).lines[0]) == s);
	CHECK(plain(doc("\\*not\\* \\{x\\}").lines[0]) == "*not* {x}");
	CHECK(plain(doc("\\# no heading").lines[0]) == "# no heading" && !doc("\\# no heading").lines[0].heading);
	CHECK(plain(doc("\\- no bullet").lines[0]) == "- no bullet" && !doc("\\- no bullet").lines[0].bullet);

	// Lines
	d = doc("# Title\n\n- one\n  - two\n1. first\n> - now\n---\nlast\n\n\n");
	CHECK(d.lines.size() == 8);
	CHECK(d.lines[0].heading && d.lines[0].style.size > 1.5f && d.lines[0].style.heading && !d.lines[0].style.bold && plain(d.lines[0]) == "Title");
	CHECK(d.lines[1].kind == Line::BLANK);
	CHECK(d.lines[2].bullet && d.lines[2].level == 0 && plain(d.lines[2]) == "one");
	CHECK(d.lines[3].bullet && d.lines[3].level == 1);
	CHECK(d.lines[4].number == "1." && plain(d.lines[4]) == "first");
	CHECK(d.lines[5].current && d.lines[5].bullet && plain(d.lines[5]) == "now");
	CHECK(d.lines[6].kind == Line::RULE);
	d = doc("- one<br>more\r\nnext\r\n");
	CHECK(d.lines.size() == 3 && !d.lines[1].bullet && d.lines[1].level == 1 && plain(d.lines[2]) == "next");
	d = doc("**a<br>b** c");
	CHECK(d.lines.size() == 2 && d.lines[1].runs[0].style.bold && !d.lines[1].runs[1].style.bold);

	// Tags
	d = doc("{color=#f80 font=serif align=center}\nall\n{size=48}big{/} normal\n{/}\nplain\n{background=#102030}");
	CHECK(d.lines.size() == 3 && d.background == 0x102030);
	CHECK(d.lines[0].runs[0].style.color == 0xff8800 && d.lines[0].runs[0].style.font == 4 && d.lines[0].align == ALIGN_CENTER);
	CHECK(d.lines[1].runs[0].style.size == 2.f && d.lines[1].runs[1].style.size == 1.f && d.lines[1].runs[1].style.color == 0xff8800);
	CHECK(d.lines[2].runs[0].style.color == -1 && d.lines[2].align == ALIGN_LEFT);
	CHECK(doc("{size=150%}x").lines[0].runs[0].style.size == 1.5f);
	d = doc("{align=right}only this\nnot this");
	CHECK(d.lines[0].align == ALIGN_RIGHT && d.lines[1].align == ALIGN_LEFT);

	// Line breaks. 10 px text: 5 px for each character.
	Page p = layout(doc("aaa bbb ccc"), 35.f, 10.f, mono);
	CHECK(p.pieces.size() == 3 && p.pieces[1].x == 20.f && p.pieces[2].x == 0.f && p.pieces[2].baseline > p.pieces[0].baseline);
	CHECK(!p.brokeWord);
	p = layout(doc("a **b**, c"), 100.f, 10.f, mono);
	CHECK(p.pieces.size() == 4 && p.pieces[2].text == "," && p.pieces[2].x == p.pieces[1].x + 5.f);
	p = layout(doc("abcdefghij"), 20.f, 10.f, mono);
	CHECK(p.brokeWord && p.pieces.size() == 3 && p.pieces[2].text == "ij");
	p = layout(doc("ab"), 2.f, 10.f, mono);  // narrower than one character: must still end
	CHECK(p.pieces.size() == 2);
	p = layout(doc("{align=right}ab"), 100.f, 10.f, mono);
	CHECK(p.pieces[0].x == 90.f);
	p = layout(doc("<u>a b</u>"), 100.f, 10.f, mono);
	CHECK(p.pieces[1].underlineX == 5.f);
	p = layout(doc("- aaa bbb"), 30.f, 10.f, mono);  // the second row lines up with the first
	CHECK(p.pieces.size() == 2 && p.pieces[0].x == p.pieces[1].x && p.marks.size() == 1);
	for (const Piece& piece : layout(doc("# One two three\n        - deep list item with words\n1. x y z\n> now"), 60.f, 9.f, mono).pieces)
		CHECK(piece.x >= 0.f && piece.x + piece.width <= 60.1f);

	CHECK(doc("{font=sans}\n# T").lines[0].style.bold);

	// Balanced rows, and no lonely last word
	p = layout(doc("{align=center}aaaa bbbb cccc dddd eeee"), 100.f, 10.f, mono);
	int second = 0;
	for (const Piece& piece : p.pieces) second += piece.baseline > p.pieces[0].baseline;
	CHECK(second == 2);
	p = layout(doc("aaaa bbbb cccc dddd eeee"), 100.f, 10.f, mono);
	second = 0;
	for (const Piece& piece : p.pieces) second += piece.baseline > p.pieces[0].baseline;
	CHECK(second == 2);
	p = layout(doc("aaaaaaaaaaaa bbbbbbbbbbbb"), 100.f, 10.f, mono);  // cannot be better: two rows, one word each
	CHECK(p.pieces.size() == 2 && !p.brokeWord);

	// One size for all slides
	{
		std::vector<Doc> docs = {doc("Hi"), doc("A much longer slide with many words that need more rows than the first one does"), doc("# Title\nText")};
		float all = fitAll(docs, 150.f, 100.f, 4.f, 64.f, mono);
		for (const Doc& x : docs) {
			Page q = layout(x, 150.f, all, mono);
			CHECK(q.height <= 100.f && !q.brokeWord);
		}
		CHECK(std::fabs(all - fit(docs[1], 150.f, 100.f, 4.f, 64.f, mono).size) < 0.5f);
	}

	// The largest size that fits
	Doc longText = doc("# Title\nSome words that need more than one row at this size\n- a\n- b");
	Page f = fit(longText, 200.f, 100.f, 4.f, 64.f, mono);
	CHECK(f.height <= 100.f && !f.brokeWord);
	Page more = layout(longText, 200.f, f.size + 0.4f, mono);
	CHECK(more.height > 100.f || more.brokeWord);
	CHECK(fit(doc("Hi"), 1000.f, 300.f, 4.f, 64.f, mono).size == 64.f);
	CHECK(fit(doc(""), 100.f, 100.f, 4.f, 64.f, mono).pieces.empty());

	// What is new in a text
	CHECK(sameLines(doc("a\nb"), doc("a\nb\nc")) == 2);
	CHECK(sameLines(doc("> - a\n- b"), doc("- a\n> - b")) == 2);
	CHECK(sameLines(doc("a\nb"), doc("x\nb")) == 0);

	// Slides
	Deck k = split("one page\n\nno separator ===\n");
	CHECK(k.count() == 1 && k.text(1) == "one page\n\nno separator ===\n" && k.text(0) == "" && k.text(9) == k.text(1));
	CHECK(split("").count() == 1 && split("").text(1) == "");
	k = split("first\n=== verse ===\n\nsecond\nmore\r\n===\r\nthird");
	CHECK(k.count() == 3 && k.common.empty() && k.slides[1].label == "verse" && k.slides[2].label.empty());
	CHECK(k.text(1) == "first\n" && k.text(2) == "second\nmore\r\n" && k.text(3) == "third" && k.text(4) == "third");
	CHECK(k.slideAt(0) == 1 && k.slideAt(k.slides[1].offset + 2) == 2 && k.slideAt(1000) == 3);
	k = split("=== 1\na\n=== 2\nb");
	CHECK(k.count() == 2 && k.text(1) == "a\n" && k.text(2) == "b" && k.slides[0].label == "1");
	k = split("{color=red font=serif}\n=== intro\na\n===\nb\n===");
	CHECK(k.count() == 3 && parse(k.text(2), Settings()).lines[0].runs[0].style.color == 0xff5a50 && parse(k.text(3), Settings()).lines.empty());
	k = split("{color=red}a\n===\nb");
	CHECK(k.count() == 2 && k.common.empty());
	k = split("===");
	CHECK(k.count() == 1 && k.text(1) == "");
	for (int n = 0; n <= 100; ++n) {
		CHECK(slideOfVolts(n * 0.1f, -1) == n);
		CHECK(slideOfVolts(n * 0.1f, 50) == n);
	}
	CHECK(slideOfVolts(0.355f, 3) == 3 && slideOfVolts(0.4f, 3) == 4 && slideOfVolts(-5.f, 3) == 0 && slideOfVolts(12.f, 3) == 100 && slideOfVolts(NAN, 3) == 3);
	CHECK(wordCount(doc("- a **b**c  d").lines[0]) == 3);

	// UTF-8, also when it is broken
	CHECK(charCount("caf\xC3\xA9 \xE2\x99\xAF") == 6);
	CHECK(firstChars("\xC3\xA9x", 1) == "\xC3\xA9");
	CHECK(charCount("\xFF\xC3") == 2);

	// A text that Rack can save in a patch: correct UTF-8, no NUL, cut between two characters
	CHECK(cleanText("caf\xC3\xA9 \xE2\x99\xAF \xF0\x9F\x8E\xB9", 100) == "caf\xC3\xA9 \xE2\x99\xAF \xF0\x9F\x8E\xB9");
	CHECK(cleanText("caf\xE9 au lait", 100) == "caf\xC3\xA9 au lait");            // Latin-1 from an old editor
	CHECK(cleanText("\xEF\xBB\xBF# Title", 100) == "# Title");                      // the mark at the start of a file
	CHECK(cleanText(std::string("\xFF\xFEH\0i\0", 6), 100) == "Hi");               // UTF-16
	CHECK(cleanText(std::string("a\0b", 3), 100) == "ab");
	CHECK(cleanText("a\x85" "b", 100) == "a?b");
	CHECK(cleanText("\xC0\x80 \xED\xA0\x80 \xF5", 100) == "\xC3\x80? \xC3\xAD\xC2\xA0? \xC3\xB5");  // too long, half of a pair, too high
	CHECK(cleanText("abc\xC3\xA9", 4) == "abc" && cleanText("abc\xC3\xA9", 5) == "abc\xC3\xA9" && cleanText("abc", 0) == "");
	CHECK(cleanText("abc\xC3", 100) == "abc\xC3\x83");                              // the end of the text is in a character
	for (const char* bad : {"caf\xE9", "\xC0\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80", "\xE2\x99"}) {
		const std::string clean = cleanText(bad, 100);
		for (size_t i = 0; i < clean.size();) {
			const size_t n = validBytes(clean, i);
			CHECK(n > 0);
			i += n ? n : 1;
		}
	}

	std::printf(failures ? "%d placard core tests FAILED\n" : "placard core tests passed\n", failures);
	return failures != 0;
}
