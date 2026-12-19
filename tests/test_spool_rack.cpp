// Headless sample browser and audio tests. All fixtures are generated locally.
#include "../src/Spool.cpp"
#include <cassert>
#include <chrono>
#include <fstream>

Plugin* pluginInstance = nullptr;
using S = Spool;

// Signed 16-bit PCM frames at 24 kHz. Stereo has an inverted right side.
static void writeWav(const std::string& name, int channels = 1, int frames = 4) {
	std::ofstream out(name, std::ios::binary);
	auto word = [&](int n) { out.put(n & 255); out.put((n >> 8) & 255); };
	auto dword = [&](int n) { word(n); word(n >> 16); };
	out.write("RIFF", 4);
	dword(36 + 2 * frames * channels);
	out.write("WAVEfmt ", 8);
	dword(16); word(1); word(channels);
	dword(24000); dword(48000 * channels); word(2 * channels); word(16);
	out.write("data", 4);
	dword(2 * frames * channels);
	for (int i = 1; i <= frames; ++i) {
		int value = frames == 4 ? i * 4096 : 4096 + i * 24;
		word(value);
		if (channels == 2) word(-value);
	}
	assert(out.good());
}

// AIFF: signed 16-bit PCM frames at 24 kHz, big-endian. `sowt` writes AIFF-C with little-endian samples.
// The sample rate is an 80-bit number. The values are the same as in writeWav().
static void writeAiff(const std::string& name, int channels = 1, int frames = 4, bool sowt = false) {
	std::ofstream out(name, std::ios::binary);
	auto word = [&](int n) { out.put((n >> 8) & 255); out.put(n & 255); };
	auto dword = [&](int n) { word(n >> 16); word(n); };
	const int data = 2 * frames * channels;
	const int comm = sowt ? 24 : 18;
	out.write("FORM", 4);
	dword(4 + (sowt ? 12 : 0) + 8 + comm + 8 + 8 + data);
	out.write(sowt ? "AIFC" : "AIFF", 4);
	if (sowt) {
		out.write("FVER", 4);
		dword(4);
		dword(0xA2805140);
	}
	out.write("COMM", 4);
	dword(comm);
	word(channels);
	dword(frames);
	word(16);
	// 24000 Hz = 0.732421875 * 2^15: exponent 16383 + 14, mantissa 0xBB80 at the top.
	word(0x400D); word(0xBB80); word(0); word(0); word(0);
	if (sowt) {
		out.write("sowt", 4);
		out.put(0); out.put(0);  // an empty name
	}
	out.write("SSND", 4);
	dword(8 + data);
	dword(0); dword(0);
	for (int i = 1; i <= frames; ++i) {
		int value = frames == 4 ? i * 4096 : 4096 + i * 24;
		for (int c = 0; c < channels; ++c) {
			int v = c ? -value : value;
			if (sowt) { out.put(v & 255); out.put((v >> 8) & 255); }
			else word(v);
		}
	}
	assert(out.good());
}

static void settle(S& m, std::string error = "") {
	m.updateSelection();
	for (int i = 0; i < 3000 && m.waiting; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		m.updateSelection();
	}
	if (!m.result || m.result->error != error) {
		std::fprintf(stderr, "Folder %s, file %s, expected '%s', got '%s'\n", m.selection.folder.c_str(),
			m.selection.file.c_str(), error.c_str(), m.result ? m.result->error.c_str() : "timeout");
		std::abort();
	}
}

static void command(S& m, S::Action a) {
	m.params[m.firstMenu + a].setValue(1);
	m.stepMenus(nullptr);
	assert(m.params[m.firstMenu + a].getValue() == 0);
}

static void browser(const std::string& root) {
	S m;
	auto source = m.paramQuantities[S::SOURCE];
	auto sample = m.paramQuantities[S::SAMPLE];
	source->setDisplayValueString(root + "/");
	auto* requested = m.dataToJson();
	settle(m);
	auto* ready = m.dataToJson();
	assert(json_equal(requested, ready)); // Loading must not invalidate RackMCP Undo.
	json_decref(requested);
	json_decref(ready);
	assert(m.bank->size() == 274 && m.selection.file == "001.wav");
	m.params[S::SAMPLE].setValue(270);
	settle(m);
	assert(sample->getDisplayValueString() == "270/274 270.wav");
	command(m, S::NEXT);
	settle(m);
	assert(m.selection.file == "A/hit.WAV");
	sample->setDisplayValueString("hit.WAV");
	settle(m, "Use subfolder/name");
	sample->setDisplayValueString("B/hit.WAV");
	settle(m);
	assert(m.selection.number == 272);
	sample->setDisplayValueString("snare.wav");
	settle(m);
	assert(m.selection.file == "B/snare.wav");
	command(m, S::RANDOM);
	settle(m, m.selection.file == "bad.wav" ? "Cannot read file" : "");
	assert(m.selection.file != "B/snare.wav");
	m.choose(999);
	settle(m, "Index out of range");
	sample->setDisplayValueString("missing.wav");
	settle(m, "File not found");
	m.choose(1);
	settle(m);
	command(m, S::PREVIOUS);
	settle(m, "Cannot read file");
	assert(m.selection.file == "bad.wav");
	command(m, S::NEXT);
	settle(m);
	assert(m.selection.number == 1);

	// Name-based recall survives changes to the sort order.
	m.choose(260);
	settle(m);
	auto* j = m.dataToJson();
	writeWav(root + "/000.wav");
	m.dataFromJson(j);
	json_decref(j);
	settle(m);
	assert(m.selection.file == "260.wav" && m.selection.number == 261);
	writeWav(root + "/A/260.wav");
	assert(system::remove(root + "/260.wav"));
	command(m, S::REFRESH);
	settle(m, "File not found");
	m.params[m.firstMenu + S::REFRESH + 1].setValue(0);
	m.stepMenus(nullptr);
	m.updateSelection();
	m.choose(1);
	settle(m);
	assert(!m.recursive && m.bank->size() == 271);

	source->setDisplayValueString(root + "/missing");
	settle(m, "Folder unavailable");
	for (int i = 0; i < 50; ++i) {
		source->setDisplayValueString(root);
		m.loader.audio();
	}
	source->setDisplayValueString(root + "/A/hit.WAV");
	settle(m);
	assert(m.selection.file == "hit.WAV" && m.loader.audio().channels == 2);
	float oldSource = m.params[S::SOURCE].getValue();
	source->setDisplayValueString(root + "/B");
	settle(m);
	m.params[S::SOURCE].setValue(oldSource);
	settle(m);
	assert(m.selection.folder == root + "/A" && m.selection.file == "hit.WAV");
	m.onReset();
	settle(m);
	assert(m.loader.audio().frames == 0 && m.selection.folder.empty());
}

static void playback(const std::string& root) {
	S m;
	// Off must preserve the exact raw frame values, including very short clips.
	m.params[17].setValue(0);
	m.stepMenus(nullptr);
	assert(m.declick == 0);
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (auto& o : m.outputs) o.channels = 1;
	auto tick = [&]() {
		m.process(args);
		++args.frame;
		return m.outputs[S::LEFT_OUT].getVoltage();
	};
	auto eoc = [&]() { return m.outputs[S::EOC_OUT].getVoltage(); };
	m.openSource(root + "/A/hit.WAV");
	settle(m);
	assert(tick() == 0.f);
	command(m, S::PLAY);
	assert(tick() == .625f && m.outputs[S::RIGHT_OUT].getVoltage() == -.625f);
	for (int i = 0; i < 6; ++i) tick();
	assert(eoc() == 0);
	assert(tick() == 2.5f && eoc() == 10);
	assert(tick() == 0);
	m.params[S::REVERSE].setValue(1);
	command(m, S::PLAY);
	assert(tick() == 2.5f);
	for (int i = 0; i < 6; ++i) tick();
	assert(eoc() == 0);
	assert(tick() == .625f && eoc() == 10);
	m.outputs[S::RIGHT_OUT].channels = 0;
	command(m, S::PLAY);
	assert(tick() == 0); // Opposite polarities cancel in mono.
	m.openSource(root + "/001.wav");
	settle(m);
	m.params[S::REVERSE].setValue(0);
	m.params[S::MODE].setValue(S::LOOP);
	m.params[S::TUNE].setValue(12);
	m.params[S::START].setValue(.25f);
	m.params[S::END].setValue(.75f);
	command(m, S::PLAY);
	assert(tick() == 1.25f && tick() == 1.875f && tick() == 1.25f);
	command(m, S::STOP);
	assert(tick() == 0.f);

	m.params[S::START].setValue(0);
	m.params[S::END].setValue(1);
	m.params[S::TUNE].setValue(0);
	m.params[S::MODE].setValue(S::GATE);
	auto& trig = m.inputs[S::TRIG_IN];
	trig.channels = 16;
	m.inputs[S::PITCH_IN].channels = 16;
	m.inputs[S::PITCH_IN].setVoltage(1, 15);
	m.inputs[S::LEVEL_IN].channels = 1;
	m.inputs[S::LEVEL_IN].setVoltage(5);
	tick();
	trig.setVoltage(10, 15);
	auto& left = m.outputs[S::LEFT_OUT];
	assert(tick() == 0 && left.getChannels() == 16 && left.getVoltage(15) == .3125f);
	tick();
	assert(left.getVoltage(15) == .625f);
	for (int i = 0; i < 3; ++i) tick();
	assert(left.getVoltage(15) == .3125f);
	trig.setVoltage(0, 15);
	tick();
	assert(left.getVoltage(15) == 0);
	trig.setVoltage(10, 0);
	assert(tick() > 0);
	m.openSource(root + "/bad.wav");
	assert(tick() == 0);
	settle(m, "Cannot read file");
	assert(tick() == 0);
}

// GATE mode with a cable at TRIG: PLAY plays one time, as in ONCE. A TRIG edge
// still makes the voice follow the gate.
static void gatePlay(const std::string& root) {
	S m;
	m.params[17].setValue(0);
	m.stepMenus(nullptr);
	Module::ProcessArgs args{};
	args.sampleRate = 48000;
	args.sampleTime = 1.f / args.sampleRate;
	for (auto& o : m.outputs) o.channels = 1;
	auto tick = [&]() {
		m.process(args);
		++args.frame;
		return m.outputs[S::LEFT_OUT].getVoltage();
	};
	auto eoc = [&]() { return m.outputs[S::EOC_OUT].getVoltage(); };
	m.openSource(root + "/A/hit.WAV");
	settle(m);
	m.params[S::MODE].setValue(S::GATE);
	auto& trig = m.inputs[S::TRIG_IN];
	trig.channels = 1;
	trig.setVoltage(0);
	tick();
	command(m, S::PLAY);
	assert(tick() == .625f); // The low gate does not stop the voice.
	for (int i = 0; i < 6; ++i) assert(tick() != 0.f && eoc() == 0);
	assert(tick() == 2.5f && eoc() == 10); // Ends at END with an EOC pulse.
	assert(tick() == 0.f);
	// PLAY started a voice, then a TRIG edge restarts it: follow the gate.
	command(m, S::PLAY);
	assert(tick() == .625f);
	trig.setVoltage(10);
	assert(tick() == .625f);
	for (int i = 0; i < 20; ++i) tick(); // Loops while the gate is high.
	assert(tick() != 0.f);
	trig.setVoltage(0);
	tick();
	assert(tick() == 0.f);
	// A TRIG-started voice stops when the gate falls.
	trig.setVoltage(10);
	assert(tick() == .625f);
	tick();
	trig.setVoltage(0);
	tick();
	assert(tick() == 0.f && eoc() == 0);
	// STOP stops a voice that PLAY started.
	command(m, S::PLAY);
	assert(tick() == .625f);
	command(m, S::STOP);
	tick();
	assert(tick() == 0.f);
}

// A ramp with discontinuities at both ends makes clicks measurable without
// relying on a particular drum library. Frame counts include the EOC frame.
static void declick(const std::string& root, int rate) {
	S m;
	Module::ProcessArgs args{};
	args.sampleRate = rate;
	args.sampleTime = 1.f / rate;
	for (auto& output : m.outputs) output.channels = 1;
	m.openSource(root + "/ramp.wav");
	settle(m);
	auto tick = [&]() {
		m.process(args);
		++args.frame;
		float l = m.outputs[S::LEFT_OUT].getVoltage();
		assert(std::abs(l + m.outputs[S::RIGHT_OUT].getVoltage()) < 1e-5f);
		return l;
	};
	auto play = [&]() { command(m, S::PLAY); return tick(); };
	auto eoc = [&]() { return m.outputs[S::EOC_OUT].getVoltage() > 0; };
	for (int reverse : {0, 1}) {
		m.params[S::REVERSE].setValue(reverse);
		m.params[S::END].setValue(reverse ? .75f : 1.f);
		m.params[S::START].setValue(reverse ? .25f : 0.f);
		m.params[S::TUNE].setValue(reverse ? 12.f : 0.f);
		int length = int(std::ceil(rate * (reverse ? .005 : .020)));
		float last = play();
		assert(last > .6f); // Do not fade in a fresh drum attack.
		for (int i = 1; i < length; ++i) {
			assert(!eoc());
			float current = tick();
			assert(std::abs(current - last) < .06f);
			last = current;
		}
		// At 44.1 kHz the fractional source position can round just short
		// of the boundary. Playback must still end within one output frame.
		if (!eoc()) {
			assert(std::abs(last) < .0001f);
			last = tick();
		}
		assert(eoc());
		assert(std::abs(last - tick()) < .0001f);
	}
	m.params[S::REVERSE].setValue(0);
	m.params[S::END].setValue(1);
	m.params[S::START].setValue(0);
	m.params[S::TUNE].setValue(0);
	m.params[S::MODE].setValue(S::LOOP);
	float last = play();
	for (int i = 1; i < rate / 50; ++i) last = tick();
	if (!eoc()) last = tick();
	assert(eoc() && last > 2.f);
	assert(std::abs(last - tick()) < .001f); // Loop seam.
	for (int i = 0; i < rate / 100; ++i) last = tick();
	assert(std::abs(last - play()) < .001f); // Retrigger.
	for (int i = 0; i < rate / 100; ++i) last = tick();
	command(m, S::STOP);
	assert(std::abs(last - tick()) < .001f);
	for (int i = 0; i < rate / 250; ++i) last = tick();
	assert(last == 0);
	m.params[S::MODE].setValue(S::GATE);
	auto& trig = m.inputs[S::TRIG_IN];
	trig.channels = 1;
	tick();
	trig.setVoltage(10);
	for (int i = 0; i < rate / 100; ++i) last = tick();
	trig.setVoltage(0);
	assert(last > 1.f && std::abs(last - tick()) < .001f);
	for (int i = 0; i < rate / 250; ++i) last = tick();
	assert(last == 0);

	// A new trigger can interrupt an unfinished transition. Repeated cuts
	// must stay inside the sample's amplitude range.
	m.params[S::MODE].setValue(S::ONCE);
	for (int i = 0; i < rate / 4; ++i) {
		trig.setVoltage(i % 8 == 0 ? 10.f : 0.f);
		assert(std::abs(tick()) < 2.5f);
	}
}

// Compare the LEVEL jack against a separate linear VCA after Spool. Use
// opposite changes in two voices, including an accent cut short by a ghost hit.
static void velocity(const std::string& root, int rate) {
	S dry, wet;
	Module::ProcessArgs args{};
	args.sampleRate = rate;
	args.sampleTime = 1.f / rate;
	for (auto* m : {&dry, &wet}) {
		m->openSource(root + "/ramp.wav");
		settle(*m);
		m->inputs[S::TRIG_IN].channels = 2;
		for (auto& out : m->outputs) out.channels = 1;
	}
	auto& cv = wet.inputs[S::LEVEL_IN];
	cv.channels = 2;
	auto tick = [&](bool hit) {
		for (auto* m : {&dry, &wet}) {
			for (int c = 0; c < 2; ++c)
				m->inputs[S::TRIG_IN].setVoltage(hit ? 10.f : 0.f, c);
			m->process(args);
		}
		++args.frame;
	};
	auto check = [&](int c, float gain) {
		for (int out : {S::LEFT_OUT, S::RIGHT_OUT}) {
			float x = dry.outputs[out].getVoltage(c);
			assert(std::abs(x) > .1f);
			assert(std::abs(wet.outputs[out].getVoltage(c) - x * gain) < 2e-5f);
		}
	};
	cv.setVoltage(10, 0);
	cv.setVoltage(0, 1);
	tick(false);
	for (int i = 0; i < rate / 100; ++i) tick(i == 0);
	check(0, 1);
	check(1, 0);
	cv.setVoltage(0, 0);
	cv.setVoltage(10, 1);
	for (int i = 0; i < rate / 100; ++i) {
		tick(i == 0);
		float rise = std::min(1.f, (i + 1) / (.005f * rate));
		check(0, 1.f - rise);
		check(1, rise);
	}
	// A half-range change takes half the time. The CV keeps moving at rest.
	cv.channels = 1;
	cv.setVoltage(5);
	for (int i = 0; i < rate / 40; ++i) tick(false);
	tick(true);
	check(0, .5f);
	check(1, .5f);
	assert(wet.paramQuantities.at(18)->name == "Menu: Level CV slew");
	wet.params[18].setValue(0);
	wet.stepMenus(nullptr);
	cv.setVoltage(.1f);
	tick(false);
	check(0, .01f);
	cv.setVoltage(12.f);
	tick(false);
	check(1, 1.f);
	cv.setVoltage(-1.f);
	tick(false);
	check(1, 0.f);
	cv.channels = 0;
	tick(false);
	check(0, 1.f);
}

// AIFF files: the folder list has them, and their sound is the same as the sound of the WAV file.
static void aiff(const std::string& root) {
	assert(system::createDirectory(root));
	assert(system::createDirectory(root + "/sub"));
	writeWav(root + "/a.wav", 2);
	writeAiff(root + "/b.aif", 2);
	writeAiff(root + "/c.AIFF");
	writeAiff(root + "/sub/d.aifc", 2, 4, true);
	std::ofstream(root + "/e.aif") << "invalid";
	std::ofstream(root + "/f.txt") << "text";
	std::ofstream(root + "/b.aif.asd") << "analysis file of a DAW";
	assert(spool::sampleExtension(".wav") && spool::sampleExtension(".WAV") && spool::sampleExtension(".aif")
		&& spool::sampleExtension(".Aiff") && spool::sampleExtension(".aifc"));
	assert(!spool::sampleExtension(".asd") && !spool::sampleExtension(".txt") && !spool::sampleExtension("") && !spool::sampleExtension(".mp3"));
	S m;
	m.openSource(root);
	settle(m);
	assert(m.bank->size() == 5 && m.selection.file == "a.wav");
	assert((*m.bank)[1] == "b.aif" && (*m.bank)[2] == "c.AIFF" && (*m.bank)[3] == "e.aif" && (*m.bank)[4] == "sub/d.aifc");
	const std::vector<float> wav = m.loader.audio().samples;
	assert(m.loader.audio().channels == 2 && m.loader.audio().frames == 4 && m.loader.audio().rate == 24000);
	assert(std::fabs(wav[0] - 4096 / 32768.f) < 1e-6f && std::fabs(wav[1] + 4096 / 32768.f) < 1e-6f);
	// The stereo AIFF file, and the AIFF-C file with little-endian samples: the same frames.
	for (const char* name : {"b.aif", "sub/d.aifc"}) {
		m.paramQuantities[S::SAMPLE]->setDisplayValueString(name);
		settle(m);
		assert(m.selection.file == name);
		const auto& clip = m.loader.audio();
		assert(clip.channels == 2 && clip.frames == 4 && clip.rate == 24000 && clip.samples.size() == wav.size());
		for (size_t i = 0; i < wav.size(); ++i) assert(std::fabs(clip.samples[i] - wav[i]) < 1e-6f);
	}
	// A mono AIFF file with an extension in capital letters.
	m.choose(3);
	settle(m);
	assert(m.selection.file == "c.AIFF" && m.loader.audio().channels == 1 && m.loader.audio().frames == 4);
	assert(std::fabs(m.loader.audio().samples[3] - 16384 / 32768.f) < 1e-6f);
	// A path of one AIFF file: its folder and the file.
	m.openSource(root + "/sub/d.aifc");
	settle(m);
	assert(m.selection.folder == root + "/sub" && m.selection.file == "d.aifc" && m.bank->size() == 1);
	// A file that is not AIFF.
	m.openSource(root + "/e.aif");
	settle(m, "Cannot read file");
	// Patch recall of an AIFF file.
	m.openSource(root + "/b.aif");
	settle(m);
	json_t* saved = m.dataToJson();
	S copy;
	copy.dataFromJson(saved);
	json_decref(saved);
	settle(copy);
	assert(copy.selection.file == "b.aif" && copy.loader.audio().frames == 4);
}

int main() {
	std::string dir = system::join(system::getTempDirectory(),
		"spool-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	assert(system::createDirectory(dir));
	aiff(dir + "-aiff");
	system::removeRecursively(dir + "-aiff");
	for (auto child : {"/A", "/B", "/.hidden"}) assert(system::createDirectory(dir + child));
	for (int i = 1; i <= 270; ++i) writeWav(dir + string::f("/%03d.wav", i));
	writeWav(dir + "/.hidden/test.wav");
	writeWav(dir + "/A/hit.WAV", 2);
	writeWav(dir + "/B/hit.WAV");
	writeWav(dir + "/B/snare.wav");
	std::ofstream(dir + "/bad.wav") << "invalid";
	browser(dir);
	playback(dir);
	gatePlay(dir);
	writeWav(dir + "/ramp.wav", 2, 480);
	for (int rate : {48000, 44100, 96000}) {
		declick(dir, rate);
		velocity(dir, rate);
	}
	system::removeRecursively(dir);
	std::puts("Spool browser, AIFF, patch recall, playback, velocity and 16-voice tests passed.");
}
