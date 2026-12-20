#include "./wrapped_re2.h"
#include "./wrapped_re2_set.h"
#include "./addon_data.h"

static Napi::Value GetUtf8Length(const Napi::CallbackInfo &info)
{
	napi_env env = info.Env();
	auto text = info[0].ToString();
	size_t size = 0;
	check(env, napi_get_value_string_utf8(env, text, nullptr, 0, &size));
	return Napi::Number::New(env, static_cast<double>(size));
}

static Napi::Value GetUtf16Length(const Napi::CallbackInfo &info)
{
	auto bin = getBinaryData(info[0]);
	if (bin.isBinary)
	{
		return Napi::Number::New(info.Env(), static_cast<double>(getUtf16Length(bin.data, bin.data + bin.size)));
	}
	return Napi::Number::New(info.Env(), -1);
}

template <Napi::Value (*callback)(const Napi::CallbackInfo &)>
static Napi::PropertyDescriptor method(Napi::Env env, const char *name)
{
	return Napi::PropertyDescriptor::Value(
		name, Napi::Function::New<callback>(env, name), static_cast<napi_property_attributes>(napi_writable | napi_configurable));
}

Napi::Function WrappedRE2::Init(Napi::Env env)
{
	auto data = new AddonData();
	env.SetInstanceData(data);

	auto global = env.Global();
	auto object = global.Get("Object").As<Napi::Object>();
	data->objectCreate = Napi::Persistent(object.Get("create").As<Napi::Function>());
	data->uint8Array = Napi::Persistent(global.Get("Uint8Array").As<Napi::Function>());
	const auto getter = [&](const char *className, const char *name)
	{
		Napi::FunctionReference result;
		auto ctor = global.Get(className);
		if (ctor.IsFunction())
		{
			auto descriptor = object.Get("getOwnPropertyDescriptor").As<Napi::Function>().Call(object, {ctor.As<Napi::Object>().Get("prototype"), Napi::String::New(env, name)});
			if (descriptor.IsObject() && descriptor.As<Napi::Object>().Get("get").IsFunction())
			{
				result = Napi::Persistent(descriptor.As<Napi::Object>().Get("get").As<Napi::Function>());
			}
		}
		return result;
	};
	data->regExpSource = getter("RegExp", "source");
	data->sharedArrayBufferByteLength = getter("SharedArrayBuffer", "byteLength");

	// a plain function, not a class: RE2() works without "new"
	auto ctr = Napi::Function::New<New>(env, "RE2");
	data->re2Ctor = Napi::Persistent(ctr);

	// Accessors live on the prototype, as in RegExp, and answer for any receiver.
	ctr.Get("prototype").As<Napi::Object>().DefineProperties({
		method<ToString>(env, "toString"),
		method<Exec>(env, "exec"),
		method<Test>(env, "test"),
		method<Match>(env, "match"),
		method<Replace>(env, "replace"),
		method<Search>(env, "search"),
		method<Split>(env, "split"),
		Napi::PropertyDescriptor::Accessor<GetSource>("source", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetFlags>("flags", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetGlobal>("global", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetIgnoreCase>("ignoreCase", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetMultiline>("multiline", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetDotAll>("dotAll", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetUnicode>("unicode", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetSticky>("sticky", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetHasIndices>("hasIndices", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetLastIndex, SetLastIndex>("lastIndex", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetInternalSource>("internalSource", napi_configurable),
	});

	const auto plain = static_cast<napi_property_attributes>(napi_writable | napi_enumerable | napi_configurable);
	ctr.DefineProperties({
		Napi::PropertyDescriptor::Value("Set", WrappedRE2Set::Init(env), plain),
		Napi::PropertyDescriptor::Value("getUtf8Length", Napi::Function::New<GetUtf8Length>(env, "getUtf8Length"), plain),
		Napi::PropertyDescriptor::Value("getUtf16Length", Napi::Function::New<GetUtf16Length>(env, "getUtf16Length"), plain),
		Napi::PropertyDescriptor::Accessor<GetUnicodeWarningLevel, SetUnicodeWarningLevel>(
			"unicodeWarningLevel", static_cast<napi_property_attributes>(napi_enumerable | napi_configurable)),
	});

	return ctr;
}

static Napi::Object InitAddon(Napi::Env env, Napi::Object exports)
{
	return WrappedRE2::Init(env);
}

NODE_API_MODULE(re2, InitAddon)

WrappedRE2::~WrappedRE2()
{
	// a Node-API failure must not leave a destructor
	try
	{
		dropCache();
	}
	catch (...)
	{
	}
}

// private methods

// a larger buffer is not kept once its string is dropped
constexpr size_t kMaxIdleCache = 64 * 1024;
constexpr size_t kMinCache = 256;
// up to this size, counting UTF-16 code units in the copy is cheaper than asking Node-API
constexpr size_t kMaxCountedSize = 16;

void WrappedRE2::dropCache()
{
	lastString.Reset();
	lastStringValue.clear();
	if (lastCacheCapacity > kMaxIdleCache)
	{
		lastCache.reset();
		lastCacheCapacity = 0;
	}
}

Napi::Value WrappedRE2::prepareArgument(const Napi::Value &arg, bool ignoreLastIndex)
{
	size_t startFrom = ignoreLastIndex ? 0 : lastIndex;

	napi_env env = arg.Env();
	const auto type = arg.Type();

	if (type == napi_object)
	{
		auto bin = getBinaryObjectData(arg);
		if (bin.isBinary)
		{
			dropCache();
			// isAscii stays false: every consumer branches on isBuffer first, so computing it would be a dead O(n) scan.
			lastStringValue.reset(bin.data, bin.size, bin.size, startFrom, true);
			return Napi::Value();
		}
	}

	// can run JS, which can re-enter this object, so it precedes any use of the cache
	Napi::Value text = type == napi_string ? arg : arg.ToString();

	if (!lastString.IsEmpty() && text.StrictEquals(lastString.Value()))
	{
		lastStringValue.setIndex(startFrom);
		return text;
	}

	dropCache();

	// a buffer shared with a call in progress stays untouched
	if (!lastCache || lastCache.use_count() > 1)
	{
		lastCache.reset(new char[kMinCache]);
		lastCacheCapacity = kMinCache;
	}

	// The copy stops at the last character that fits, so a result this short is complete.
	size_t length = 0, size = 0;
	check(env, napi_get_value_string_utf8(env, text, lastCache.get(), lastCacheCapacity, &size));
	const bool complete = size + 4 < lastCacheCapacity;

	// length validation walks UTF-16 code units, so lastIndex must be bounded by
	// the UTF-16 length — not the UTF-8 byte length, which is larger for
	// non-ASCII and would let an out-of-range lastIndex read past the buffer.
	if (complete && size <= kMaxCountedSize)
	{
		length = getUtf16Length(lastCache.get(), lastCache.get() + size);
	}
	else
	{
		check(env, napi_get_value_string_utf16(env, text, nullptr, 0, &length));
	}

	if (!complete)
	{
		check(env, napi_get_value_string_utf8(env, text, nullptr, 0, &size));
		// With an exact size, the next string as long would look cut again: the slack lets one read do.
		lastCacheCapacity = size + std::min(size / 2, kMaxIdleCache) + 8;
		lastCache.reset(new char[lastCacheCapacity]);
		check(env, napi_get_value_string_utf8(env, text, lastCache.get(), lastCacheCapacity, &size));
	}

	// Pure ASCII iff the UTF-16 length equals the UTF-8 byte length: any
	// non-ASCII char makes the byte count strictly larger.
	lastStringValue.reset(lastCache.get(), size, length, startFrom, false, size == length);

	return text;
};

// Node-API has no weak reference to a string, so a kept copy pins its string.
// Below the minimum, a new copy is cheaper than the calls that check a kept one.
// Up to the maximum, the copy is always kept: one object pins a bounded amount.
// Above it, the copy is kept only while a lastIndex-driven loop is in progress.
constexpr size_t kMinKeptSize = 1024;
constexpr size_t kMaxKeptSize = 256 * 1024;

void WrappedRE2::doneWithLastString(const Napi::Value &text, const std::shared_ptr<char[]> &cache)
{
	const size_t size = lastStringValue.size;
	const bool inLoop = (global || sticky) && lastIndex;
	if (lastStringValue.isBuffer || size < kMinKeptSize || (size > kMaxKeptSize && !inLoop))
	{
		dropCache();
		return;
	}
	// a re-entrant call can leave a cache that belongs to another string
	if (lastString.IsEmpty() && !text.IsEmpty() && cache && cache == lastCache && lastStringValue.data)
	{
		lastString = Napi::Reference<Napi::Value>::New(text, 1);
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

	byteIndex = index < newIndex ? getUtf16PositionByCounter(data, size, byteIndex, newIndex - index) : getUtf16PositionByCounter(data, size, 0, newIndex);
	index = newIndex;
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
