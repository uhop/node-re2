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
		program = static_cast<int>(std::min(size, kMaxPatterns)) * kProgramPerByte;
		update();
	}

	// for an object: a small program isn't worth the time of a call to V8
	void reportProgram(int instructions)
	{
		if (instructions < kLargeProgram) return;
		program = std::min(instructions, kMaxProgram) * kProgramPerInstruction;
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
	static constexpr int kLargeProgram = 512, kMaxProgram = 16 * 1024, kProgramPerInstruction = 64;

	void update()
	{
		const int total = program + static_cast<int>(longest) * kCachePerByte;
		if (total == reported) return;
		Nan::AdjustExternalMemory(total - reported);
		reported = total;
	}

	size_t longest = 0;
	int program = 0, reported = 0;
};
