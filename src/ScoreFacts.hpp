#pragma once

// Score: the report of the `score` command-line tool. No Rack code is necessary.
// An agent cannot hear the song. The report gives it facts about the arrangement in text:
// the form with the voices of each section, what changes near each section change, the
// events that play only one time, and how two lanes fit together.
// The report gives facts, not style rules. A hard cut or a riser can be correct or wrong
// for the style of the song.

#include "ScoreCore.hpp"
#include "ScoreViewPage.hpp"

#include <map>
#include <set>

namespace score {

// A score that shows each part of the language. The module shows it in the module
// browser, and `score example` prints it.
inline const char* exampleText() {
	return
		"# Example score. Each line is: <lane> <place> = <what>\n"
		"title  Night Drive\n"
		"tempo  96\n"
		"meter  4/4\n"
		"clock  4            # the clock at CLK gives 4 pulses for each beat (sixteenth notes)\n"
		"key    D dorian\n"
		"\n"
		"# Lanes: kind, name, output number\n"
		"drum  kick    out 1   # out 1 = trigger, out 2 = level\n"
		"drum  snare   out 3\n"
		"drum  hat     out 5   shift 8\n"
		"note  bass    out 7   octave 2   # out 7 = pitch, out 8 = gate\n"
		"note  bell    out 9   octave 4\n"
		"gate  pad     out 11  # 10 V while the voice plays\n"
		"gate  lead    out 12\n"
		"cv    filter  out 13  start 2\n"
		"trig  crash   out 14\n"
		"trig  blip    out 15\n"
		"ref   pluck            # a melody of Hosking, only for the report\n"
		"\n"
		"# Sections: length, Snap slot, the voices that play\n"
		"section intro   8 bars   snap 1  play pad hat\n"
		"section verse   16 bars  snap 2  play kick hat bass pad pluck\n"
		"section build   4 bars   snap 2  play snare hat bass pad\n"
		"section chorus  16 bars  snap 3  play kick snare hat bass bell pad lead pluck\n"
		"section outro   8 bars   snap 1  play pad bell\n"
		"form intro verse build chorus verse build chorus outro\n"
		"\n"
		"# Main patterns: they play in each section that has the lane after `play`\n"
		"kick  = | X . . . . . o . . . X . . . . . |\n"
		"snare = | . . . . X . . g . g . . X . . . |\n"
		"hat   = | 90 30 70 20 90 30 70 20 90 30 70 20 90 30 70 40 |\n"
		"bass  = | . 1 . 1 . 5, . . . 3 . . . . 1' . |\n"
		"bell  = | 3' 1' 7 1' 3' 2' 3' 5' |\n"
		"pluck = /4 1 . 3 5 . 4 . 3 1 . . 7, 1 . 5, .\n"
		"\n"
		"# Changes for one section, one bar, or the bars before a section\n"
		"kick   chorus = | X . . X . . X . X . . X . . X . |\n"
		"bass   chorus = | . 1 . . 5, 5, . 1 . 3 3 . . 1' . . |\n"
		"snare  build  = | 40 . . . 40 . . . | 50 . 50 . 50 . 50 . | 60 70 60 70 80 70 80 90 |\n"
		"snare  before chorus 1 bar = | . . . . X . . . X . X . X X o g |\n"
		"bass   before chorus 2 beats = off\n"
		"pad    before chorus 2 beats = off\n"
		"lead   chorus#2 bar 1 beat 1..2 = off\n"
		"filter build  = ramp 2 9 exp\n"
		"filter chorus = set 6\n"
		"filter outro  = ramp 0\n"
		"crash  chorus bar 1\n"
		"blip   verse#2 bar 7 beat 3.5\n"
		"\n"
		"# Lines for the report\n"
		"line    kick bass\n"
		"counter bell pluck\n";
}

class Report {
public:
	// The messages, then the facts. `errors` gets the number of errors.
	static std::string check(const Score& s) {
		Report r(s);
		const bool good = !s.form.empty() && s.errorCount() == 0;
		if (good)
			r.findIdle();
		r.messages();
		if (!good) {
			r.add("");
			r.add("The score has " + std::to_string(std::max(1, s.errorCount())) + (s.errorCount() > 1 ? " errors" : " error")
				+ ". The module does not load it. Correct the lines above.");
			return r.text;
		}
		r.header();
		r.outputs();
		r.form();
		r.boundaries();
		r.oneTime();
		r.stretch();
		r.lanes();
		r.themes();
		r.chords();
		r.linePairs();
		r.counterPairs();
		return r.text;
	}

	// What each lane plays in each bar. Bars are numbered from 1. `to` 0 = the last bar.
	static std::string bars(const Score& s, int from, int to) {
		Report r(s);
		if (!s.ok()) {
			r.add("The score has errors. Use `score check` first.");
			return r.text;
		}
		const int count = s.bars();
		from = std::max(1, from);
		to = to <= 0 ? count : std::min(to, count);
		std::string before;
		int sameFrom = 0;
		int sameAs = 0;
		for (int bar = from; bar <= to; ++bar) {
			std::string body = r.barBody(bar);
			double a = (bar - 1) * s.barBeats();
			bool boundary = false;
			for (size_t e = 0; e < s.form.size(); ++e)
				boundary = boundary || std::fabs(s.form[e].start - a) < EPS;
			if (bar > from && body == before && !boundary) {
				if (!sameFrom)
					sameFrom = bar;
				continue;
			}
			r.flushSame(sameFrom, bar - 1, sameAs);
			sameFrom = 0;
			sameAs = bar;
			before = body;
			r.add("bar " + std::to_string(bar) + "  (" + r.inSection(a) + ")");
			r.text += body;
		}
		r.flushSame(sameFrom, to, sameAs);
		return r.text;
	}

	// The score as a picture: one HTML page with the sections, the lanes, and the one-time events.
	// Empty if the score has errors.
	static std::string view(const Score& s) {
		if (!s.ok())
			return "";
		Report r(s);
		r.findIdle();
		std::string title = s.title.empty() ? std::string("(no title)") : s.title;
		std::string page = viewPage();
		put(page, "@@TITLE@@", escaped(title));
		put(page, "@@REPORT@@", escaped(check(s)));
		put(page, "@@DATA@@", r.viewData(title));
		return page;
	}

private:
	const Score& s;
	std::string text;

	explicit Report(const Score& score) : s(score) {}

	void add(const std::string& line) {
		text += line + "\n";
	}

	void flushSame(int from, int to, int as) {
		if (!from)
			return;
		if (from == to)
			add("bar " + std::to_string(from) + "  same as bar " + std::to_string(as));
		else
			add("bars " + std::to_string(from) + "-" + std::to_string(to) + "  same as bar " + std::to_string(as));
	}

	static std::string pad(std::string value, size_t width) {
		while (value.size() < width)
			value += ' ';
		return value;
	}

	static std::string clockTime(double seconds) {
		int total = (int) std::floor(seconds + 0.5);
		char out[32];
		std::snprintf(out, sizeof(out), "%d:%02d", total / 60, total % 60);
		return out;
	}

	std::string beats(double amount) const {
		const double bar = s.barBeats();
		if (amount >= bar - EPS && std::fabs(amount / bar - std::floor(amount / bar + 0.5)) < 1e-6) {
			int n = (int) std::floor(amount / bar + 0.5);
			return std::to_string(n) + (n == 1 ? " bar" : " bars");
		}
		return number(amount) + (std::fabs(amount - 1.0) < 1e-6 ? " beat" : " beats");
	}

	// "bar 17" or "bar 17 beat 3.5", counted from the start of the song.
	std::string place(double t) const {
		const double bar = s.barBeats();
		int index = (int) std::floor(t / bar + EPS);
		double beat = t - index * bar;
		std::string out = "bar " + std::to_string(index + 1);
		if (beat > 1e-6)
			out += " beat " + number(beat + 1.0);
		return out;
	}

	// "verse#2 bar 7 beat 3.5": the place inside its section.
	std::string inSection(double t) const {
		int e = s.entryAt(t);
		if (e < 0)
			return "after the end";
		const double bar = s.barBeats();
		double local = t - s.form[e].start;
		int index = (int) std::floor(local / bar + EPS);
		double beat = local - index * bar;
		std::string out = s.entryName(e) + " bar " + std::to_string(index + 1);
		if (beat > 1e-6)
			out += " beat " + number(beat + 1.0);
		return out;
	}

	std::string barRange(double a, double b) const {
		const double bar = s.barBeats();
		int first = (int) std::floor(a / bar + EPS) + 1;
		int last = (int) std::ceil(b / bar - EPS);
		if (last <= first)
			return std::to_string(first);
		return std::to_string(first) + "-" + std::to_string(last);
	}

	std::vector<double> starts(const Lane& lane) const {
		std::vector<double> out;
		for (size_t i = 0; i < lane.hits.size(); ++i)
			out.push_back(lane.hits[i].t);
		for (size_t i = 0; i < lane.notes.size(); ++i)
			out.push_back(lane.notes[i].on);
		return out;
	}

	// The voices of one section of the form: the gate lanes that are high for half of it
	// or more, and the drum and note lanes that play in half of its bars or more.
	std::vector<int> voices(int e) const {
		std::vector<int> out;
		const Entry& entry = s.form[e];
		const double bar = s.barBeats();
		const int count = std::max(1, (int) std::ceil((entry.end - entry.start) / bar - EPS));
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			if (lane.kind == LANE_GATE) {
				double high = 0.0;
				for (size_t i = 0; i < lane.gates.size(); ++i)
					high += std::max(0.0, std::min(lane.gates[i].off, entry.end) - std::max(lane.gates[i].on, entry.start));
				if (high >= 0.5 * (entry.end - entry.start) - EPS)
					out.push_back((int) l);
			}
			else if (lane.kind == LANE_DRUM || lane.kind == LANE_NOTE) {
				std::set<int> used;
				std::vector<double> times = starts(lane);
				for (size_t i = 0; i < times.size(); ++i)
					if (times[i] >= entry.start - EPS && times[i] < entry.end - EPS)
						used.insert((int) std::floor((times[i] - entry.start) / bar + EPS));
				if ((int) used.size() * 2 >= count)
					out.push_back((int) l);
			}
		}
		return out;
	}

	std::string names(const std::vector<int>& list) const {
		std::string out;
		for (size_t i = 0; i < list.size(); ++i)
			out += (i ? " " : "") + s.lanes[list[i]].name;
		return out;
	}

	// ----- parts of the check report -----

	void messages() {
		for (size_t i = 0; i < s.messages.size(); ++i) {
			const Message& m = s.messages[i];
			add(std::string(m.error ? "ERROR" : "WARN ") + (m.line ? " line " + std::to_string(m.line) : "") + ": " + m.text);
		}
		for (std::set<int>::const_iterator it = idle.begin(); it != idle.end(); ++it)
			add("WARN  line " + std::to_string(*it) + ": this line changes nothing. The lane plays the same with it and without it.");
		if (!s.messages.empty() || !idle.empty())
			add("");
	}

	// ----- lines that change nothing -----

	// The event lines that change nothing: the lane plays the same if the line is removed.
	// For example `lead verse = on` where the verse has the lead in its play list, or a line
	// that a later line replaces fully. These lines are not events for the report.
	std::set<int> idle;

	void findIdle() {
		if (s.source.empty())
			return;
		std::map<int, int> laneOfLine;
		for (size_t i = 0; i < s.occurrences.size(); ++i)
			if (s.lanes[s.occurrences[i].lane].kind != LANE_REF)
				laneOfLine[s.occurrences[i].line] = s.occurrences[i].lane;
		for (std::map<int, int>::const_iterator it = laneOfLine.begin(); it != laneOfLine.end(); ++it) {
			Score other = Compiler::compile(withoutLine(s.source, it->first));
			if (other.errorCount() > 0 || other.lanes.size() != s.lanes.size())
				continue;
			if (sameLane(s.lanes[it->second], other.lanes[it->second]))
				idle.insert(it->first);
		}
	}

	// The text with one line made empty. The other lines keep their numbers.
	static std::string withoutLine(const std::string& text, int line) {
		size_t pos = 0;
		for (int n = 1; n < line; ++n) {
			pos = text.find('\n', pos);
			if (pos == std::string::npos)
				return text;
			pos++;
		}
		size_t end = text.find('\n', pos);
		if (end == std::string::npos)
			end = text.size();
		return text.substr(0, pos) + text.substr(end);
	}

	static bool alike(double a, double b) {
		return std::fabs(a - b) < 1e-9;
	}

	// Gates that touch are one gate, unless the second one starts the envelope again.
	static std::vector<Interval> joined(const std::vector<Interval>& gates) {
		std::vector<Interval> out;
		for (size_t i = 0; i < gates.size(); ++i) {
			if (!out.empty() && !gates[i].retrigger && gates[i].on <= out.back().off + 1e-9)
				out.back().off = std::max(out.back().off, gates[i].off);
			else
				out.push_back(gates[i]);
		}
		return out;
	}

	static bool sameLane(const Lane& a, const Lane& b) {
		if (a.hits.size() != b.hits.size() || a.notes.size() != b.notes.size() || a.segs.size() != b.segs.size())
			return false;
		for (size_t i = 0; i < a.hits.size(); ++i)
			if (!alike(a.hits[i].t, b.hits[i].t) || a.hits[i].velocity != b.hits[i].velocity)
				return false;
		for (size_t i = 0; i < a.notes.size(); ++i)
			if (!alike(a.notes[i].on, b.notes[i].on) || !alike(a.notes[i].off, b.notes[i].off) || a.notes[i].midi != b.notes[i].midi)
				return false;
		for (size_t i = 0; i < a.segs.size(); ++i)
			if (!alike(a.segs[i].t, b.segs[i].t) || !alike(a.segs[i].r0, b.segs[i].r0) || !alike(a.segs[i].r1, b.segs[i].r1)
				|| a.segs[i].v0 != b.segs[i].v0 || a.segs[i].v1 != b.segs[i].v1 || a.segs[i].curve != b.segs[i].curve)
				return false;
		const std::vector<Interval> ga = joined(a.gates);
		const std::vector<Interval> gb = joined(b.gates);
		if (ga.size() != gb.size())
			return false;
		for (size_t i = 0; i < ga.size(); ++i)
			if (!alike(ga[i].on, gb[i].on) || !alike(ga[i].off, gb[i].off) || ga[i].retrigger != gb[i].retrigger)
				return false;
		return true;
	}

	void header() {
		add("SCORE  " + (s.title.empty() ? std::string("(no title)") : s.title));
		const std::string scale = hosking::scaleDefinitions()[s.scale].name;
		add("  " + number(s.tempo) + " BPM" + (s.tempoGiven ? "" : " (no tempo line: 120 is the default)") + ", " + std::to_string(s.meterN) + "/"
			+ std::to_string(s.meterD) + ", key " + hosking::rootNames()[s.root] + " " + scale);
		add("  clock: " + std::to_string(s.clock) + " pulses for each beat at CLK. The times below are correct only if the Rack clock has this tempo.");
		if (s.hasSectionTempo()) {
			std::string list;
			for (size_t e = 0; e < s.form.size(); ++e) {
				if (e > 0 && std::fabs(s.tempoOfEntry((int) e) - s.tempoOfEntry((int) e - 1)) < 1e-9)
					continue;
				list += (list.empty() ? "" : ", ") + s.entryName((int) e) + " " + number(s.tempoOfEntry((int) e));
			}
			add("  section tempos: " + list + ". The module uses them only with its own clock (no cable at the CLK input, Play on).");
			add("  With a clock at CLK, all of the song has the tempo of that clock. The length below uses the section tempos.");
		}
		add("  " + std::to_string(s.bars()) + " bars, " + clockTime(s.seconds()));
		add("");
	}

	void outputs() {
		add("OUTPUTS");
		bool above = false;
		for (int j = 0; j < OUTPUTS; ++j) {
			const Jack& jack = s.jacks[j];
			if (jack.role == ROLE_NONE)
				continue;
			const Lane& lane = s.lanes[jack.lane];
			std::string what = roleName(jack.role);
			if (jack.role == ROLE_LEVEL)
				what = "level (velocity 127 = 10 V, stays until the next hit)";
			else if (jack.role == ROLE_PITCH)
				what = "pitch (1 V/oct)";
			else if (jack.role == ROLE_TRIG)
				what = "trigger (10 V, 1 ms)";
			else if (jack.role == ROLE_GATE && lane.kind == LANE_GATE)
				what = jack.invert ? "gate, inverted (0 V while the voice plays, 10 V when it does not)" : "gate (10 V while the voice plays)";
			if (jack.channels.size() > 1)
				what += ", " + std::to_string(jack.channels.size()) + " channels";
			add("  out " + pad(std::to_string(j + 1), 3) + pad(lane.name, 10) + what);
			above = above || j >= OLD_OUTPUTS;
		}
		if (above)
			add("  RackMCP: the port of out 25 to 48 is the output number + 3 (out 25 = port 28). The port of out 1 to 24 is the output number - 1.");
		add(std::string("  SLOT   ") + (s.slot.channels[0].segs.empty() ? "not in use (no section has snap)" : "voltage for the SLOT input of each Hosking Snap"));
		add("  CLK    the clock, only while the song plays. RUN: 10 V while the song plays. END: one trigger at the end.");
		add("");
	}

	void form() {
		add("FORM");
		add("  " + pad("bars", 9) + pad("section", 14) + pad("length", 9) + pad("slot", 6) + "voices");
		int peak = 0;
		size_t peakCount = 0;
		std::vector<std::vector<int> > all;
		for (size_t e = 0; e < s.form.size(); ++e) {
			const Entry& entry = s.form[e];
			const Section& section = s.sections[entry.section];
			all.push_back(voices((int) e));
			if (all[e].size() > peakCount) {
				peakCount = all[e].size();
				peak = (int) e;
			}
			add("  " + pad(barRange(entry.start, entry.end), 9) + pad(s.entryName((int) e), 14) + pad(beats(entry.end - entry.start), 9)
				+ pad(section.snap ? std::to_string(section.snap) : "-", 6) + std::to_string(all[e].size()) + (all[e].empty() ? "" : ": " + names(all[e])));
		}
		if (peakCount > 0) {
			std::string line = "  Most voices: " + s.entryName(peak) + " (" + std::to_string(peakCount) + ").";
			if (peak > 0)
				line += " The section before it has " + std::to_string(all[peak - 1].size()) + ".";
			add(line);
		}
		else
			add("  No lane is a voice. A voice is a gate, drum or note lane that plays in half of a section or more.");
		add("  A voice here is a gate lane that is high, or a drum or note lane that plays, for half of the section or more.");
		add("");
	}

	void boundaries() {
		if (s.form.size() < 2)
			return;
		const double window = s.barBeats();
		add("BOUNDARIES  (what changes in the bar before and the bar after each section change)");
		for (size_t e = 1; e < s.form.size(); ++e) {
			const double t = s.form[e].start;
			std::vector<std::string> early;
			std::vector<std::string> on;
			std::vector<std::string> late;
			// Voices and slot change on the line.
			std::vector<int> before = voices((int) e - 1);
			std::vector<int> after = voices((int) e);
			std::string change;
			for (size_t i = 0; i < after.size(); ++i)
				if (std::find(before.begin(), before.end(), after[i]) == before.end())
					change += " +" + s.lanes[after[i]].name;
			for (size_t i = 0; i < before.size(); ++i)
				if (std::find(after.begin(), after.end(), before[i]) == after.end())
					change += " -" + s.lanes[before[i]].name;
			if (!change.empty())
				on.push_back("voices" + change);
			int slotBefore = s.sections[s.form[e - 1].section].snap;
			int slotAfter = s.sections[s.form[e].section].snap;
			if (slotAfter && slotAfter != slotBefore)
				on.push_back("slot " + (slotBefore ? std::to_string(slotBefore) : std::string("-")) + ">" + std::to_string(slotAfter));
			for (size_t i = 0; i < s.occurrences.size(); ++i) {
				const Occurrence& o = s.occurrences[i];
				if (o.whole || !event(o))
					continue;
				const std::string name = s.lanes[o.lane].name + " " + o.label;
				const bool span = o.b - o.a > EPS;
				if (span && o.a < t - EPS && o.b > t + EPS)
					early.push_back(name + " (from " + beats(t - o.a) + " before to " + beats(o.b - t) + " after)");
				else if (span && o.a < t - EPS && o.b >= t - EPS)
					early.push_back(name + " (the last " + beats(t - o.a) + ")");
				else if (o.a >= t - window - EPS && o.a < t - EPS)
					early.push_back(name + " (" + beats(t - o.a) + " before)");
				else if (std::fabs(o.a - t) < EPS && !span)
					on.push_back(name);
				else if (std::fabs(o.a - t) < EPS && o.b <= t + window + EPS)
					late.push_back(name + " (the first " + beats(o.b - t) + ")");
				else if (o.a > t + EPS && o.a <= t + window + EPS)
					late.push_back(name + " (" + beats(o.a - t) + " after)");
			}
			std::string line = "  " + pad(place(t), 8) + s.entryName((int) e - 1) + " > " + s.entryName((int) e);
			add(line);
			if (early.empty() && late.empty())
				add("      hard cut: each change is on the line" + (on.empty() ? std::string(" (nothing changes)") : ": " + join(on)));
			else {
				if (!early.empty())
					add("      early:       " + join(early));
				if (!on.empty())
					add("      on the line: " + join(on));
				if (!late.empty())
					add("      late:        " + join(late));
			}
		}
		add("");
	}

	static std::string join(const std::vector<std::string>& list) {
		std::string out;
		for (size_t i = 0; i < list.size(); ++i)
			out += (i ? "; " : "") + list[i];
		return out;
	}

	// An event line that changes what you hear at its place. Not a ref lane (it has no output),
	// not a line for all of the song, and not a line that changes nothing.
	bool event(const Occurrence& o) const {
		return s.lanes[o.lane].kind != LANE_REF && !(o.a < EPS && o.b > s.length - EPS) && !idle.count(o.line);
	}

	// From `a` to `b` is one bar or less from a section change, or from the start or the end
	// of the song. This is the same window as the BOUNDARIES block.
	bool nearBoundary(double a, double b) const {
		const double window = s.barBeats();
		for (size_t e = 0; e < s.form.size(); ++e) {
			const double t = s.form[e].start;
			if (a <= t + window + EPS && b >= t - window - EPS)
				return true;
		}
		return b >= s.length - window - EPS;
	}

	// An event line that plays at one place only, for 2 bars or less.
	bool once(const Occurrence& o) const {
		return o.total == 1 && !o.whole && event(o) && o.b - o.a <= 2.0 * s.barBeats() + EPS;
	}

	void oneTime() {
		add("ONE-TIME EVENTS  (event lines that play at one place only, for 2 bars or less. Near = 1 bar or less from a section change, or from the start or the end of the song)");
		int count = 0;
		int away = 0;
		for (size_t i = 0; i < s.occurrences.size(); ++i) {
			const Occurrence& o = s.occurrences[i];
			if (!once(o))
				continue;
			bool boundary = nearBoundary(o.a, o.b);
			count++;
			away += boundary ? 0 : 1;
			std::string where = inSection(o.a);
			if (o.b - o.a > EPS)
				where += ", " + beats(o.b - o.a);
			add("  line " + pad(std::to_string(o.line), 5) + pad(s.lanes[o.lane].name + " " + o.label, 26) + pad(place(o.a), 18) + where
				+ (boundary ? "  [near a section change]" : "  [away from a section change]"));
		}
		if (!count)
			add("  none");
		else
			add("  " + std::to_string(count) + (count == 1 ? " event, " : " events, ") + std::to_string(away) + " away from a section change.");
		add("");
	}

	void stretch() {
		std::vector<double> times;
		times.push_back(0.0);
		times.push_back(s.length);
		for (size_t e = 1; e < s.form.size(); ++e) {
			// A repeat of the same section with the same voices is not a change.
			if (s.form[e].section != s.form[e - 1].section || voices((int) e) != voices((int) e - 1))
				times.push_back(s.form[e].start);
		}
		for (size_t i = 0; i < s.occurrences.size(); ++i) {
			if (!event(s.occurrences[i]))
				continue;
			times.push_back(s.occurrences[i].a);
			if (!s.occurrences[i].whole)
				times.push_back(s.occurrences[i].b);
		}
		std::sort(times.begin(), times.end());
		double best = 0.0;
		double from = 0.0;
		for (size_t i = 1; i < times.size(); ++i) {
			if (times[i] - times[i - 1] > best + EPS) {
				best = times[i] - times[i - 1];
				from = times[i - 1];
			}
		}
		add("LONGEST STRETCH WITH NO CHANGE");
		add("  " + beats(best) + ", from " + place(from) + " (" + inSection(from) + "). Repeats of a pattern are not a change.");
		add("");
	}

	void lanes() {
		add("LANES");
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			std::string info;
			if (lane.kind == LANE_DRUM) {
				std::set<int> levels;
				for (size_t i = 0; i < lane.hits.size(); ++i)
					levels.insert(lane.hits[i].velocity);
				info = std::to_string(lane.hits.size()) + " hits";
				if (!levels.empty())
					info += ", velocity " + std::to_string(*levels.begin()) + " to " + std::to_string(*levels.rbegin()) + " (" + std::to_string(levels.size())
						+ (levels.size() == 1 ? " level)" : " levels)");
			}
			else if (lane.kind == LANE_TRIG)
				info = std::to_string(lane.hits.size()) + (lane.hits.size() == 1 ? " trigger" : " triggers");
			else if (lane.kind == LANE_NOTE || lane.kind == LANE_REF) {
				int low = 128;
				int high = -1;
				for (size_t i = 0; i < lane.notes.size(); ++i) {
					for (size_t c = 0; c < lane.notes[i].midi.size(); ++c) {
						low = std::min(low, lane.notes[i].midi[c]);
						high = std::max(high, lane.notes[i].midi[c]);
					}
				}
				info = std::to_string(lane.notes.size()) + " notes";
				if (high >= 0)
					info += ", " + noteName(low) + " to " + noteName(high);
				if (lane.channels > 1)
					info += ", chords of up to " + std::to_string(lane.channels) + " notes";
			}
			else if (lane.kind == LANE_GATE) {
				double high = 0.0;
				for (size_t i = 0; i < lane.gates.size(); ++i)
					high += lane.gates[i].off - lane.gates[i].on;
				info = "plays for " + number(high / s.barBeats()) + " of " + std::to_string(s.bars()) + " bars";
			}
			else {
				float low = (float) lane.start;
				float high = (float) lane.start;
				for (size_t i = 0; i < lane.segs.size(); ++i) {
					low = std::min(low, std::min(lane.segs[i].v0, lane.segs[i].v1));
					high = std::max(high, std::max(lane.segs[i].v0, lane.segs[i].v1));
				}
				info = number(low) + " V to " + number(high) + " V, starts at " + number(lane.start) + " V";
			}
			if (lane.shiftMs != 0.0)
				info += ", shift " + number(lane.shiftMs) + " ms";
			bool empty = lane.hits.empty() && lane.notes.empty() && lane.gates.empty() && lane.segs.empty();
			add("  " + pad(lane.name, 10) + pad(laneKindName(lane.kind), 6) + (empty ? "NOTHING PLAYS on this lane" : info));
		}
		add("");
	}

	// ----- themes and chords -----

	static std::string percent(int part, int all) {
		return all > 0 ? std::to_string((int) std::floor(100.0 * part / all + 0.5)) + "%" : "-";
	}

	// The name of the degree of a note, as the score writes it: 1 to 7, with ' and , for the octaves.
	std::string degreeName(const PNote& note) const {
		const int size = s.scaleOf().size();
		std::string out = std::to_string(hosking::positiveModulo(note.degree, size) + 1);
		if (note.accidental)
			out += note.accidental > 0 ? "#" : "b";
		const int octave = hosking::floorDiv(note.degree, size);
		return out + std::string(std::abs(octave), octave > 0 ? '\'' : ',');
	}

	void themes() {
		const Scale scale = s.scaleOf();
		const double bar = s.barBeats();
		for (size_t n = 0; n < s.themes.size(); ++n) {
			const Theme& theme = s.themes[n];
			const Phrase& p = theme.phrase;
			add("THEME " + theme.name + "  (" + beats(p.length) + ", " + std::to_string(p.notes.size()) + " notes, " + theme.source + ")");
			const std::string written = phraseText(p, scale);
			if (!written.empty())
				add("  notes: " + written);
			// Facts that a theme which is easy to remember has: a small range, small steps, a stable last note, a rhythm that comes again.
			int low = p.notes[0].degree, high = p.notes[0].degree, leap = 0, steps = 0;
			for (size_t i = 0; i < p.notes.size(); ++i) {
				low = std::min(low, p.notes[i].degree);
				high = std::max(high, p.notes[i].degree);
				if (i > 0) {
					const int move = std::abs(p.notes[i].degree - p.notes[i - 1].degree);
					leap = std::max(leap, move);
					steps += move <= 1 ? 1 : 0;
				}
			}
			const int last = hosking::positiveModulo(p.notes.back().degree, scale.size());
			add("  range: " + std::to_string(high - low) + " scale steps (" + noteName(48 + s.root + scale.semis(low)) + " to " + noteName(48 + s.root + scale.semis(high))
				+ " on a lane with octave 3). Largest move: " + std::to_string(leap) + " scale steps. Moves of one step or none: "
				+ std::to_string(steps) + " of " + std::to_string(p.notes.size() > 1 ? p.notes.size() - 1 : 0) + ".");
			add("  first note: " + degreeName(p.notes[0]) + ". Last note: " + degreeName(p.notes.back())
				+ (last == 0 ? " (the root: the theme comes to rest)" : (last == 2 || last == 4) && scale.size() == 7 ? " (a note of the root chord: stable)" : " (not a note of the root chord: the theme stays open)") + ".");
			if (p.length >= 2.0 * bar - EPS) {
				// How much of the rhythm of the first bar comes again in the other bars.
				int first = 0, again = 0, others = 0;
				for (size_t i = 0; i < p.notes.size(); ++i) {
					if (p.notes[i].t < bar - EPS) {
						first++;
						continue;
					}
					others++;
					const double place = std::fmod(p.notes[i].t, bar);
					for (size_t k = 0; k < p.notes.size() && p.notes[k].t < bar - EPS; ++k)
						if (std::fabs(p.notes[k].t - place) < EPS) {
							again++;
							break;
						}
				}
				add("  rhythm: " + std::to_string(again) + " of the " + std::to_string(others) + " notes after bar 1 start at a place where bar 1 has a note (bar 1 has "
					+ std::to_string(first) + " notes).");
			}
			add("  where it plays (start = the note starts at the same moment as a note of the plain theme; same = it also has the same pitch):");
			bool any = false;
			// In the order of the lanes, and in the order of time for each lane.
			std::vector<size_t> order;
			for (size_t i = 0; i < s.themeUses.size(); ++i)
				if (s.themeUses[i].theme == (int) n)
					order.push_back(i);
			for (size_t i = 1; i < order.size(); ++i)
				for (size_t k = i; k > 0; --k) {
					const ThemeUse& x = s.themeUses[order[k - 1]];
					const ThemeUse& y = s.themeUses[order[k]];
					if (x.lane < y.lane || (x.lane == y.lane && x.a <= y.a))
						break;
					std::swap(order[k - 1], order[k]);
				}
			for (size_t o = 0; o < order.size(); ++o) {
				const ThemeUse& use = s.themeUses[order[o]];
				any = true;
				add("    bars " + pad(barRange(use.a, use.b), 8) + pad(s.entryName(s.entryAt(use.a)), 12) + pad(s.lanes[use.lane].name, 10) + pad(use.form, 30)
					+ " " + std::to_string(use.notes) + " notes, start " + percent(use.sameStarts, use.notes) + ", same " + percent(use.sameNotes, use.notes));
			}
			if (!any)
				add("    nowhere. No lane plays this theme.");
			add("");
		}
		if (s.themes.empty())
			return;
		// The sections with no form of a theme.
		std::string without;
		for (size_t e = 0; e < s.form.size(); ++e) {
			bool found = false;
			for (size_t i = 0; i < s.themeUses.size() && !found; ++i)
				found = s.themeUses[i].a < s.form[e].end - EPS && s.themeUses[i].b > s.form[e].start + EPS && s.themeUses[i].notes > 0;
			if (!found)
				without += (without.empty() ? "" : ", ") + s.entryName((int) e);
		}
		add("THEME IN THE SONG");
		add(without.empty() ? "  Each section has a form of a theme." : "  Sections with no form of a theme: " + without);
		// The note lanes that do not play a theme: how much they share with the first theme.
		const Phrase& p = s.themes[0].phrase;
		int pitches = 0;
		for (size_t i = 0; i < p.notes.size(); ++i)
			pitches |= 1 << hosking::positiveModulo(scale.semis(p.notes[i].degree, p.notes[i].accidental), 12);
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			if (lane.kind != LANE_NOTE)
				continue;
			int total = 0, together = 0, shared = 0;
			for (size_t i = 0; i < lane.notes.size(); ++i) {
				const Note& note = lane.notes[i];
				bool form = false;
				for (size_t k = 0; k < s.themeUses.size() && !form; ++k)
					form = s.themeUses[k].lane == (int) l && note.on >= s.themeUses[k].a - EPS && note.on < s.themeUses[k].b - EPS;
				const int e = s.entryAt(note.on);
				// A chord is not a melody note, so it is not in this count.
				if (form || e < 0 || p.length < EPS || note.midi.size() != 1)
					continue;
				total++;
				// The plain theme, from the start of the section.
				const double place = std::fmod(note.on - s.form[e].start, p.length);
				for (size_t k = 0; k < p.notes.size(); ++k)
					if (std::fabs(p.notes[k].t - place) < 1e-6) {
						together++;
						break;
					}
				bool in = true;
				for (size_t c = 0; c < note.midi.size(); ++c)
					in = in && ((pitches >> hosking::positiveModulo(note.midi[c] - s.root, 12)) & 1);
				shared += in ? 1 : 0;
			}
			if (total > 0)
				add("  " + pad(lane.name, 10) + std::to_string(total) + " notes that are not a form of a theme: " + percent(together, total) + " start with a note of \""
					+ s.themes[0].name + "\", " + percent(shared, total) + " use only the notes of that theme");
		}
		add("");
	}

	void chords() {
		if (s.chords.empty())
			return;
		const double bar = s.barBeats();
		add("CHORDS");
		for (size_t e = 0; e < s.form.size(); ++e) {
			const Entry& entry = s.form[e];
			std::vector<std::string> barsText;
			const int count = std::max(1, (int) std::ceil((entry.end - entry.start) / bar - EPS));
			for (int b = 0; b < count; ++b) {
				const double a = entry.start + b * bar;
				std::string names;
				for (size_t i = 0; i < s.chords.size(); ++i)
					if (s.chords[i].a >= a - EPS && s.chords[i].a < std::min(entry.end, a + bar) - EPS)
						names += (names.empty() ? "" : " ") + s.chords[i].name;
				if (names.empty())
					names = s.chordAt(a) ? "-" : "none";
				barsText.push_back(names);
			}
			// A row of bars that comes again is one row and the number of times.
			size_t period = barsText.size();
			for (size_t k = 1; k <= barsText.size() / 2; ++k) {
				if (barsText.size() % k)
					continue;
				bool same = true;
				for (size_t i = k; i < barsText.size() && same; ++i)
					same = barsText[i] == barsText[i - k];
				if (same) {
					period = k;
					break;
				}
			}
			std::string row;
			for (size_t i = 0; i < period; ++i)
				row += (i ? " | " : "") + barsText[i];
			if (period < barsText.size())
				row += "   (" + std::to_string(barsText.size() / period) + " times)";
			add("  bars " + pad(barRange(entry.start, entry.end), 8) + pad(s.entryName((int) e), 12) + row);
		}
		add("  One part between | marks is one bar. \"-\" = the chord of the bar before continues. \"none\" = no chord.");
		// The notes on the beats: are they notes of the chord?
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			if (lane.kind != LANE_NOTE && lane.kind != LANE_REF)
				continue;
			int total = 0, in = 0;
			for (size_t i = 0; i < lane.notes.size(); ++i) {
				const Chord* chord = s.chordAt(lane.notes[i].on);
				if (!chord || metricStrength(lane.notes[i].on, bar) < 3)
					continue;
				total++;
				bool all = true;
				for (size_t c = 0; c < lane.notes[i].midi.size(); ++c)
					all = all && ((chord->mask >> hosking::positiveModulo(lane.notes[i].midi[c], 12)) & 1);
				in += all ? 1 : 0;
			}
			if (total > 0)
				add("  " + pad(lane.name, 10) + std::to_string(in) + " of " + std::to_string(total) + " notes that start on a beat are notes of the chord (" + percent(in, total) + ")");
		}
		add("");
	}

	void linePairs() {
		for (size_t p = 0; p < s.linePairs.size(); ++p) {
			const Lane& a = s.lanes[s.linePairs[p].first];
			const Lane& b = s.lanes[s.linePairs[p].second];
			add("LINE " + a.name + " + " + b.name + "  (starts of " + b.name + " at the same moment as a start of " + a.name
				+ ". A section that plays again is in the list only if its numbers are different)");
			std::vector<double> ta = starts(a);
			std::vector<double> tb = starts(b);
			std::sort(ta.begin(), ta.end());
			std::map<int, std::string> first;
			bool any = false;
			for (size_t e = 0; e < s.form.size(); ++e) {
				const Entry& entry = s.form[e];
				int total = 0;
				int shared = 0;
				std::vector<std::pair<double, int> > beatsOfBar;
				for (size_t i = 0; i < tb.size(); ++i) {
					if (tb[i] < entry.start - EPS || tb[i] >= entry.end - EPS)
						continue;
					total++;
					std::vector<double>::const_iterator it = std::lower_bound(ta.begin(), ta.end(), tb[i] - EPS);
					if (it == ta.end() || std::fabs(*it - tb[i]) >= EPS)
						continue;
					shared++;
					double beat = std::fmod(tb[i] - entry.start, s.barBeats()) + 1.0;
					size_t k = 0;
					while (k < beatsOfBar.size() && std::fabs(beatsOfBar[k].first - beat) > 1e-4)
						k++;
					if (k == beatsOfBar.size())
						beatsOfBar.push_back(std::make_pair(beat, 0));
					beatsOfBar[k].second++;
				}
				std::sort(beatsOfBar.begin(), beatsOfBar.end());
				std::string where;
				for (size_t k = 0; k < beatsOfBar.size(); ++k)
					where += (k ? ", " : "") + std::string("beat ") + number(beatsOfBar[k].first) + " (" + std::to_string(beatsOfBar[k].second)
						+ (beatsOfBar[k].second == 1 ? " time)" : " times)");
				const std::string result = std::to_string(shared) + " of " + std::to_string(total) + " starts" + (shared ? ": " + where : "");
				// A section that plays again with the same numbers is not in the list again.
				std::map<int, std::string>::const_iterator old = first.find(entry.section);
				if (old != first.end() && old->second == result)
					continue;
				if (old == first.end())
					first[entry.section] = result;
				if (!total)
					continue;
				any = true;
				add("  " + pad(s.entryName((int) e), 12) + result);
			}
			if (!any)
				add("  " + b.name + " plays nothing");
			add("");
		}
	}

	// The highest note of a lane that sounds at `t`. -1 = none.
	static int sounding(const Lane& lane, double t) {
		int best = -1;
		for (size_t i = 0; i < lane.notes.size(); ++i) {
			if (lane.notes[i].on > t + EPS)
				break;
			if (t < lane.notes[i].off - EPS)
				for (size_t c = 0; c < lane.notes[i].midi.size(); ++c)
					best = std::max(best, lane.notes[i].midi[c]);
		}
		return best;
	}

	// The note of a melody at `t`: the last note that started, for one bar at most.
	// (For the motion of two melodies, a note counts until the next note of its lane.)
	int lineNote(const Lane& lane, double t) const {
		int best = -1;
		for (size_t i = 0; i < lane.notes.size() && lane.notes[i].on <= t + EPS; ++i) {
			best = -1;
			if (t - lane.notes[i].on <= s.barBeats() + EPS)
				for (size_t c = 0; c < lane.notes[i].midi.size(); ++c)
					best = std::max(best, lane.notes[i].midi[c]);
		}
		return best;
	}

	void counterPairs() {
		for (size_t p = 0; p < s.counterPairs.size(); ++p) {
			const Lane& a = s.lanes[s.counterPairs[p].first];
			const Lane& b = s.lanes[s.counterPairs[p].second];
			add("COUNTER " + a.name + " + " + b.name + "  (how the two melodies move. A note counts until the next note of its lane, for one bar at most)");
			std::vector<double> times = starts(a);
			std::vector<double> tb = starts(b);
			std::vector<double> ta = times;
			times.insert(times.end(), tb.begin(), tb.end());
			std::sort(times.begin(), times.end());
			std::sort(tb.begin(), tb.end());
			int contrary = 0, oblique = 0, similar = 0, parallel = 0, perfect = 0, moments = 0;
			int consonant = 0, perfectInterval = 0, dissonant = 0;
			std::string where;
			double lastT = -1e9;
			int lastA = -1;
			int lastB = -1;
			for (size_t i = 0; i < times.size(); ++i) {
				double t = times[i];
				if (i > 0 && t - times[i - 1] < EPS)
					continue;
				int pa = lineNote(a, t);
				int pb = lineNote(b, t);
				if (pa < 0 || pb < 0) {
					lastA = lastB = -1;
					continue;
				}
				moments++;
				int interval = std::abs(pa - pb) % 12;
				if (interval == 0 || interval == 7 || interval == 5)
					perfectInterval++;
				else if (interval == 3 || interval == 4 || interval == 8 || interval == 9)
					consonant++;
				else
					dissonant++;
				if (lastA >= 0 && t - lastT <= s.barBeats() + EPS) {
					int da = pa - lastA;
					int db = pb - lastB;
					if (da == 0 && db == 0) {
					}
					else if (da == 0 || db == 0)
						oblique++;
					else if ((da > 0) != (db > 0))
						contrary++;
					else if (pa - pb == lastA - lastB) {
						parallel++;
						if (interval == 0 || interval == 7) {
							if (perfect < 6)
								where += (perfect ? ", " : "") + place(t);
							perfect++;
						}
					}
					else
						similar++;
				}
				lastT = t;
				lastA = pa;
				lastB = pb;
			}
			int together = 0;
			for (size_t i = 0; i < ta.size(); ++i) {
				std::vector<double>::const_iterator it = std::lower_bound(tb.begin(), tb.end(), ta[i] - EPS);
				together += (it != tb.end() && std::fabs(*it - ta[i]) < EPS) ? 1 : 0;
			}
			if (!moments) {
				add("  the two lanes never sound at the same time");
				add("");
				continue;
			}
			add("  motion: contrary " + std::to_string(contrary) + ", oblique (one holds) " + std::to_string(oblique) + ", similar " + std::to_string(similar)
				+ ", parallel " + std::to_string(parallel));
			add("  parallel fifths or octaves: " + std::to_string(perfect) + (perfect ? " (" + where + (perfect > 6 ? ", ..." : "") + ")" : ""));
			add("  intervals at " + std::to_string(moments) + " moments: thirds and sixths " + std::to_string(consonant) + ", unisons, fourths, fifths and octaves "
				+ std::to_string(perfectInterval) + ", seconds, sevenths and tritones " + std::to_string(dissonant));
			add("  rhythm: " + std::to_string(together) + " of " + std::to_string(ta.size()) + " notes of " + a.name + " start together with a note of " + b.name);
			add("");
		}
	}

	// ----- one bar of the bars report -----

	// The number of equal steps that holds each time in `times` (beats from the start of the bar).
	int grid(const std::vector<double>& times, double length) const {
		static const int perBeat[] = {1, 2, 4, 3, 6, 8, 12, 16, 24, 48};
		for (size_t k = 0; k < sizeof(perBeat) / sizeof(perBeat[0]); ++k) {
			bool fits = true;
			for (size_t i = 0; i < times.size() && fits; ++i) {
				double x = times[i] * perBeat[k];
				fits = std::fabs(x - std::floor(x + 0.5)) < 1e-4;
			}
			if (fits && perBeat[k] >= 4)
				return (int) std::floor(length * perBeat[k] + 0.5);
			if (fits && perBeat[k] < 4)
				return (int) std::floor(length * 4 + 0.5);
		}
		return 0;
	}

	std::string barBody(int bar) const {
		const double length = s.barBeats();
		const double a = (bar - 1) * length;
		const double b = std::min(s.length, a + length);
		std::string out;
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			std::string cells;
			if (lane.kind == LANE_DRUM || lane.kind == LANE_TRIG) {
				std::vector<double> times;
				std::vector<int> levels;
				for (size_t i = 0; i < lane.hits.size(); ++i) {
					if (lane.hits[i].t >= a - EPS && lane.hits[i].t < b - EPS) {
						times.push_back(lane.hits[i].t - a);
						levels.push_back(lane.hits[i].velocity);
					}
				}
				if (times.empty())
					continue;
				int n = grid(times, length);
				if (!n) {
					for (size_t i = 0; i < times.size(); ++i)
						cells += (i ? "  " : "") + std::string("beat ") + number(times[i] + 1.0) + (lane.kind == LANE_DRUM ? " v" + std::to_string(levels[i]) : "");
				}
				else {
					std::vector<std::string> row(n, ".");
					for (size_t i = 0; i < times.size(); ++i) {
						int index = std::min(n - 1, (int) std::floor(times[i] / length * n + 0.5));
						row[index] = lane.kind == LANE_DRUM ? std::to_string(levels[i]) : "x";
					}
					for (int i = 0; i < n; ++i)
						cells += (i ? " " : "") + row[i];
				}
			}
			else if (lane.kind == LANE_NOTE || lane.kind == LANE_REF) {
				std::vector<double> times;
				for (size_t i = 0; i < lane.notes.size(); ++i)
					if (lane.notes[i].on >= a - EPS && lane.notes[i].on < b - EPS)
						times.push_back(lane.notes[i].on - a);
				bool held = sounding(lane, a + 1e-3) >= 0;
				if (times.empty() && !held)
					continue;
				int n = grid(times, length);
				if (!n) {
					for (size_t i = 0; i < lane.notes.size(); ++i)
						if (lane.notes[i].on >= a - EPS && lane.notes[i].on < b - EPS)
							cells += (cells.empty() ? "" : "  ") + std::string("beat ") + number(lane.notes[i].on - a + 1.0) + " " + chord(lane.notes[i]);
				}
				else {
					for (int i = 0; i < n; ++i) {
						double t = a + i * length / n;
						std::string cell = ".";
						for (size_t k = 0; k < lane.notes.size(); ++k) {
							if (std::fabs(lane.notes[k].on - t) < 1e-4)
								cell = chord(lane.notes[k]);
							else if (lane.notes[k].on < t - 1e-4 && lane.notes[k].off > t + 1e-4)
								cell = "-";
						}
						cells += (i ? " " : "") + cell;
					}
				}
			}
			else if (lane.kind == LANE_GATE) {
				double high = 0.0;
				std::string parts;
				for (size_t i = 0; i < lane.gates.size(); ++i) {
					double on = std::max(lane.gates[i].on, a);
					double off = std::min(lane.gates[i].off, b);
					if (off - on <= EPS)
						continue;
					high += off - on;
					parts += (parts.empty() ? "" : ", ") + std::string("beat ") + number(on - a + 1.0) + " to " + number(off - a + 1.0);
				}
				if (high <= EPS)
					cells = "off";
				else if (high >= b - a - EPS)
					cells = "on";
				else
					cells = "on from " + parts;
			}
			else {
				cells = number(valueAt(lane, a)) + " V";
				float end = valueAt(lane, b - 1e-6);
				bool steps = false;
				for (size_t i = 0; i < lane.segs.size(); ++i)
					steps = steps || (lane.segs[i].t > a + EPS && lane.segs[i].t < b - EPS);
				if (std::fabs(end - valueAt(lane, a)) > 1e-4 || steps)
					cells += " > " + number(end) + " V" + (steps ? " (changes in the bar)" : "");
			}
			out += "  " + pad(lane.name, 10) + cells + "\n";
		}
		return out;
	}

	static std::string chord(const Note& note) {
		std::string out;
		for (size_t c = 0; c < note.midi.size(); ++c)
			out += (c ? "+" : "") + noteName(note.midi[c]);
		return out;
	}

	// ----- the picture -----

	static void put(std::string& page, const std::string& mark, const std::string& value) {
		size_t pos = page.find(mark);
		if (pos != std::string::npos)
			page.replace(pos, mark.size(), value);
	}

	// Text for the body of an HTML element.
	static std::string escaped(const std::string& value) {
		std::string out;
		for (size_t i = 0; i < value.size(); ++i) {
			switch (value[i]) {
				case '&': out += "&amp;"; break;
				case '<': out += "&lt;"; break;
				case '>': out += "&gt;"; break;
				default: out += value[i];
			}
		}
		return out;
	}

	// A JSON string. It is also safe inside a script element: it has no `<`, `>` or `&`.
	static std::string quoted(const std::string& value) {
		std::string out = "\"";
		for (size_t i = 0; i < value.size(); ++i) {
			const unsigned char c = (unsigned char) value[i];
			if (c == '"' || c == '\\') {
				out += '\\';
				out += (char) c;
			}
			else if (c < 0x20 || c == '<' || c == '>' || c == '&') {
				char code[8];
				std::snprintf(code, sizeof(code), "\\u%04x", (unsigned) c);
				out += code;
			}
			else
				out += (char) c;
		}
		return out + "\"";
	}

	// A number with 4 decimals or less.
	static std::string fixed(double v) {
		char out[32];
		std::snprintf(out, sizeof(out), "%.4f", v);
		std::string value = out;
		while (value.size() > 1 && value[value.size() - 1] == '0')
			value.erase(value.size() - 1);
		if (value[value.size() - 1] == '.')
			value.erase(value.size() - 1);
		return value == "-0" ? "0" : value;
	}

	// One line of the score text, with no space at its ends.
	std::string sourceLine(int line) const {
		size_t pos = 0;
		for (int n = 1; n < line; ++n) {
			pos = s.source.find('\n', pos);
			if (pos == std::string::npos)
				return "";
			pos++;
		}
		size_t end = s.source.find('\n', pos);
		if (end == std::string::npos)
			end = s.source.size();
		std::string out = s.source.substr(pos, end - pos);
		while (!out.empty() && std::isspace((unsigned char) out[out.size() - 1]))
			out.erase(out.size() - 1);
		size_t first = 0;
		while (first < out.size() && std::isspace((unsigned char) out[first]))
			first++;
		return out.substr(first);
	}

	// The data of the picture, as JSON. Times are in beats from the start of the song.
	std::string viewData(const std::string& title) const {
		static const char* kinds[] = { "cv", "trig", "gate", "drum", "note", "ref" };
		const std::string scale = hosking::scaleDefinitions()[s.scale].name;
		std::string meta = number(s.tempo) + " BPM, " + std::to_string(s.meterN) + "/" + std::to_string(s.meterD) + ", key "
			+ hosking::rootNames()[s.root] + " " + scale + ", " + std::to_string(s.bars()) + " bars, " + clockTime(s.seconds());
		std::string out = "{\"title\":" + quoted(title) + ",\"meta\":" + quoted(meta) + ",\"bar\":" + fixed(s.barBeats())
			+ ",\"length\":" + fixed(s.length) + ",\"spb\":" + fixed(s.secondsPerBeat()) + ",\"clock\":" + std::to_string(s.clock);
		// The tempo of each section, for the times: the end of the section in beats, and its seconds for each beat.
		if (s.hasSectionTempo()) {
			out += ",\"tmap\":[";
			for (size_t e = 0; e < s.form.size(); ++e)
				out += std::string(e ? "," : "") + "[" + fixed(s.form[e].end) + "," + fixed(60.0 / s.tempoOfEntry((int) e) * 4.0 / s.meterD) + "]";
			out += "]";
		}

		out += ",\"form\":[";
		for (size_t e = 0; e < s.form.size(); ++e) {
			const Entry& entry = s.form[e];
			out += std::string(e ? "," : "") + "{\"name\":" + quoted(s.entryName((int) e)) + ",\"section\":" + std::to_string(entry.section)
				+ ",\"a\":" + fixed(entry.start) + ",\"b\":" + fixed(entry.end) + ",\"slot\":" + std::to_string(s.sections[entry.section].snap)
				+ ",\"voices\":" + quoted(names(voices((int) e))) + "}";
		}

		out += "],\"lanes\":[";
		for (size_t l = 0; l < s.lanes.size(); ++l) {
			const Lane& lane = s.lanes[l];
			out += std::string(l ? "," : "") + "{\"name\":" + quoted(lane.name) + ",\"kind\":\"" + kinds[lane.kind] + "\",\"hits\":[";
			for (size_t i = 0; i < lane.hits.size(); ++i)
				out += std::string(i ? "," : "") + "[" + fixed(lane.hits[i].t) + "," + std::to_string(lane.hits[i].velocity) + "]";
			out += "],\"notes\":[";
			for (size_t i = 0; i < lane.notes.size(); ++i) {
				out += std::string(i ? "," : "") + "[" + fixed(lane.notes[i].on) + "," + fixed(lane.notes[i].off) + ",[";
				for (size_t c = 0; c < lane.notes[i].midi.size(); ++c)
					out += std::string(c ? "," : "") + std::to_string(lane.notes[i].midi[c]);
				out += "]]";
			}
			out += "],\"gates\":[";
			for (size_t i = 0; i < lane.gates.size(); ++i)
				out += std::string(i ? "," : "") + "[" + fixed(lane.gates[i].on) + "," + fixed(lane.gates[i].off) + "]";
			out += "],\"cv\":[";
			// The lowest and the highest voltage that the lane plays.
			double low = valueAt(lane, 0.0);
			double high = low;
			if (lane.kind == LANE_CV) {
				// One point for each quarter of a beat. Points in the middle of a flat part are left out.
				const double grid = 0.25;
				const int count = (int) std::ceil(s.length / grid - EPS);
				bool first = true;
				for (int i = 0; i <= count; ++i) {
					const double t = std::min(s.length, i * grid);
					// The last point shows the voltage directly before the end, not the reset after it.
					const float v = valueAt(lane, i == count ? t - 1e-6 : t);
					low = std::min(low, (double) v);
					high = std::max(high, (double) v);
					if (i > 0 && i < count && v == valueAt(lane, t - grid) && v == valueAt(lane, std::min(s.length - 1e-6, t + grid)))
						continue;
					out += std::string(first ? "" : ",") + "[" + fixed(t) + "," + fixed(v) + "]";
					first = false;
				}
			}
			out += "],\"min\":" + fixed(low) + ",\"max\":" + fixed(high) + "}";
		}

		out += "],\"chords\":[";
		for (size_t i = 0; i < s.chords.size(); ++i)
			out += std::string(i ? "," : "") + "{\"a\":" + fixed(s.chords[i].a) + ",\"b\":" + fixed(s.chords[i].b) + ",\"name\":" + quoted(s.chords[i].name) + "}";

		out += "],\"events\":[";
		bool first = true;
		for (size_t i = 0; i < s.occurrences.size(); ++i) {
			const Occurrence& o = s.occurrences[i];
			if (!once(o))
				continue;
			out += std::string(first ? "" : ",") + "{\"lane\":" + std::to_string(o.lane) + ",\"line\":" + std::to_string(o.line)
				+ ",\"a\":" + fixed(o.a) + ",\"b\":" + fixed(o.b) + ",\"near\":" + (nearBoundary(o.a, o.b) ? "true" : "false")
				+ ",\"text\":" + quoted(sourceLine(o.line)) + "}";
			first = false;
		}
		return out + "]}";
	}

	static float valueAt(const Lane& lane, double t) {
		float v = (float) lane.start;
		for (size_t i = 0; i < lane.segs.size() && lane.segs[i].t <= t + EPS; ++i)
			v = lane.segs[i].value(t);
		return v;
	}
};

}  // namespace score
