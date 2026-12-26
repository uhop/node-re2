#pragma once

#include <algorithm>

#include <nan.h>

// Tells V8 about RE2's memory, so it collects dropped objects sooner. RE2 has no
// public API for the size of its DFA cache, which grows only while it scans, so
// the longest text stands in for it. A flat size slows down every construction.
class ExternalMemory
{
public:
	ExternalMemory() = default;
	~ExternalMemory()
	{
		if (reported) Nan::AdjustExternalMemory(-reported);
	}

	ExternalMemory(const ExternalMemory &) = delete;
	ExternalMemory &operator=(const ExternalMemory &) = delete;

	// for a set: its many compiled patterns outweigh the cache
	void reportPatterns(size_t size)
	{
		patterns = std::min(size, kMaxPatterns);
		update();
	}

	void reportText(size_t size)
	{
		if (size <= longest) return;
		longest = std::min(size, kMaxText);
		update();
	}

private:
	static constexpr size_t kMaxText = 64 * 1024, kMaxPatterns = 1024 * 1024;
	static constexpr int kCachePerByte = 4, kProgramPerByte = 32;

	void update()
	{
		const int total = static_cast<int>(patterns) * kProgramPerByte + static_cast<int>(longest) * kCachePerByte;
		if (total == reported) return;
		Nan::AdjustExternalMemory(total - reported);
		reported = total;
	}

	size_t patterns = 0, longest = 0;
	int reported = 0;
};
