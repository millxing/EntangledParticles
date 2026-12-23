#pragma once
// Reads and writes files whose path is in UTF-8, as all paths of Rack are.
//
// On Windows, std::ifstream, std::ofstream and stat() read the path in the code page of the system. They cannot open a
// file in a folder with other letters, for example C:\Users\Jürgen\Documents\Rack2. Rack changes fopen to a function
// that takes UTF-8 (see common.hpp), so all file access of the modules goes through fopen. Do not use the file streams
// of the standard library in a module.
#include <common.hpp>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <string>
#include <sys/stat.h>

// Reads the file, `limit` bytes at most. False if the file cannot be read. Then `content` does not change.
inline bool epReadFile(const std::string& path, std::string& content, size_t limit = (size_t) -1) {
	std::FILE* file = std::fopen(path.c_str(), "rb");
	if (!file)
		return false;
	std::string text;
	char block[16384];
	while (text.size() < limit) {
		const size_t count = std::fread(block, 1, std::min(sizeof(block), limit - text.size()), file);
		if (!count)
			break;
		text.append(block, count);
	}
	const bool good = !std::ferror(file);
	std::fclose(file);
	if (good)
		content.swap(text);
	return good;
}

// Makes the file, or replaces it. False if not all of `content` is in the file.
inline bool epWriteFile(const std::string& path, const std::string& content) {
	std::FILE* file = std::fopen(path.c_str(), "wb");
	if (!file)
		return false;
	const bool written = std::fwrite(content.data(), 1, content.size(), file) == content.size();
	return std::fclose(file) == 0 && written;
}

// The time of the last change of the file. False if there is no such file.
inline bool epFileTime(const std::string& path, std::time_t& time) {
	std::FILE* file = std::fopen(path.c_str(), "rb");
	if (!file)
		return false;
#if defined ARCH_WIN
	const int descriptor = _fileno(file);
#else
	const int descriptor = fileno(file);
#endif
	struct stat info;
	const bool good = fstat(descriptor, &info) == 0;
	std::fclose(file);
	if (good)
		time = info.st_mtime;
	return good;
}
