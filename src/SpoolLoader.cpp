#include "SpoolLoader.hpp"
#include <ghc/filesystem.hpp>
#include <cmath>
#include <cstring>
#include <stdexcept>

#define DR_WAV_IMPLEMENTATION
#define DRWAV_API static inline
#define DRWAV_PRIVATE static
#include "../vendor/dr_wav.h"

namespace spool {
namespace fs = ghc::filesystem;

Loader::~Loader() {
	if (worker.joinable()) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		wake.notify_one();
		worker.join();
	}
}

uint64_t Loader::load(const Selection& selection, std::shared_ptr<const Bank> bank) {
	std::lock_guard<std::mutex> lock(mutex);
	request = selection;
	reuse = std::move(bank);
	uint64_t id = ++latest;
	if (!worker.joinable()) worker = std::thread(&Loader::run, this);
	wake.notify_one();
	return id;
}

std::shared_ptr<const Result> Loader::poll(uint64_t id) {
	std::lock_guard<std::mutex> lock(mutex);
	return completed && completed->generation == id ? completed : nullptr;
}

void Loader::run() {
	uint64_t seen = 0;
	for (;;) {
		Result result;
		Clip clip;
		{
			std::unique_lock<std::mutex> lock(mutex);
			wake.wait(lock, [&]() { return stopping || seen != latest; });
			if (stopping) return;
			seen = latest;
			result.generation = seen;
			result.selection = request;
			result.bank = std::move(reuse);
		}
		try {
			read(result, clip);
		}
		catch (const std::exception& e) {
			clip = Clip();
			result.error = e.what();
		}
		if (cancelled(seen)) continue;
		clip.generation = seen;
		clips[back] = std::move(clip);
		back = middle.exchange(back | DIRTY, std::memory_order_acq_rel) & 3;
		clips[back] = Clip();
		auto ready = std::make_shared<Result>(std::move(result));
		std::lock_guard<std::mutex> lock(mutex);
		completed = std::move(ready);
	}
}

// dr_wav reads WAV, and also AIFF and AIFF-C.
static bool sampleName(const fs::path& path) {
	return sampleExtension(path.extension().string());
}

struct Decoder {
	drwav wav{};
	bool opened = false;
	~Decoder() { if (opened) drwav_uninit(&wav); }
};

void Loader::read(Result& result, Clip& clip) {
	auto& sel = result.selection;
	if (sel.folder.empty()) return;
	const fs::path root = fs::u8path(sel.folder);
	if (!root.is_absolute() || !fs::is_directory(root))
		throw std::runtime_error("Folder unavailable");
	if (!result.bank) {
		auto files = std::make_shared<Bank>();
		fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied), end;
		for (; it != end; ++it) {
			if (cancelled(result.generation)) return;
			const auto& path = it->path();
			bool hidden = path.filename().u8string()[0] == '.';
			if (hidden || !sel.recursive) it.disable_recursion_pending();
			if (hidden || !sampleName(path) || !it->is_regular_file()) continue;
			files->push_back(path.lexically_relative(root).generic_u8string());
		}
		std::sort(files->begin(), files->end());
		result.bank = files;
	}
	const auto& files = *result.bank;
	if (files.empty()) throw std::runtime_error("No WAV or AIFF files");
	if (!sel.file.empty()) {
		auto pos = std::lower_bound(files.begin(), files.end(), sel.file);
		if (pos == files.end() || *pos != sel.file) {
			// A bare name is accepted only when it identifies one nested file.
			if (!sel.matchBasename || sel.file.find('/') != std::string::npos) throw std::runtime_error("File not found");
			pos = files.end();
			for (auto i = files.begin(); i != files.end(); ++i) {
				if (i->compare(i->find_last_of('/') + 1, std::string::npos, sel.file)) continue;
				if (pos != files.end()) throw std::runtime_error("Use subfolder/name");
				pos = i;
			}
			if (pos == files.end()) throw std::runtime_error("File not found");
		}
		sel.number = int(pos - files.begin()) + 1;
	}
	if (sel.number < 1 || size_t(sel.number) > files.size())
		throw std::runtime_error("Index out of range");
	sel.file = files[sel.number - 1];
	sel.matchBasename = false;

	const auto path = root / fs::u8path(sel.file);
	Decoder decoder;
	auto& wav = decoder.wav;
#ifdef _WIN32
	decoder.opened = drwav_init_file_w(&wav, path.wstring().c_str(), nullptr);
#else
	decoder.opened = drwav_init_file(&wav, path.c_str(), nullptr);
#endif
	if (!decoder.opened) throw std::runtime_error("Cannot read file");
	if (wav.channels < 1 || wav.channels > 2 || !wav.sampleRate || !wav.totalPCMFrameCount)
		throw std::runtime_error("Need mono/stereo file");
	// Bound decoded storage per clip, including files with damaged headers.
	if (wav.totalPCMFrameCount > (256u << 20) / sizeof(float) / wav.channels)
		throw std::runtime_error("Over 256 MB decoded");
	clip.channels = wav.channels;
	clip.rate = wav.sampleRate;
	clip.frames = int(wav.totalPCMFrameCount);
	clip.samples.resize(size_t(clip.frames) * clip.channels);
	for (int start = 0; start < clip.frames;) {
		if (cancelled(result.generation)) return;
		int count = std::min(16384, clip.frames - start);
		auto* out = clip.samples.data() + start * clip.channels;
		if (drwav_read_pcm_frames_f32(&wav, count, out) != uint64_t(count))
			throw std::runtime_error("Incomplete file");
		for (int n = 0; n < count * clip.channels; ++n) {
			float& value = out[n];
			uint32_t bits;
			std::memcpy(&bits, &value, sizeof(bits));
			if ((bits & 0x7f800000u) == 0x7f800000u) value = 0.f;
			value = std::max(-1.f, std::min(value, 1.f));
			auto& peak = result.peaks[size_t(start + n / clip.channels) * result.peaks.size() / clip.frames];
			peak = std::max(peak, std::fabs(value));
		}
		start += count;
	}
	result.seconds = float(clip.frames) / clip.rate;
	result.channels = clip.channels;
}
}
