#pragma once

#include <algorithm>

#include <nan.h>

// Tells V8 about RE2's DFA cache, so it collects dropped objects sooner. RE2 has
// no public API for the size of that cache, which grows only while it scans, so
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

	void reportText(size_t size)
	{
		if (size <= longest) return;
		longest = std::min(size, kMaxText);
		const int total = static_cast<int>(longest) * kCachePerByte;
		if (total == reported) return;
		Nan::AdjustExternalMemory(total - reported);
		reported = total;
	}

private:
	static constexpr size_t kMaxText = 64 * 1024;
	static constexpr int kCachePerByte = 4;

	size_t longest = 0;
	int reported = 0;
};
