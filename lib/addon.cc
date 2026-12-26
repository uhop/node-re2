#include "./wrapped_re2.h"
#include "./wrapped_re2_set.h"
#include "./isolate_data.h"

#include <algorithm>
#include <mutex>
#include <unordered_map>
#include <vector>

static std::mutex addonDataMutex;
static std::unordered_map<v8::Isolate *, AddonData *> addonDataMap;

AddonData *getAddonData(v8::Isolate *isolate)
{
	std::lock_guard<std::mutex> lock(addonDataMutex);
	auto it = addonDataMap.find(isolate);
	return it != addonDataMap.end() ? it->second : nullptr;
}

void setAddonData(v8::Isolate *isolate, AddonData *data)
{
	std::lock_guard<std::mutex> lock(addonDataMutex);
	addonDataMap[isolate] = data;
}

void deleteAddonData(v8::Isolate *isolate)
{
	std::lock_guard<std::mutex> lock(addonDataMutex);
	auto it = addonDataMap.find(isolate);
	if (it != addonDataMap.end())
	{
		delete it->second;
		addonDataMap.erase(it);
	}
}

// V8 copies ASCII over this length at least as fast
static constexpr int kLongAscii = 8 * 1024;

v8::MaybeLocal<v8::Object> toBuffer(v8::Local<v8::String> s, v8::Isolate *isolate)
{
	auto data = getAddonData(isolate);
	const bool isLongAscii = s->Length() > kLongAscii && isOneByteAscii(s, isolate);
	// no data: another environment of this isolate has ended
	if (!data || isLongAscii)
	{
		v8::Local<v8::Object> buffer;
		const auto size = isLongAscii ? static_cast<size_t>(s->Length()) : utf8Length(s, isolate);
		if (!node::Buffer::New(isolate, size).ToLocal(&buffer)) return {};
		writeText(s, isolate, node::Buffer::Data(buffer), size);
		return buffer;
	}

	v8::Local<v8::Value> argument = s, result;
	if (!data->bufferFrom.Get(isolate)->Call(isolate->GetCurrentContext(), v8::Undefined(isolate), 1, &argument).ToLocal(&result)) return {};
	return result.As<v8::Object>();
}

static NAN_METHOD(GetUtf8Length)
{
	auto t = info[0]->ToString(Nan::GetCurrentContext());
	if (t.IsEmpty())
	{
		return;
	}
	auto s = t.ToLocalChecked();
	info.GetReturnValue().Set(static_cast<int>(utf8Length(s, v8::Isolate::GetCurrent())));
}

static NAN_METHOD(GetUtf16Length)
{
	auto bin = getBinaryData(info[0]);
	if (bin.isBinary)
	{
		info.GetReturnValue().Set(static_cast<int>(getUtf16Length(bin.data, bin.data + bin.size)));
		return;
	}
	info.GetReturnValue().Set(-1);
}

static void cleanup(void *p)
{
	v8::Isolate *isolate = static_cast<v8::Isolate *>(p);
	deleteAddonData(isolate);
}

// NAN_MODULE_INIT(WrappedRE2::Init)
v8::Local<v8::Function> WrappedRE2::Init()
{
	Nan::EscapableHandleScope scope;

	// prepare constructor template

	auto tpl = Nan::New<v8::FunctionTemplate>(New);
	tpl->SetClassName(Nan::New("RE2").ToLocalChecked());
	auto instanceTemplate = tpl->InstanceTemplate();
	instanceTemplate->SetInternalFieldCount(1);

	// save the template in per-isolate storage
	auto isolate = v8::Isolate::GetCurrent();
	auto data = new AddonData();
	data->re2Tpl.Reset(tpl);
	auto bufferClass = Nan::Get(Nan::GetCurrentContext()->Global(), Nan::New("Buffer").ToLocalChecked()).ToLocalChecked().As<v8::Object>();
	data->bufferFrom.Reset(Nan::Get(bufferClass, Nan::New("from").ToLocalChecked()).ToLocalChecked().As<v8::Function>());
	setAddonData(isolate, data);
	node::AddEnvironmentCleanupHook(isolate, cleanup, isolate);

	// prototype

	Nan::SetPrototypeMethod(tpl, "toString", ToString);

	Nan::SetPrototypeMethod(tpl, "exec", Exec);
	Nan::SetPrototypeMethod(tpl, "test", Test);
	Nan::SetPrototypeMethod(tpl, "offsets", Offsets);

	Nan::SetPrototypeMethod(tpl, "match", Match);
	Nan::SetPrototypeMethod(tpl, "replace", Replace);
	Nan::SetPrototypeMethod(tpl, "search", Search);
	Nan::SetPrototypeMethod(tpl, "split", Split);

	Nan::SetPrototypeTemplate(tpl, "source", Nan::New("(?:)").ToLocalChecked());
	Nan::SetPrototypeTemplate(tpl, "flags", Nan::New("").ToLocalChecked());

	Nan::SetAccessor(instanceTemplate, Nan::New("source").ToLocalChecked(), GetSource);
	Nan::SetAccessor(instanceTemplate, Nan::New("flags").ToLocalChecked(), GetFlags);
	Nan::SetAccessor(instanceTemplate, Nan::New("global").ToLocalChecked(), GetGlobal);
	Nan::SetAccessor(instanceTemplate, Nan::New("ignoreCase").ToLocalChecked(), GetIgnoreCase);
	Nan::SetAccessor(instanceTemplate, Nan::New("multiline").ToLocalChecked(), GetMultiline);
	Nan::SetAccessor(instanceTemplate, Nan::New("dotAll").ToLocalChecked(), GetDotAll);
	Nan::SetAccessor(instanceTemplate, Nan::New("unicode").ToLocalChecked(), GetUnicode);
	Nan::SetAccessor(instanceTemplate, Nan::New("sticky").ToLocalChecked(), GetSticky);
	Nan::SetAccessor(instanceTemplate, Nan::New("hasIndices").ToLocalChecked(), GetHasIndices);
	Nan::SetAccessor(instanceTemplate, Nan::New("lastIndex").ToLocalChecked(), GetLastIndex, SetLastIndex);
	Nan::SetAccessor(instanceTemplate, Nan::New("internalSource").ToLocalChecked(), GetInternalSource);
	Nan::SetAccessor(instanceTemplate, Nan::New("groupNames").ToLocalChecked(), GetGroupNames);

	auto ctr = Nan::GetFunction(tpl).ToLocalChecked();
	auto setCtr = WrappedRE2Set::Init();

	Nan::Set(ctr, Nan::New("Set").ToLocalChecked(), setCtr);

	// properties

	Nan::Export(ctr, "getUtf8Length", GetUtf8Length);
	Nan::Export(ctr, "getUtf16Length", GetUtf16Length);
	Nan::SetAccessor(v8::Local<v8::Object>(ctr), Nan::New("unicodeWarningLevel").ToLocalChecked(), GetUnicodeWarningLevel, SetUnicodeWarningLevel);

	return scope.Escape(ctr);
}

NODE_MODULE_INIT()
{
	Nan::HandleScope scope;
	Nan::Set(module->ToObject(context).ToLocalChecked(), Nan::New("exports").ToLocalChecked(), WrappedRE2::Init());
}

bool findByCharacter(const re2::RE2 &byCharacter, const re2::StringPiece &text, size_t start, size_t end, re2::StringPiece *groups, int count)
{
	static const re2::RE2 characters("(?s:.*)");

	std::vector<re2::StringPiece> found(count + 1);
	const auto &match = found[1]; // of the original pattern
	while (start <= end)
	{
		while (start < end && (text[start] & 0xC0) == 0x80)
		{
			++start;
		}

		const char *last;
		if (byCharacter.Match(text, start, end, re2::RE2::ANCHOR_START, found.data(), found.size()))
		{
			if (!isInsideCharacter(match, text, end))
			{
				std::copy_n(found.begin() + 1, count, groups);
				return true;
			}
			last = match.data();
		}
		else
		{
			// the search ends early at a byte that isn't UTF-8
			re2::StringPiece valid;
			characters.Match(text, start, end, re2::RE2::ANCHOR_START, &valid, 1);
			last = valid.data() + valid.size();
		}
		start = last - text.data() + 1;
	}
	return false;
}

WrappedRE2::~WrappedRE2()
{
	dropCache();
}

// private methods

void WrappedRE2::dropCache()
{
	if (!lastString.IsEmpty())
	{
		// lastString.ClearWeak();
		lastString.Reset();
	}
	if (!lastCache.IsEmpty())
	{
		// lastCache.ClearWeak();
		lastCache.Reset();
	}
	lastStringValue.clear();
}

// Up to these lengths a new conversion costs about as much as a cache hit.
static constexpr size_t kSmallAscii = 1024, kSmallText = 64;
static thread_local char smallString[kSmallAscii];

StrVal &WrappedRE2::prepareArgument(const v8::Local<v8::Value> &arg, bool ignoreLastIndex)
{
	auto bin = getBinaryData(arg);

	v8::Local<v8::String> s;
	if (!bin.isBinary && !arg->ToString(Nan::GetCurrentContext()).ToLocal(&s))
	{
		// do not process bad strings
		smallStringValue.clear();
		smallStringValue.isBad = true;
		return smallStringValue;
	}

	// after the conversion, which can run JS
	const size_t startFrom = ignoreLastIndex ? 0 : lastIndex;

	if (bin.isBinary)
	{
		// no need to cache binary input

		dropCache();
		lastString.Reset(arg);

		// isAscii stays false: every consumer branches on isBuffer first, so computing it would be a dead O(n) scan.
		lastStringValue.reset(bin.data, bin.size, bin.size, startFrom, true);

		return lastStringValue;
	}

	if (!lastCache.IsEmpty() && lastString == s)
	{
		// we have a properly cached string
		lastString.ClearWeak();
		lastCache.ClearWeak();
		lastStringValue.setIndex(startFrom);
		return lastStringValue;
	}

	auto isolate = v8::Isolate::GetCurrent();

	// length validation walks UTF-16 code units, so lastIndex must be bounded by
	// the UTF-16 length (s->Length(), O(1)) — not the UTF-8 byte length, which is
	// larger for non-ASCII and would let an out-of-range lastIndex read past the buffer.
	const auto length = static_cast<size_t>(s->Length());
	// Pure ASCII iff the UTF-16 length equals the UTF-8 byte length: any
	// non-ASCII char makes the byte count strictly larger.

	if (length <= kSmallAscii)
	{
		const auto size = utf8Length(s, isolate);
		const bool isAscii = length == size;

		size_t limit = isAscii ? kSmallAscii : kSmallText;
		if (startFrom)
		{
			// a loop over one string: converting it for each match adds up
			limit = isAscii ? kSmallText : 0;
		}

		if (length <= limit)
		{
			writeText(s, isolate, smallString, size);
			smallStringValue.reset(smallString, size, length, startFrom, false, isAscii);
			return smallStringValue;
		}
	}

	// caching the string

	dropCache();

	v8::Local<v8::Object> buffer;
	if (!toBuffer(s, isolate).ToLocal(&buffer))
	{
		smallStringValue.clear();
		smallStringValue.isBad = true;
		return smallStringValue;
	}
	lastString.Reset(s);
	lastCache.Reset(buffer);

	const auto size = node::Buffer::Length(buffer);
	lastStringValue.reset(node::Buffer::Data(buffer), size, length, startFrom, false, length == size);

	return lastStringValue;
};

void WrappedRE2::doneWithLastString()
{
	if (!lastString.IsEmpty())
	{
		static_cast<v8::PersistentBase<v8::Value> &>(lastString).SetWeak();
	}

	if (!lastCache.IsEmpty())
	{
		static_cast<v8::PersistentBase<v8::Object> &>(lastCache).SetWeak();
	}
}

// StrVal

void StrVal::setIndex(size_t newIndex)
{
	isValidIndex = newIndex <= length;
	if (!isValidIndex)
	{
		index = newIndex;
		byteIndex = 0;
		return;
	}

	if (newIndex == index)
		return;

	if (isBuffer || isAscii)
	{
		byteIndex = index = newIndex;
		return;
	}

	// String

	if (!newIndex)
	{
		byteIndex = index = 0;
		return;
	}

	if (newIndex == length)
	{
		byteIndex = size;
		index = length;
		return;
	}

	if (index > newIndex)
	{
		byteIndex = index = 0;
	}
	// Inside a surrogate pair, go on to the next character. A step back, as in ECMA-262,
	// would trap a loop that increments lastIndex.
	while (index < newIndex && byteIndex < size)
	{
		const size_t charSize = getUtf8CharSize(data[byteIndex]);
		byteIndex += charSize;
		index += charSize == 4 ? 2 : 1;
	}
}

static char null_buffer[] = {'\0'};

void StrVal::reset(char *dataPtr, size_t argSize, size_t argLength, size_t newIndex, bool buffer, bool ascii)
{
	clear();
	isBuffer = buffer;
	isAscii = ascii;
	size = argSize;
	length = argLength;
	data = size ? dataPtr : null_buffer;
	setIndex(newIndex);
}
