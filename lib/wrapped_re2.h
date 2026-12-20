#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <napi.h>
#include <re2/re2.h>

#include "./addon_data.h"
#include "./util.h"

struct StrVal
{
	char *data;
	size_t size, length;
	size_t index, byteIndex;
	bool isBuffer, isValidIndex, isAscii;

	StrVal() : data(NULL), size(0), length(0), index(0), byteIndex(0), isBuffer(false), isValidIndex(false), isAscii(false) {}

	operator re2::StringPiece() const { return re2::StringPiece(data, size); }

	void setIndex(size_t newIndex = 0);
	void reset(char *dataPtr, size_t size, size_t length, size_t newIndex = 0, bool buffer = false, bool ascii = false);

	void clear()
	{
		isBuffer = isValidIndex = isAscii = false;
		size = length = index = byteIndex = 0;
		data = nullptr;
	}
};

struct BinaryData
{
	char *data;
	size_t size;
	bool isBinary;
};

inline bool isSharedArrayBuffer(const Napi::Value &arg)
{
	auto data = getAddonData(arg.Env());
	return data && callBrandGetter(data->sharedArrayBufferByteLength, arg);
}

// #233: bare (Shared)ArrayBuffers used to fall through to ToString() and match
// "[object ArrayBuffer]" — this makes the accepted set deliberate.
// for a caller that already knows the argument is an object
inline BinaryData getBinaryObjectData(const Napi::Value &arg)
{
	napi_env env = arg.Env();
	void *data = nullptr;
	size_t size = 0;
	// Node.js reports every ArrayBufferView as a buffer: Buffer, TypedArray, DataView.
	if (arg.IsBuffer())
	{
		check(env, napi_get_buffer_info(env, arg, &data, &size));
	}
	else if (arg.IsArrayBuffer())
	{
		check(env, napi_get_arraybuffer_info(env, arg, &data, &size));
	}
	else if (isSharedArrayBuffer(arg))
	{
		// Node-API reads a SharedArrayBuffer directly only in newer versions
		auto view = getAddonData(env)->uint8Array.New({arg});
		check(env, napi_get_buffer_info(env, view, &data, &size));
	}
	else
	{
		return {nullptr, 0, false};
	}
	if (!data)
	{
		// empty or detached backing store; a non-null pointer keeps
		// "binary but empty" distinguishable from "not binary"
		static char empty[1] = {'\0'};
		data = empty;
		size = 0;
	}
	return {static_cast<char *>(data), size, true};
}

inline BinaryData getBinaryData(const Napi::Value &arg)
{
	if (arg.Type() != napi_object)
	{
		return {nullptr, 0, false};
	}
	return getBinaryObjectData(arg);
}

inline bool isBinaryValue(const Napi::Value &arg)
{
	return arg.Type() == napi_object && (arg.IsBuffer() || arg.IsArrayBuffer() || isSharedArrayBuffer(arg));
}

class WrappedRE2
{
private:
	WrappedRE2(
		const re2::StringPiece &pattern,
		const re2::RE2::Options &options,
		const std::string &src,
		const bool &g,
		const bool &i,
		const bool &m,
		const bool &s,
		const bool &y,
		const bool &d) : regexp(pattern, options),
						 source(src),
						 global(g),
						 ignoreCase(i),
						 multiline(m),
						 dotAll(s),
						 sticky(y),
						 hasIndices(d),
						 lastIndex(0),
						 hasNonWordBoundary(pattern.find("\\B") != re2::StringPiece::npos) {}

	static Napi::Value New(const Napi::CallbackInfo &info);
	static Napi::Value ToString(const Napi::CallbackInfo &info);

	static Napi::Value GetSource(const Napi::CallbackInfo &info);
	static Napi::Value GetFlags(const Napi::CallbackInfo &info);
	static Napi::Value GetGlobal(const Napi::CallbackInfo &info);
	static Napi::Value GetIgnoreCase(const Napi::CallbackInfo &info);
	static Napi::Value GetMultiline(const Napi::CallbackInfo &info);
	static Napi::Value GetDotAll(const Napi::CallbackInfo &info);
	static Napi::Value GetUnicode(const Napi::CallbackInfo &info);
	static Napi::Value GetSticky(const Napi::CallbackInfo &info);
	static Napi::Value GetHasIndices(const Napi::CallbackInfo &info);
	static Napi::Value GetLastIndex(const Napi::CallbackInfo &info);
	static void SetLastIndex(const Napi::CallbackInfo &info);
	static Napi::Value GetInternalSource(const Napi::CallbackInfo &info);

	// RegExp methods
	static Napi::Value Exec(const Napi::CallbackInfo &info);
	static Napi::Value Test(const Napi::CallbackInfo &info);

	// String methods
	static Napi::Value Match(const Napi::CallbackInfo &info);
	static Napi::Value Replace(const Napi::CallbackInfo &info);
	static Napi::Value Search(const Napi::CallbackInfo &info);
	static Napi::Value Split(const Napi::CallbackInfo &info);

	// strict Unicode warning support
	static Napi::Value GetUnicodeWarningLevel(const Napi::CallbackInfo &info);
	static void SetUnicodeWarningLevel(const Napi::CallbackInfo &info);

public:
	~WrappedRE2();

	static Napi::Function Init(Napi::Env env);

	static inline WrappedRE2 *Unwrap(const Napi::Value &value)
	{
		return unwrapObject<WrappedRE2>(value);
	}

	// for methods: a wrong receiver throws, as RegExp methods do
	static inline WrappedRE2 *This(const Napi::CallbackInfo &info)
	{
		auto object = Unwrap(info.This());
		if (!object)
		{
			throw Napi::TypeError::New(info.Env(), "Illegal invocation");
		}
		return object;
	}

	enum UnicodeWarningLevels
	{
		NOTHING,
		WARN_ONCE,
		WARN,
		THROW
	};
	static std::atomic<UnicodeWarningLevels> unicodeWarningLevel;
	static std::atomic<bool> alreadyWarnedAboutUnicode;

	re2::RE2 regexp;
	std::string source;
	bool global;
	bool ignoreCase;
	bool multiline;
	bool dotAll;
	bool sticky;
	bool hasIndices;
	size_t lastIndex;
	bool hasNonWordBoundary; // an escaped backslash can set it too: only a slower search

	// RE2 searches bytes, so \B can match between the bytes of one character.
	bool findMatch(const re2::StringPiece &text, size_t start, size_t end, re2::RE2::Anchor anchor, re2::StringPiece *groups, int count) const
	{
		if (!hasNonWordBoundary || anchor != re2::RE2::UNANCHORED)
		{
			return regexp.Match(text, start, end, anchor, groups, count);
		}
		re2::StringPiece first;
		const auto match = count ? groups : &first;
		while (start <= end && regexp.Match(text, start, end, anchor, match, count ? count : 1))
		{
			const size_t position = match->data() - text.data();
			if (match->size() || position == end || (text[position] & 0xC0) != 0x80)
			{
				return true;
			}
			start = position + 1;
		}
		return false;
	}

	friend struct PrepareLastString;

private:
	// The UTF-8 copy of the last string. It outlives a call only while a
	// lastIndex-driven loop is in progress: Node-API has no weak reference to a string.
	Napi::Reference<Napi::Value> lastString;
	std::shared_ptr<char[]> lastCache;
	size_t lastCacheCapacity = 0;
	StrVal lastStringValue;

	void dropCache();
	Napi::Value prepareArgument(const Napi::Value &arg, bool ignoreLastIndex = false);
	void doneWithLastString(const Napi::Value &text, const std::shared_ptr<char[]> &cache);
};

// Holds its own view of the argument: a replacer function can re-enter the same RE2 object.
struct PrepareLastString
{
	PrepareLastString(WrappedRE2 *re2, const Napi::Value &arg, bool ignoreLastIndex = false) : re2(re2)
	{
		text = re2->prepareArgument(arg, ignoreLastIndex);
		str = re2->lastStringValue;
		cache = re2->lastCache;
	}

	~PrepareLastString()
	{
		// a Node-API failure must not leave a destructor
		try
		{
			re2->doneWithLastString(text, cache);
		}
		catch (...)
		{
		}
	}

	operator const StrVal &() const
	{
		return str;
	}

	operator StrVal &()
	{
		return str;
	}

	WrappedRE2 *re2;
	Napi::Value text;
	StrVal str;
	std::shared_ptr<char[]> cache;
};

// utilities

// leaves `from` on the first character start at or past `to`, so a later call resumes the same walk
inline size_t advanceUtf16(const char *&from, const char *to)
{
	size_t n = 0;
	while (from < to)
	{
		unsigned ch = *from & 0xFF;
		if (ch < 0x80)
		{
			++from;
			++n;
		}
		else if (ch < 0xE0)
		{
			from += 2;
			++n;
		}
		else if (ch < 0xF0)
		{
			from += 3;
			++n;
		}
		else
		{
			from += 4;
			n += 2;
		}
	}
	return n;
}

inline size_t getUtf16Length(const char *from, const char *to)
{
	return advanceUtf16(from, to);
}

// ASCII (and buffer) offsets are byte-identical to UTF-16 offsets, so the
// linear UTF-8 scan can be skipped entirely for those inputs.
inline size_t toUtf16Index(bool isAscii, const char *from, const char *to)
{
	return isAscii ? static_cast<size_t>(to - from) : getUtf16Length(from, to);
}

inline size_t getUtf8CharSize(char ch)
{
	return ((0xE5000000 >> ((ch >> 3) & 0x1E)) & 3) + 1;
}

// Buffer input is never re-encoded, so a lead byte can promise more continuation
// bytes than the input actually holds; use this form wherever the result indexes
// the buffer, or the read runs past the end (GHSA/#272).
inline size_t getUtf8CharSize(char ch, size_t remaining)
{
	size_t size = getUtf8CharSize(ch);
	return size < remaining ? size : remaining;
}

inline size_t getUtf16PositionByCounter(const char *data, size_t size, size_t from, size_t n)
{
	for (; n > 0 && from < size; --n)
	{
		size_t s = getUtf8CharSize(data[from]);
		from += s;
		if (s == 4 && n >= 2)
			--n; // this utf8 character will take two utf16 characters
				 // the decrement above is protected to avoid an overflow of an unsigned integer
	}
	return from > size ? size : from;
}
