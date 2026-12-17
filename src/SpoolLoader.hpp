#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace spool {

// The file types that Spool plays: WAV, and AIFF (.aif, .aiff, .aifc). `extension` has its dot.
inline bool sampleExtension(std::string extension) {
	for (auto& c : extension)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return extension == ".wav" || extension == ".aif" || extension == ".aiff" || extension == ".aifc";
}

// The index stores names, not decoded audio. Each request describes a selection
// completely, including during a scan, so a newer request can replace it.
using Bank = std::vector<std::string>;
struct Selection {
	std::string folder;
	std::string file; // relative to folder, preferred over number for patch recall
	int number = 1;
	bool recursive = true;
	bool matchBasename = false; // Only for a name entered by the user, never for saved paths.
};

struct Clip {
	std::vector<float> samples;
	int channels = 0;
	int rate = 0;
	int frames = 0;
	uint64_t generation = 0;
};

struct Result {
	std::shared_ptr<const Bank> bank;
	Selection selection;
	std::string error;
	std::array<float, 320> peaks{};
	float seconds = 0.f;
	int channels = 0;
	uint64_t generation = 0;
};

// Three slots, each owned exclusively by one of the loader, mailbox or engine.
// Only the worker allocates or frees PCM. The engine never waits for the disk.
class Loader {
	static const int DIRTY = 4;
	Clip clips[3];
	int front = 0, back = 2;
	std::atomic<int> middle{1};
	std::atomic<uint64_t> latest{0};
	std::atomic<bool> stopping{false};
	std::mutex mutex;
	std::condition_variable wake;
	Selection request;
	std::shared_ptr<const Bank> reuse;
	std::shared_ptr<const Result> completed;
	std::thread worker;

	void run();
	void read(Result& result, Clip& clip);
	bool cancelled(uint64_t id) const { return stopping || id != latest; }
public:
	~Loader();
	uint64_t load(const Selection& selection, std::shared_ptr<const Bank> bank = {});
	std::shared_ptr<const Result> poll(uint64_t id);

	// Only the engine may call this. A changed generation immediately silences
	// the old file, even when the next file is missing or still loading.
	const Clip& audio() {
		if (middle.load(std::memory_order_relaxed) & DIRTY)
			front = middle.exchange(front, std::memory_order_acq_rel) & 3;
		return clips[front];
	}
	uint64_t requested() const { return latest.load(std::memory_order_acquire); }
};
}
