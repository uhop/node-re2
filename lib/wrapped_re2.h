#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <nan.h>
#include <re2/re2.h>

#include "./external_memory.h"
#include "./isolate_data.h"

struct StrVal
{
	char *data;
	size_t size, length;
	size_t index, byteIndex;
	bool isBuffer, isValidIndex, isBad, isAscii;

	StrVal() : data(NULL), size(0), length(0), index(0), byteIndex(0), isBuffer(false), isValidIndex(false), isBad(false), isAscii(false) {}

	operator re2::StringPiece() const { return re2::StringPiece(data, size); }

	void setIndex(size_t newIndex = 0);
	size_t toIndex(const char *position) const;
	void reset(char *dataPtr, size_t size, size_t length, size_t newIndex = 0, bool buffer = false, bool ascii = false);

	void clear()
	{
		isBad = isBuffer = isValidIndex = isAscii = false;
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

// #233: bare (Shared)ArrayBuffers used to fall through to ToString() and match
// "[object ArrayBuffer]"; views only worked because Buffer's C++ API takes any
// ArrayBufferView — this makes the accepted set deliberate.
inline BinaryData getBinaryData(const v8::Local<v8::Value> &arg)
{
	char *data = nullptr;
	size_t size = 0;
	if (node::Buffer::HasInstance(arg))
	{
		data = node::Buffer::Data(arg);
		size = node::Buffer::Length(arg);
	}
	else if (arg->IsArrayBufferView())
	{
		auto view = arg.As<v8::ArrayBufferView>();
		data = static_cast<char *>(view->Buffer()->Data()) + view->ByteOffset();
		size = view->ByteLength();
	}
	else if (arg->IsArrayBuffer())
	{
		auto buffer = arg.As<v8::ArrayBuffer>();
		data = static_cast<char *>(buffer->Data());
		size = buffer->ByteLength();
	}
	else if (arg->IsSharedArrayBuffer())
	{
		auto buffer = arg.As<v8::SharedArrayBuffer>();
		data = static_cast<char *>(buffer->Data());
		size = buffer->ByteLength();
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
	return {data, size, true};
}

inline bool isBinaryValue(const v8::Local<v8::Value> &arg)
{
	return arg->IsArrayBufferView() || arg->IsArrayBuffer() || arg->IsSharedArrayBuffer();
}

// the copies of an object share it: RE2 is immutable, apart from its own cache
struct CompiledPattern
{
	CompiledPattern(const re2::StringPiece &pattern, const re2::RE2::Options &options) : regexp(pattern, options)
	{
		externalMemory.reportProgram(regexp.ProgramSize());
	}

	// the same pattern that skips whole characters itself, or null when it doesn't compile
	const re2::RE2 *getByCharacter()
	{
		if (!byCharacter)
		{
			byCharacter = std::make_unique<re2::RE2>("(?s:.*?)(" + regexp.pattern() + ")", regexp.options());
		}
		return byCharacter->ok() ? byCharacter.get() : nullptr;
	}

	const re2::RE2 regexp;
	ExternalMemory externalMemory;

private:
	std::unique_ptr<re2::RE2> byCharacter;
};

inline bool isInsideCharacter(const re2::StringPiece &match, const re2::StringPiece &text, size_t end)
{
	const size_t position = match.data() - text.data();
	return match.empty() && position < end && (text[position] & 0xC0) == 0x80;
}

bool findByCharacter(const re2::RE2 &byCharacter, const re2::StringPiece &text, size_t start, size_t end, re2::StringPiece *groups, int count);

class WrappedRE2 : public Nan::ObjectWrap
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
		const bool &d) : compiled(std::make_shared<CompiledPattern>(pattern, options)),
						 regexp(compiled->regexp),
						 source(src),
						 global(g),
						 ignoreCase(i),
						 multiline(m),
						 dotAll(s),
						 sticky(y),
						 hasIndices(d),
						 lastIndex(0),
						 hasNonWordBoundary(pattern.find("\\B") != re2::StringPiece::npos) {}

	WrappedRE2(const WrappedRE2 &original, bool g, bool y, bool d) : compiled(original.compiled),
																	 regexp(compiled->regexp),
																	 source(original.source),
																	 global(g),
																	 ignoreCase(original.ignoreCase),
																	 multiline(original.multiline),
																	 dotAll(original.dotAll),
																	 sticky(y),
																	 hasIndices(d),
																	 lastIndex(0),
																	 hasNonWordBoundary(original.hasNonWordBoundary) {}

	static NAN_METHOD(New);
	static NAN_METHOD(ToString);

	static NAN_GETTER(GetSource);
	static NAN_GETTER(GetFlags);
	static NAN_GETTER(GetGlobal);
	static NAN_GETTER(GetIgnoreCase);
	static NAN_GETTER(GetMultiline);
	static NAN_GETTER(GetDotAll);
	static NAN_GETTER(GetUnicode);
	static NAN_GETTER(GetSticky);
	static NAN_GETTER(GetHasIndices);
	static NAN_GETTER(GetLastIndex);
	static NAN_SETTER(SetLastIndex);
	static NAN_GETTER(GetInternalSource);
	static NAN_GETTER(GetGroupNames);

	// RegExp methods
	static NAN_METHOD(Exec);
	static NAN_METHOD(Test);
	static NAN_METHOD(Offsets);

	// String methods
	static NAN_METHOD(Match);
	static NAN_METHOD(Replace);
	static NAN_METHOD(Search);
	static NAN_METHOD(Split);

	// strict Unicode warning support
	static NAN_GETTER(GetUnicodeWarningLevel);
	static NAN_SETTER(SetUnicodeWarningLevel);

public:
	~WrappedRE2();

	static v8::Local<v8::Function> Init();

	static inline bool HasInstance(v8::Local<v8::Object> object)
	{
		auto isolate = v8::Isolate::GetCurrent();
		auto data = getAddonData(isolate);
		if (!data || data->re2Tpl.IsEmpty()) return false;
		return data->re2Tpl.Get(isolate)->HasInstance(object);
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

	const std::shared_ptr<CompiledPattern> compiled;
	const re2::RE2 &regexp;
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
		if (!count)
		{
			groups = &first;
			count = 1;
		}
		while (start <= end && regexp.Match(text, start, end, anchor, groups, count))
		{
			if (!isInsideCharacter(*groups, text, end))
			{
				return true;
			}
			start = groups->data() - text.data() + 1;
			if (const auto byCharacter = compiled->getByCharacter())
			{
				// skipping such matches one by one takes quadratic time
				return findByCharacter(*byCharacter, text, start, end, groups, count);
			}
		}
		return false;
	}

	friend struct PrepareLastString;

private:
	Nan::Persistent<v8::Value> lastString; // weak pointer
	Nan::Persistent<v8::Object> lastCache; // weak pointer
	StrVal lastStringValue, smallStringValue;

	void dropCache();
	StrVal &prepareArgument(const v8::Local<v8::Value> &arg, bool ignoreLastIndex = false);
	void doneWithLastString();
};

struct PrepareLastString
{
	PrepareLastString(WrappedRE2 *re2, const v8::Local<v8::Value> &arg, bool ignoreLastIndex = false) : re2(re2), value(re2->prepareArgument(arg, ignoreLastIndex)) {
		re2->compiled->externalMemory.reportText(value.size);
	}

	~PrepareLastString() {
		if (!isSmall()) re2->doneWithLastString();
	}

	// the next small string overwrites its bytes
	bool isSmall() const {
		return &value == &re2->smallStringValue;
	}

	operator const StrVal&() const {
		return value;
	}

	operator StrVal&() {
		return value;
	}

	WrappedRE2 *re2;
	StrVal &value;
};

// utilities

// Unlike Nan::Set(), these never run a setter that a prototype holds.
inline void defineItem(const v8::Local<v8::Object> &object, uint32_t index, const v8::Local<v8::Value> &value)
{
	object->CreateDataProperty(Nan::GetCurrentContext(), index, value).FromMaybe(false);
}

inline void defineProperty(const v8::Local<v8::Object> &object, const char *name, const v8::Local<v8::Value> &value)
{
	object->CreateDataProperty(Nan::GetCurrentContext(), Nan::New(name).ToLocalChecked(), value).FromMaybe(false);
}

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

// `position` is at or past `byteIndex`
inline size_t StrVal::toIndex(const char *position) const
{
	return index + toUtf16Index(isBuffer || isAscii, data + byteIndex, position);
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

// V8 13.4 introduced Utf8LengthV2 / WriteUtf8V2; V8 14.6 removed the bare
// Utf8Length / WriteUtf8. On older V8 (Node 22) only the bare forms exist.
#if defined(V8_MAJOR_VERSION) && (V8_MAJOR_VERSION > 13 || \
    (V8_MAJOR_VERSION == 13 && defined(V8_MINOR_VERSION) && V8_MINOR_VERSION >= 4))

inline size_t utf8Length(v8::Local<v8::String> s, v8::Isolate *isolate)
{
	return s->Utf8LengthV2(isolate);
}

inline void writeUtf8(v8::Local<v8::String> s, v8::Isolate *isolate, char *buffer, size_t capacity)
{
	s->WriteUtf8V2(isolate, buffer, capacity);
}

// a lone surrogate becomes U+FFFD, as in Buffer.from()
inline void writeText(v8::Local<v8::String> s, v8::Isolate *isolate, char *buffer, size_t size)
{
	s->WriteUtf8V2(isolate, buffer, size, v8::String::WriteFlags::kReplaceInvalidUtf8);
}

#else

inline size_t utf8Length(v8::Local<v8::String> s, v8::Isolate *isolate)
{
	return static_cast<size_t>(s->Utf8Length(isolate));
}

inline void writeUtf8(v8::Local<v8::String> s, v8::Isolate *isolate, char *buffer, size_t capacity)
{
	s->WriteUtf8(isolate, buffer, static_cast<int>(capacity));
}

inline void writeText(v8::Local<v8::String> s, v8::Isolate *isolate, char *buffer, size_t size)
{
	s->WriteUtf8(isolate, buffer, static_cast<int>(size), nullptr, v8::String::NO_NULL_TERMINATION | v8::String::REPLACE_INVALID_UTF8);
}

#endif

inline bool isOneByteAscii(v8::Local<v8::String> s, v8::Isolate *isolate)
{
	return s->IsOneByte() && utf8Length(s, isolate) == static_cast<size_t>(s->Length());
}

// The encoder of Buffer.from() can be several times faster than V8's. Empty after an exception.
v8::MaybeLocal<v8::Object> toBuffer(v8::Local<v8::String> s, v8::Isolate *isolate);

inline std::string toUtf8(v8::Local<v8::String> s, v8::Isolate *isolate)
{
	std::string text(utf8Length(s, isolate), '\0');
	writeText(s, isolate, &text[0], text.size());
	return text;
}
