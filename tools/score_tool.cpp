// score: command-line tool for score files of the Songz module (its name was Score).
// It uses the same reader as the module (src/ScoreCore.hpp), so the report shows what the module plays.
//
//   score check FILE              errors, warnings, and the facts about the arrangement
//   score bars FILE [FROM[-TO]]   what each lane plays in each bar
//   score view FILE [OUT.html]    a picture of the arrangement (default: FILE with .html added)
//   score midi FILE [FOLDER]      MIDI files of the song: all lanes, and one for each lane (default folder: "<song> midi")
//   score theme IN.mid FILE|key=D,dorian [name=main]
//                                 a theme line from a melody in a MIDI file, in the key of the score FILE
//   score themes key=A,dorian [count=8] [bars=2] [seed=1] [kind=motif|hosking]
//                                 random themes as JSON, for the Theme Lab
//   score example                 an example score file
//   score hosking KEY TRACK...    the notes of Hosking tracks (see docs/SONGZ.md)
//
// Build: make score-tool   (the program is build/score)

#include "../src/ScoreFacts.hpp"
#include "../src/ScoreMidi.hpp"
#include "../src/ScoreMidiIn.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#if defined(_WIN32)
#include <direct.h>
#endif

static int usage() {
	std::fprintf(stderr,
		"score check FILE              errors, warnings, and the facts about the arrangement\n"
		"score bars FILE [FROM[-TO]]   what each lane plays in each bar\n"
		"score view FILE [OUT.html]    write a picture of the arrangement as a web page (default: FILE.html)\n"
		"score midi FILE [FOLDER]      write MIDI files: one with all lanes, one for each lane (default folder: \"<song> midi\")\n"
		"score theme IN.mid FILE [name=NAME]\n"
		"score theme IN.mid key=D,dorian [meter=4/4] [name=NAME]\n"
		"                              print a theme line from the melody in a MIDI file. The key comes from\n"
		"                              the score FILE, or from key=. Put the line into the score file.\n"
		"score themes key=A,dorian [count=8] [bars=2] [seed=1] [kind=motif|hosking]\n"
		"                              random themes as JSON, for a program that plays them\n"
		"score example                 print an example score file\n"
		"score hosking key=D,dorian [clock=4] t1=SEED,STEPS,DENS,DIFF,AR,DISP,TEMPO,TRANS,SHIFT,VAR [t2=...]\n"
		"                              the notes of Hosking tracks. The ten values are the Rack parameter\n"
		"                              values of the track (DENS, DIFF, AR, DISP, VAR in units of 0.05).\n");
	return 2;
}

static bool readFile(const char* path, std::string& text) {
	std::ifstream file(path, std::ios::binary);
	if (!file)
		return false;
	std::ostringstream buffer;
	buffer << file.rdbuf();
	text = buffer.str();
	return true;
}

static std::vector<std::string> split(const std::string& text, char mark) {
	std::vector<std::string> out;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t end = text.find(mark, pos);
		if (end == std::string::npos)
			end = text.size();
		out.push_back(text.substr(pos, end - pos));
		pos = end + 1;
	}
	return out;
}

// The notes of Hosking tracks, as a line that a score file can use for a ref lane.
static int hoskingCommand(int argc, char** argv) {
	hosking::Engine engine;
	hosking::GlobalSettings global;
	int clock = 4;
	bool haveKey = false;
	std::vector<std::pair<int, hosking::TrackSettings> > tracks;
	for (int i = 2; i < argc; ++i) {
		std::string arg = argv[i];
		size_t equals = arg.find('=');
		if (equals == std::string::npos)
			return usage();
		std::string key = score::lower(arg.substr(0, equals));
		std::vector<std::string> values = split(arg.substr(equals + 1), ',');
		if (key == "key" && values.size() == 2) {
			// Use the reader of the score language, so the names are the same.
			score::Score s = score::compile("key " + values[0] + " " + values[1] + "\nsection a 1 bar\n");
			if (!s.ok()) {
				std::fprintf(stderr, "%s\n", s.messages[0].text.c_str());
				return 1;
			}
			global.root = s.root;
			global.scaleIndex = s.scale;
			haveKey = true;
		}
		else if (key == "root" && values.size() == 1)
			global.root = std::atoi(values[0].c_str());
		else if (key == "scale" && values.size() == 1) {
			global.scaleIndex = std::atoi(values[0].c_str());
			haveKey = true;
		}
		else if (key == "clock" && values.size() == 1)
			clock = std::max(1, std::atoi(values[0].c_str()));
		else if (key.size() == 2 && key[0] == 't' && key[1] >= '1' && key[1] <= '4' && values.size() == 10) {
			const double units = 20.0;
			hosking::TrackSettings t;
			t.seed = std::atoi(values[0].c_str());
			t.steps = std::atoi(values[1].c_str());
			t.density = std::atof(values[2].c_str()) / units;
			t.difference = std::atof(values[3].c_str()) / units;
			t.ar = std::atof(values[4].c_str()) / units;
			t.dispersion = std::atof(values[5].c_str()) / units;
			t.tempo = std::atoi(values[6].c_str());
			t.transpose = std::atoi(values[7].c_str());
			t.shift = std::atoi(values[8].c_str());
			t.variation = std::atof(values[9].c_str()) / units;
			tracks.push_back(std::make_pair(key[1] - '1', t));
		}
		else
			return usage();
	}
	if (!haveKey || tracks.empty())
		return usage();
	global = global.clamped();
	engine.setGlobal(global);
	const std::vector<int>& intervals = hosking::scaleDefinitions()[global.scaleIndex].intervals;
	const int size = (int) intervals.size();
	std::printf("key %s %s\n", hosking::rootNames()[global.root].c_str(), hosking::scaleDefinitions()[global.scaleIndex].name);
	for (size_t n = 0; n < tracks.size(); ++n) {
		int t = tracks[n].first;
		engine.setTrack(t, tracks[n].second);
		const hosking::TrackSettings& track = engine.tracks[t];
		const int multiplier = hosking::Engine::tempoMultiplier(track.tempo);
		const int divider = hosking::Engine::tempoDivider(track.tempo);
		std::string degrees;
		std::string names;
		int notes = 0;
		int low = 128;
		int high = -1;
		for (int k = 0; k < track.steps; ++k) {
			int index = hosking::positiveModulo(k + track.shift, track.steps);
			const hosking::Step& step = engine.sequences[t][index];
			std::string degree = ".";
			std::string name = ".";
			if (step.gate) {
				int d = step.degree + track.transpose;
				int midi = hosking::midiNoteForDegree(global, d);
				int octave = hosking::floorDiv(d, size);
				degree = std::to_string(hosking::positiveModulo(d, size) + 1) + std::string(std::abs(octave), octave > 0 ? '\'' : ',');
				name = score::noteName(midi);
				notes++;
				low = std::min(low, midi);
				high = std::max(high, midi);
			}
			degrees += (k ? " " : "") + degree;
			names += (k ? " " : "") + name;
		}
		std::printf("\ntrack %d: seed %d, %d steps, tempo %s, %d notes", t + 1, track.seed, track.steps, hosking::tempoLabel(track.tempo), notes);
		if (high >= 0)
			std::printf(", %s to %s", score::noteName(low).c_str(), score::noteName(high).c_str());
		std::printf("\n  notes    %s\n", names.c_str());
		// Steps for each beat, if the clock at Hosking gives `clock` pulses for each beat.
		if (clock * multiplier % divider == 0) {
			std::printf("  score    ref hosking%d octave 3\n", t + 1);
			std::printf("           hosking%d song = /%d %s\n", t + 1, clock * multiplier / divider, degrees.c_str());
			double beats = (double) track.steps * divider / (clock * multiplier);
			std::printf("  The loop is %s %s long.\n", score::number(beats).c_str(), beats == 1.0 ? "beat" : "beats");
		}
		else
			std::printf("  degrees  %s\n  (one step is longer than one beat, so there is no score line)\n", degrees.c_str());
	}
	std::printf("\nHow to use the score lines:\n"
		"  Hosking does not start its loop again at a section change. It counts from its reset.\n"
		"  Thus `song` is the correct place for a track that keeps these settings for all of the song.\n"
		"  If a Hosking Snap changes the track in a section, run this command for the settings of each slot,\n"
		"  and write one line for each section (`hosking1 chorus = ...`). Such a line starts its loop at the\n"
		"  start of the section. It agrees with Hosking only if the section starts on a multiple of the loop length.\n"
		"  The lines are correct only if the clock at Hosking gives %d pulses for each beat (the CLK output of\n"
		"  Songz with `clock %d`), and Hosking gets a reset at the start of the song only.\n", clock, clock);
	return 0;
}

// A JSON string.
static std::string json(const std::string& value) {
	std::string out = "\"";
	for (size_t i = 0; i < value.size(); ++i) {
		if (value[i] == '"' || value[i] == '\\')
			out += '\\';
		out += value[i];
	}
	return out + "\"";
}

static void printThemeNotes(const score::Phrase& p, const score::Scale& scale) {
	std::printf("\"line\":%s,\"notes\":[", json(score::phraseText(p, scale)).c_str());
	for (size_t i = 0; i < p.notes.size(); ++i)
		std::printf("%s{\"t\":%s,\"dur\":%s,\"degree\":%d,\"midi\":%d}", i ? "," : "", score::number(p.notes[i].t).c_str(), score::number(p.notes[i].dur).c_str(),
			p.notes[i].degree, 48 + scale.root + scale.semis(p.notes[i].degree));
	std::printf("]}");
}

// Random themes, as JSON. A program plays them, and a person gives each one a grade.
// Each theme has the numbers that made it, its notes, and the line that a score file can have.
// kind=motif (default): the theme generator of ScoreMusic.hpp. kind=hosking: the Hosking engine.
static int themesCommand(int argc, char** argv) {
	score::Scale scale;
	int count = 8;
	int bars = 2;
	int seed = 1;
	bool motif = true;
	bool haveKey = false;
	std::string keyText;
	for (int i = 2; i < argc; ++i) {
		std::string arg = argv[i];
		size_t equals = arg.find('=');
		if (equals == std::string::npos)
			return usage();
		std::string key = score::lower(arg.substr(0, equals));
		std::string value = arg.substr(equals + 1);
		std::vector<std::string> values = split(value, ',');
		if (key == "key" && values.size() == 2) {
			score::Score s = score::compile("key " + values[0] + " " + values[1] + "\nsection a 1 bar\n");
			if (!s.ok()) {
				std::fprintf(stderr, "%s\n", s.messages[0].text.c_str());
				return 1;
			}
			scale = s.scaleOf();
			keyText = hosking::rootNames()[scale.root] + " " + score::lower(hosking::scaleDefinitions()[scale.index].name);
			haveKey = true;
		}
		else if (key == "count")
			count = std::max(1, std::min(64, std::atoi(value.c_str())));
		else if (key == "bars")
			bars = std::max(1, std::min(4, std::atoi(value.c_str())));
		else if (key == "seed")
			seed = std::atoi(value.c_str());
		else if (key == "kind" && (value == "motif" || value == "hosking"))
			motif = value == "motif";
		else
			return usage();
	}
	if (!haveKey)
		return usage();
	const int SALT = 0x2f61;
	bars = bars >= 4 ? 4 : bars >= 2 ? 2 : 1;
	std::printf("[");
	int made = 0;
	for (int n = 0; motif && made < count && n < count * 50; ++n) {
		const int themeSeed = 1 + (int) (hosking::randomUnit(seed, (uint64_t) n, SALT + 7) * 2000000000.0);
		const score::GeneratedTheme theme = score::generateTheme(themeSeed, bars);
		if (!theme.ok)
			continue;
		const char* label = theme.form == "repeat" ? "One bar, then again with a new ending"
			: theme.form == "sequence" ? "One bar, then the same shape higher or lower"
			: theme.form == "mirror" ? "One bar, then its mirror"
			: theme.form == "answer" ? "One bar, then new notes on the same rhythm"
			: theme.form == "half" ? "Half a bar, then its rhythm again" : "One bar";
		const std::string numbers = "motif seed " + std::to_string(themeSeed) + " bars " + std::to_string(bars);
		std::printf("%s\n{\"generator\":\"motif\",\"type\":%s,\"label\":%s,\"ending\":%s,\"key\":%s,\"root\":%d,\"scale\":%d,\"bars\":%d,\"beats\":%s,\"numbers\":%s,\"seed\":%d,",
			made ? "," : "", json(theme.form).c_str(), json(label).c_str(), json(theme.ending).c_str(), json(keyText).c_str(), scale.root, scale.index,
			bars, score::number(theme.phrase.length).c_str(), json(numbers).c_str(), themeSeed);
		printThemeNotes(theme.phrase, scale);
		made++;
	}
	for (int n = 0; !motif && made < count && n < count * 50; ++n) {
		// The ranges are wide on purpose: the grades show which numbers give good themes.
		const uint64_t at = (uint64_t) n * 16;
		hosking::TrackSettings track;
		track.seed = (int) (hosking::randomUnit(seed, at, SALT) * 10001.0);
		track.steps = bars * 16;
		const int dens = 5 + (int) (hosking::randomUnit(seed, at + 1, SALT) * 11.0);
		const int diff = (int) (hosking::randomUnit(seed, at + 2, SALT) * 19.0);
		const int ar = -6 + (int) (hosking::randomUnit(seed, at + 3, SALT) * 17.0);
		const int disp = 4 + (int) (hosking::randomUnit(seed, at + 4, SALT) * 11.0);
		track.density = dens / 20.0;
		track.difference = diff / 20.0;
		track.ar = ar / 20.0;
		track.dispersion = disp / 20.0;
		// Two types. "walk": all bars come from the Hosking numbers. "period": one bar from the numbers,
		// then the same bar again with a change (a question and an answer). The grades show which type is better.
		const bool period = bars >= 2 && n % 2 == 1;
		std::string type = "walk";
		std::string answer;
		score::Phrase p;
		if (!period)
			p = score::hoskingPhrase(scale, track, 4);
		else {
			type = "period";
			track.steps = 16;
			const score::Phrase cell = score::hoskingPhrase(scale, track, 4);
			const int pick = (int) (hosking::randomUnit(seed, at + 5, SALT) * 5.0);
			static const int moves[] = {0, 1, 2, -1, -2};
			p.grid = cell.grid;
			for (int b = 0; b < bars; ++b) {
				score::Phrase part = cell;
				score::Op op;
				const bool last = b == bars - 1;
				if (b % 2 == 1 && moves[pick]) {
					op.kind = score::OP_UP;
					op.value = moves[pick];
					score::applyOp(part, op, scale, 4.0);
				}
				if (b % 2 == 1 && !moves[pick]) {
					op.kind = score::OP_VARY;
					op.value = 2;
					op.seed = track.seed + b;
					score::applyOp(part, op, scale, 4.0);
				}
				// The last bar comes to rest on the root. The bars before it stay open.
				op.kind = score::OP_END;
				op.value = last ? 1 : 5;
				if (last || b % 2 == 1)
					score::applyOp(part, op, scale, 4.0);
				for (size_t i = 0; i < part.notes.size(); ++i) {
					part.notes[i].t += b * 4.0;
					p.notes.push_back(part.notes[i]);
				}
			}
			p.length = bars * 4.0;
			answer = moves[pick] ? (moves[pick] > 0 ? "up " : "down ") + std::to_string(std::abs(moves[pick])) : "vary 2";
		}
		// A theme needs some notes, and its first note is on beat 1.
		if ((int) p.notes.size() < 2 * bars + 1 || p.notes[0].t > 1e-9)
			continue;
		const std::string numbers = "seed " + std::to_string(track.seed) + " steps " + std::to_string(track.steps) + " dens " + std::to_string(dens)
			+ " diff " + std::to_string(diff) + " ar " + std::to_string(ar) + " disp " + std::to_string(disp);
		std::printf("%s\n{\"generator\":\"hosking\",\"type\":%s,\"answer\":%s,\"key\":%s,\"root\":%d,\"scale\":%d,\"bars\":%d,\"beats\":%s,\"numbers\":%s,", made ? "," : "",
			json(type).c_str(), json(answer).c_str(), json(keyText).c_str(), scale.root, scale.index, bars, score::number(p.length).c_str(), json(numbers).c_str());
		std::printf("\"seed\":%d,\"steps\":%d,\"dens\":%d,\"diff\":%d,\"ar\":%d,\"disp\":%d,", track.seed, track.steps, dens, diff, ar, disp);
		printThemeNotes(p, scale);
		made++;
	}
	std::printf("\n]\n");
	return 0;
}

// score theme IN.mid FILE|key=D,dorian [meter=4/4] [name=NAME]
static int themeCommand(int argc, char** argv) {
	if (argc < 4)
		return usage();
	std::string bytes;
	if (!readFile(argv[2], bytes)) {
		std::fprintf(stderr, "cannot read the file %s\n", argv[2]);
		return 2;
	}
	// The name of the theme: from the name of the MIDI file, if there is no name=.
	std::string stem = argv[2];
	const size_t slash = stem.find_last_of("/\\");
	if (slash != std::string::npos)
		stem = stem.substr(slash + 1);
	const size_t dot = stem.find_last_of('.');
	if (dot != std::string::npos)
		stem = stem.substr(0, dot);
	std::string name = score::themeNameFor(stem);
	std::string keyLine;
	std::string meterLine;
	std::string scoreText;
	for (int i = 3; i < argc; ++i) {
		const std::string arg = argv[i];
		const size_t equals = arg.find('=');
		const std::string key = equals == std::string::npos ? "" : score::lower(arg.substr(0, equals));
		const std::string value = equals == std::string::npos ? "" : arg.substr(equals + 1);
		if (key == "name")
			name = value;
		else if (key == "key") {
			const std::vector<std::string> values = split(value, ',');
			if (values.size() != 2)
				return usage();
			keyLine = "key " + values[0] + " " + values[1] + "\n";
		}
		else if (key == "meter")
			meterLine = "meter " + value + "\n";
		else if (!readFile(argv[i], scoreText)) {
			std::fprintf(stderr, "cannot read the file %s\n", argv[i]);
			return 2;
		}
	}
	if (keyLine.empty() && scoreText.empty())
		return usage();
	// The key and the meter. A score file with an error in a different line is good for this.
	score::Score s = score::compile(scoreText.empty() ? keyLine + meterLine + "section a 1 bar\n" : scoreText);
	if (scoreText.empty() && !s.ok()) {
		std::fprintf(stderr, "%s\n", s.messages[0].text.c_str());
		return 1;
	}
	const score::MidiTheme theme = score::themeFromMidi(bytes, name, s.root, s.scale, s.meterN, s.meterD);
	if (!theme.ok) {
		std::fprintf(stderr, "%s\n", theme.error.c_str());
		return 1;
	}
	std::printf("%s\n", theme.line.c_str());
	std::fprintf(stderr, "%d notes, %d bars, %d steps for each beat, key %s %s\n", theme.count, theme.bars, theme.perBeat,
		hosking::rootNames()[s.root].c_str(), score::lower(hosking::scaleDefinitions()[s.scale].name).c_str());
	for (size_t i = 0; i < theme.notes.size(); ++i)
		std::fprintf(stderr, "note: %s\n", theme.notes[i].c_str());
	return 0;
}

int main(int argc, char** argv) {
	if (argc < 2)
		return usage();
	std::string command = argv[1];
	if (command == "example") {
		std::fputs(score::exampleText(), stdout);
		return 0;
	}
	if (command == "hosking")
		return hoskingCommand(argc, argv);
	if (command == "themes")
		return themesCommand(argc, argv);
	if (command == "theme")
		return themeCommand(argc, argv);
	if ((command != "check" && command != "bars" && command != "view" && command != "midi") || argc < 3)
		return usage();
	std::string text;
	if (!readFile(argv[2], text)) {
		std::fprintf(stderr, "cannot read the file %s\n", argv[2]);
		return 2;
	}
	score::Score s = score::compile(text);
	if (command == "check") {
		std::fputs(score::Report::check(s).c_str(), stdout);
		return s.ok() ? 0 : 1;
	}
	if (command == "midi") {
		if (!s.ok()) {
			std::fputs(score::Report::check(s).c_str(), stdout);
			return 1;
		}
		// The folder: next to the score file, with the name of the song and " midi".
		std::string file = argv[2];
		const size_t slash = file.find_last_of("/\\");
		const std::string dir = slash == std::string::npos ? "" : file.substr(0, slash + 1);
		std::string base = slash == std::string::npos ? file : file.substr(slash + 1);
		if (base.size() > 6 && base.substr(base.size() - 6) == ".score")
			base = base.substr(0, base.size() - 6);
		const std::string folder = argc > 3 ? std::string(argv[3]) : dir + base + " midi";
#if defined(_WIN32)
		_mkdir(folder.c_str());
#else
		mkdir(folder.c_str(), 0755);
#endif
		const std::vector<score::MidiFile> files = score::midiFiles(s, base);
		if (files.empty()) {
			std::fprintf(stderr, "the score has no notes, hits or gates\n");
			return 2;
		}
		for (size_t i = 0; i < files.size(); ++i) {
			const std::string path = folder + "/" + files[i].name;
			std::ofstream out(path.c_str(), std::ios::binary);
			out << files[i].bytes;
			out.close();
			if (!out) {
				std::fprintf(stderr, "cannot write the file %s\n", path.c_str());
				return 2;
			}
			std::printf("%s    (%s)\n", path.c_str(), files[i].about.c_str());
		}
		return 0;
	}
	if (command == "view") {
		if (!s.ok()) {
			std::fputs(score::Report::check(s).c_str(), stdout);
			return 1;
		}
		std::string path = argc > 3 ? std::string(argv[3]) : std::string(argv[2]) + ".html";
		std::ofstream file(path.c_str(), std::ios::binary);
		file << score::Report::view(s);
		file.close();
		if (!file) {
			std::fprintf(stderr, "cannot write the file %s\n", path.c_str());
			return 2;
		}
		std::printf("%s\n", path.c_str());
		return 0;
	}
	int from = 1;
	int to = 0;
	if (argc > 3) {
		std::string range = argv[3];
		size_t dash = range.find('-');
		from = std::atoi(range.substr(0, dash).c_str());
		to = dash == std::string::npos ? from : std::atoi(range.substr(dash + 1).c_str());
	}
	std::fputs(score::Report::bars(s, from, to).c_str(), stdout);
	return s.ok() ? 0 : 1;
}
