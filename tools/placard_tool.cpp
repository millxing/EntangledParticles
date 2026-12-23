// placard: shows when each slide of a Placard file appears in a Songz song, and if there is time to read it.
//
//   placard check SONG.score SONG.placard [lane=slide]
//
// It uses the readers of the two modules, so the report shows what they do. Build: make placard-tool
#include "../src/ScoreCore.hpp"
#include "../src/PlacardCore.hpp"
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

static bool readFile(const char* path, std::string& text) {
	std::ifstream file(path, std::ios::binary);
	if (!file)
		return false;
	std::ostringstream buffer;
	buffer << file.rdbuf();
	text = buffer.str();
	return true;
}

int main(int argc, char** argv) {
	if (argc < 4 || std::string(argv[1]) != "check") {
		std::fprintf(stderr, "placard check SONG.score SONG.placard [lane=slide]\n");
		return 2;
	}
	std::string scoreText, slideText, laneName = "slide";
	if (argc > 4)
		laneName = std::string(argv[4]).compare(0, 5, "lane=") == 0 ? argv[4] + 5 : argv[4];
	if (!readFile(argv[2], scoreText) || !readFile(argv[3], slideText)) {
		std::fprintf(stderr, "cannot read %s\n", scoreText.empty() ? argv[2] : argv[3]);
		return 2;
	}
	score::Score song = score::compile(scoreText);
	int problems = 0;
	for (const score::Message& m : song.messages)
		if (m.error) {
			std::printf("ERROR in the score, line %d: %s\n", m.line, m.text.c_str());
			++problems;
		}
	const score::Lane* lane = nullptr;
	for (const score::Lane& l : song.lanes)
		if (l.name == laneName && l.kind == score::LANE_CV)
			lane = &l;
	if (problems || !lane) {
		if (!lane)
			std::printf("ERROR: the score has no cv lane \"%s\". Add a line such as: cv %s out 12\n", laneName.c_str(), laneName.c_str());
		return 1;
	}
	placard::Deck deck = placard::split(slideText);

	struct Show { double at; int slide; };
	std::vector<Show> shows;
	shows.push_back({0.0, placard::slideOfVolts((float) lane->start, -1)});
	for (const score::Segment& segment : lane->segs) {
		if (segment.t >= song.length)
			continue;
		if (segment.r1 > segment.r0 && segment.v0 != segment.v1) {
			std::printf("PROBLEM: the lane has a ramp at beat %g. Use \"set 3%%\" for slide 3.\n", segment.t + 1.0);
			++problems;
		}
		int slide = placard::slideOfVolts(segment.value(segment.t), shows.back().slide);
		if (segment.t <= 1e-6)
			shows.back().slide = slide;
		else if (slide != shows.back().slide)
			shows.push_back({segment.t, slide});
	}

	std::printf("%s: %d slides, song %d:%02d, lane \"%s\"\n", song.title.c_str(), deck.count(), (int) song.seconds() / 60, (int) song.seconds() % 60, laneName.c_str());
	std::printf("  time   place               slide  shown   to read  text\n");
	std::set<int> seen;
	placard::Doc before;
	for (size_t i = 0; i < shows.size(); ++i) {
		const double from = song.secondsAt(shows[i].at);
		const double shown = song.secondsAt(i + 1 < shows.size() ? shows[i + 1].at : song.length) - from;
		const int n = shows[i].slide;
		std::string place;
		for (const score::Entry& e : song.form)
			if (shows[i].at >= e.start - 1e-6 && shows[i].at < e.end - 1e-6) {
				double beat = shows[i].at - e.start;
				int bar = (int) std::floor(beat / song.barBeats() + 1e-6);
				beat -= bar * song.barBeats();
				std::ostringstream s;
				s << song.sections[e.section].name;
				if (e.occurrence > 1)
					s << "#" << e.occurrence;
				s << " bar " << bar + 1;
				if (beat > 1e-6)
					s << " beat " << beat + 1.0;
				place = s.str();
			}
		// Only the lines that were not there before need time.
		placard::Doc doc = placard::parse(deck.text(n), placard::Settings());
		int words = 0;
		for (size_t l = placard::sameLines(before, doc); l < doc.lines.size(); ++l)
			words += placard::wordCount(doc.lines[l]);
		before = doc;
		const double need = words ? 1.0 + words / 3.0 : 0.0;
		std::string first;
		for (size_t l = 0; l < doc.lines.size() && first.empty(); ++l)
			for (const placard::Run& run : doc.lines[l].runs)
				first += run.text;
		if (placard::charCount(first) > 40)
			first = placard::firstChars(first, 38) + "...";
		std::printf("  %d:%04.1f %-20s %4d  %5.1f s  %5.1f s  %s", (int) from / 60, std::fmod(from, 60.0), place.c_str(), n, shown, need, n ? first.c_str() : "(empty)");
		if (n > deck.count()) {
			std::printf("  <-- NO SLIDE %d, slide %d stays", n, deck.count());
			++problems;
		}
		else if (shown + 0.05 < need) {
			std::printf("  <-- TOO FAST");
			++problems;
		}
		std::printf("\n");
		seen.insert(n);
	}
	for (int n = 1; n <= deck.count(); ++n)
		if (!seen.count(n)) {
			std::printf("PROBLEM: slide %d never appears.\n", n);
			++problems;
		}
	std::printf(problems ? "%d problem(s).\n" : "No problems.\n", problems);
	return problems != 0;
}
