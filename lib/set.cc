#include "./wrapped_re2_set.h"
#include "./pattern.h"
#include "./util.h"
#include "./wrapped_re2.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

struct SetFlags
{
	bool global = false;
	bool ignoreCase = false;
	bool multiline = false;
	bool dotAll = false;
	bool unicode = false;
	bool sticky = false;
	bool hasIndices = false;
};

static bool parseFlags(const Napi::Value &arg, SetFlags &flags)
{
	const char *data = nullptr;
	size_t size = 0;
	std::vector<char> buffer;

	if (arg.IsString())
	{
		size = readUtf8(arg, buffer);
		data = &buffer[0];
	}
	else
	{
		auto bin = getBinaryData(arg);
		if (!bin.isBinary)
		{
			return false;
		}
		size = bin.size;
		data = bin.data;
	}

	for (size_t i = 0; i < size; ++i)
	{
		switch (data[i])
		{
		case 'd':
			flags.hasIndices = true;
			break;
		case 'g':
			flags.global = true;
			break;
		case 'i':
			flags.ignoreCase = true;
			break;
		case 'm':
			flags.multiline = true;
			break;
		case 's':
			flags.dotAll = true;
			break;
		case 'u':
			flags.unicode = true;
			break;
		case 'y':
			flags.sticky = true;
			break;
		default:
			return false;
		}
	}

	return true;
}

static bool sameEffectiveOptions(const SetFlags &a, const SetFlags &b)
{
	return a.ignoreCase == b.ignoreCase && a.multiline == b.multiline && a.dotAll == b.dotAll && a.unicode == b.unicode;
}

static std::string flagsToString(const SetFlags &flags)
{
	std::string result;
	if (flags.hasIndices)
	{
		result += 'd';
	}
	if (flags.global)
	{
		result += 'g';
	}
	if (flags.ignoreCase)
	{
		result += 'i';
	}
	if (flags.multiline)
	{
		result += 'm';
	}
	if (flags.dotAll)
	{
		result += 's';
	}
	result += 'u';
	if (flags.sticky)
	{
		result += 'y';
	}
	return result;
}

static bool collectIterable(const Napi::Value &input, std::vector<Napi::Value> &items)
{
	auto env = input.Env();

	if (input.IsArray())
	{
		auto array = input.As<Napi::Array>();
		auto length = array.Length();
		items.reserve(length);
		for (uint32_t i = 0; i < length; ++i)
		{
			items.push_back(array.Get(i));
		}
		return true;
	}

	if (input.IsUndefined() || input.IsNull())
	{
		return false;
	}
	auto object = input.ToObject();

	auto iteratorFn = object.Get(Napi::Symbol::WellKnown(env, "iterator"));
	if (!iteratorFn.IsFunction())
	{
		return false;
	}

	auto iterator = iteratorFn.As<Napi::Function>().Call(object, {});
	if (!iterator.IsObject())
	{
		return false;
	}

	for (;;)
	{
		auto next = iterator.As<Napi::Object>().Get("next");
		if (!next.IsFunction())
		{
			return false;
		}
		auto result = next.As<Napi::Function>().Call(iterator, {});
		if (!result.IsObject())
		{
			return false;
		}
		auto resultObj = result.As<Napi::Object>();
		if (resultObj.Get("done").ToBoolean().Value())
		{
			break;
		}
		items.push_back(resultObj.Get("value"));
	}

	return true;
}

static bool parseAnchor(const Napi::Value &arg, re2::RE2::Anchor &anchor)
{
	if (arg.IsEmpty() || arg.IsUndefined() || arg.IsNull())
	{
		anchor = re2::RE2::UNANCHORED;
		return true;
	}

	Napi::Value value = arg;
	if (arg.IsObject())
	{
		value = arg.As<Napi::Object>().Get("anchor");
		if (value.IsUndefined() || value.IsNull())
		{
			anchor = re2::RE2::UNANCHORED;
			return true;
		}
	}

	if (!value.IsString())
	{
		return false;
	}

	const std::string text = value.As<Napi::String>().Utf8Value();

	if (text == "unanchored")
	{
		anchor = re2::RE2::UNANCHORED;
		return true;
	}
	if (text == "start")
	{
		anchor = re2::RE2::ANCHOR_START;
		return true;
	}
	if (text == "both")
	{
		anchor = re2::RE2::ANCHOR_BOTH;
		return true;
	}

	return false;
}

static bool parseMaxMem(const Napi::Value &arg, int64_t &maxMem, bool &assigned)
{
	assigned = false;

	if (arg.IsEmpty() || arg.IsUndefined() || arg.IsNull())
	{
		return true;
	}
	if (!arg.IsObject())
	{
		return true; // string-only form: anchor; no maxMem possible
	}

	auto value = arg.As<Napi::Object>().Get("maxMem");
	if (value.IsUndefined() || value.IsNull())
	{
		return true;
	}
	if (!value.IsNumber())
	{
		return false;
	}

	double num = value.As<Napi::Number>().DoubleValue();
	if (!std::isfinite(num) || num < 1.0 || std::floor(num) != num)
	{
		return false;
	}
	// Keep within safe integer range; RE2's max_mem is int64_t but JS Number
	// can only represent integers exactly up to 2^53 - 1.
	if (num > 9007199254740991.0)
	{
		return false;
	}

	maxMem = static_cast<int64_t>(num);
	assigned = true;
	return true;
}

// the buffer owns the UTF-8 copy of a string argument
static void fillInput(const Napi::Value &arg, StrVal &str, std::vector<char> &buffer)
{
	auto bin = getBinaryData(arg);
	if (bin.isBinary)
	{
		str.reset(bin.data, bin.size, bin.size, 0, true);
		return;
	}

	const size_t size = readUtf8(arg.ToString(), buffer);
	str.reset(&buffer[0], size, size, 0);
}

static std::string anchorToString(re2::RE2::Anchor anchor)
{
	switch (anchor)
	{
	case re2::RE2::ANCHOR_BOTH:
		return "both";
	case re2::RE2::ANCHOR_START:
		return "start";
	default:
		return "unanchored";
	}
}

static std::string makeCombinedSource(const std::vector<std::string> &sources)
{
	if (sources.empty())
	{
		return "(?:)";
	}

	std::string combined;
	for (size_t i = 0, n = sources.size(); i < n; ++i)
	{
		if (i)
		{
			combined += '|';
		}
		combined += sources[i];
	}
	return combined;
}

static const char setDeprecationMessage[] = "BMP patterns aren't supported by node-re2. An implicit \"u\" flag is assumed by RE2.Set. In a future major version, calling RE2.Set without the \"u\" flag may become forbidden, or cause a different behavior. Please see https://github.com/uhop/node-re2/issues/21 for more information.";

static void readRegExpFlags(const Napi::Object &re, SetFlags &flags)
{
	const std::string text = re.Get("flags").ToString().Utf8Value();
	for (char ch : text)
	{
		switch (ch)
		{
		case 'd':
			flags.hasIndices = true;
			break;
		case 'g':
			flags.global = true;
			break;
		case 'i':
			flags.ignoreCase = true;
			break;
		case 'm':
			flags.multiline = true;
			break;
		case 's':
			flags.dotAll = true;
			break;
		case 'u':
			flags.unicode = true;
			break;
		case 'y':
			flags.sticky = true;
			break;
		}
	}
}

Napi::Value WrappedRE2Set::New(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	if (!info.IsConstructCall())
	{
		std::vector<napi_value> parameters(info.Length());
		for (size_t i = 0, n = info.Length(); i < n; ++i)
		{
			parameters[i] = info[i];
		}
		auto addonData = getAddonData(env);
		if (!addonData)
		{
			return env.Undefined();
		}
		return addonData->re2SetCtor.New(parameters);
	}

	if (!info.Length())
	{
		throw Napi::TypeError::New(env, "Expected an iterable of patterns as the 1st argument.");
	}

	SetFlags flags;
	bool haveFlags = false;
	bool flagsFromArg = false;

	Napi::Value flagsArg;
	Napi::Value optionsArg;
	if (info.Length() > 1)
	{
		if (info[1].IsObject() && !isBinaryValue(info[1]))
		{
			optionsArg = info[1];
		}
		else
		{
			flagsArg = info[1];
			if (info.Length() > 2)
			{
				optionsArg = info[2];
			}
		}
	}

	if (!flagsArg.IsEmpty())
	{
		if (!parseFlags(flagsArg, flags))
		{
			throw Napi::TypeError::New(env, "Invalid flags for RE2.Set.");
		}
		haveFlags = true;
		flagsFromArg = true;
	}

	re2::RE2::Anchor anchor = re2::RE2::UNANCHORED;
	int64_t maxMem = 0;
	bool maxMemAssigned = false;
	if (!optionsArg.IsEmpty())
	{
		if (!parseAnchor(optionsArg, anchor))
		{
			throw Napi::TypeError::New(env, "Invalid anchor option for RE2.Set.");
		}
		if (!parseMaxMem(optionsArg, maxMem, maxMemAssigned))
		{
			throw Napi::TypeError::New(env, "Invalid maxMem option for RE2.Set: must be a positive integer.");
		}
	}

	std::vector<Napi::Value> patterns;
	if (!collectIterable(info[0], patterns))
	{
		throw Napi::TypeError::New(env, "Expected an iterable of patterns as the 1st argument.");
	}

	auto mergeFlags = [&](const SetFlags &candidate) {
		if (flagsFromArg)
		{
			return true;
		}
		if (!haveFlags)
		{
			flags = candidate;
			haveFlags = true;
			return true;
		}
		return sameEffectiveOptions(flags, candidate);
	};

	for (auto &value : patterns)
	{
		SetFlags patternFlags;
		bool hasFlagsForPattern = false;

		if (auto re2 = WrappedRE2::Unwrap(value))
		{
			patternFlags.global = re2->global;
			patternFlags.ignoreCase = re2->ignoreCase;
			patternFlags.multiline = re2->multiline;
			patternFlags.dotAll = re2->dotAll;
			patternFlags.unicode = true;
			patternFlags.sticky = re2->sticky;
			patternFlags.hasIndices = re2->hasIndices;
			hasFlagsForPattern = true;
		}
		else if (Napi::Value reSource; getRegExpSource(value, reSource))
		{
			readRegExpFlags(value.As<Napi::Object>(), patternFlags);
			hasFlagsForPattern = true;
		}

		if (hasFlagsForPattern && !mergeFlags(patternFlags))
		{
			throw Napi::TypeError::New(env, "All patterns in RE2.Set must use the same flags.");
		}
	}

	if (!flags.unicode)
	{
		switch (WrappedRE2::unicodeWarningLevel)
		{
		case WrappedRE2::THROW:
			throw Napi::SyntaxError::New(env, setDeprecationMessage);
		case WrappedRE2::WARN:
			printDeprecationWarning(env, setDeprecationMessage);
			break;
		case WrappedRE2::WARN_ONCE:
			if (!WrappedRE2::alreadyWarnedAboutUnicode.exchange(true))
			{
				printDeprecationWarning(env, setDeprecationMessage);
			}
			break;
		default:
			break;
		}
	}

	re2::RE2::Options options;
	options.set_case_sensitive(!flags.ignoreCase);
	options.set_one_line(!flags.multiline);
	options.set_dot_nl(flags.dotAll);
	options.set_log_errors(false);
	if (maxMemAssigned)
	{
		options.set_max_mem(maxMem);
	}

	std::unique_ptr<WrappedRE2Set> set(new WrappedRE2Set(options, anchor, flagsToString(flags)));
	std::vector<char> buffer;

	for (auto &value : patterns)
	{
		const char *data = nullptr;
		size_t size = 0;
		std::string source;

		auto bin = getBinaryData(value);

		if (bin.isBinary)
		{
			size = bin.size;
			data = bin.data;
			source = escapeRegExp(data, size);
		}
		else if (auto re2 = WrappedRE2::Unwrap(value))
		{
			source = re2->source;
			data = source.data();
			size = source.size();
		}
		else if (Napi::Value reSource; getRegExpSource(value, reSource))
		{
			size = readUtf8(reSource.ToString(), buffer);
			data = &buffer[0];
			source = escapeRegExp(data, size);
		}
		else if (value.IsString())
		{
			size = readUtf8(value, buffer);
			data = &buffer[0];
			source = escapeRegExp(data, size);
		}
		else
		{
			throw Napi::TypeError::New(env, "Expected a string, Buffer, TypedArray, DataView, ArrayBuffer, SharedArrayBuffer, RegExp, or RE2 instance in the pattern list.");
		}

		if (translateRegExp(data, size, flags.multiline, buffer))
		{
			data = &buffer[0];
			size = buffer.size() - 1;
		}

		std::string error;
		if (set->set.Add(re2::StringPiece(data, size), &error) < 0)
		{
			if (error.empty())
			{
				error = "Invalid pattern in RE2.Set.";
			}
			throw Napi::SyntaxError::New(env, error);
		}
		set->sources.push_back(source);
	}

	if (!set->set.Compile())
	{
		throw Napi::Error::New(env, "RE2.Set could not be compiled.");
	}

	set->combinedSource = makeCombinedSource(set->sources);
	wrapObject(info.This().As<Napi::Object>(), std::move(set));

	return info.This();
}

static void throwMatchError(napi_env env, re2::RE2::Set::ErrorKind kind)
{
	const char *message = "RE2.Set matching failed.";
	switch (kind)
	{
	case re2::RE2::Set::kOutOfMemory:
		message = "RE2.Set matching failed: out of memory.";
		break;
	case re2::RE2::Set::kInconsistent:
		message = "RE2.Set matching failed: inconsistent result.";
		break;
	case re2::RE2::Set::kNotCompiled:
		message = "RE2.Set matching failed: set is not compiled.";
		break;
	default:
		break;
	}
	throw Napi::Error::New(env, message);
}

Napi::Value WrappedRE2Set::Test(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::This(info);

	StrVal str;
	std::vector<char> buffer;
	fillInput(info[0], str, buffer);

	re2::RE2::Set::ErrorInfo errorInfo{re2::RE2::Set::kNoError};
	bool matched = re2set->set.Match(str, nullptr, &errorInfo);
	if (!matched && errorInfo.kind != re2::RE2::Set::kNoError)
	{
		throwMatchError(env, errorInfo.kind);
	}

	return Napi::Boolean::New(env, matched);
}

Napi::Value WrappedRE2Set::Match(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::This(info);

	StrVal str;
	std::vector<char> buffer;
	fillInput(info[0], str, buffer);

	std::vector<int> matches;
	re2::RE2::Set::ErrorInfo errorInfo{re2::RE2::Set::kNoError};
	bool matched = re2set->set.Match(str, &matches, &errorInfo);
	if (!matched && errorInfo.kind != re2::RE2::Set::kNoError)
	{
		throwMatchError(env, errorInfo.kind);
	}

	std::sort(matches.begin(), matches.end());
	auto result = Napi::Array::New(env, matches.size());
	for (size_t i = 0, n = matches.size(); i < n; ++i)
	{
		result.Set(i, Napi::Number::New(env, matches[i]));
	}

	return result;
}

Napi::Value WrappedRE2Set::ToString(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::This(info);

	std::string result = "/";
	result += re2set->combinedSource;
	result += "/";
	result += re2set->flags;
	return Napi::String::New(env, result);
}

Napi::Value WrappedRE2Set::GetFlags(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	return Napi::String::New(env, re2set ? re2set->flags : "u");
}

Napi::Value WrappedRE2Set::GetSources(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	if (!re2set)
	{
		return Napi::Array::New(env);
	}
	auto result = Napi::Array::New(env, re2set->sources.size());
	for (size_t i = 0, n = re2set->sources.size(); i < n; ++i)
	{
		result.Set(i, Napi::String::New(env, re2set->sources[i]));
	}
	return result;
}

Napi::Value WrappedRE2Set::GetSource(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	return Napi::String::New(env, re2set ? re2set->combinedSource : "(?:)");
}

Napi::Value WrappedRE2Set::GetSize(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	return Napi::Number::New(env, re2set ? static_cast<double>(re2set->sources.size()) : 0);
}

Napi::Value WrappedRE2Set::GetAnchor(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	return Napi::String::New(env, re2set ? anchorToString(re2set->anchor) : "unanchored");
}

Napi::Value WrappedRE2Set::GetMaxMem(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2set = WrappedRE2Set::Unwrap(info.This());
	return Napi::Number::New(env, re2set ? static_cast<double>(re2set->maxMem) : 0);
}

template <Napi::Value (*callback)(const Napi::CallbackInfo &)>
static Napi::PropertyDescriptor method(Napi::Env env, const char *name)
{
	return Napi::PropertyDescriptor::Value(
		name, Napi::Function::New<callback>(env, name), static_cast<napi_property_attributes>(napi_writable | napi_configurable));
}

Napi::Function WrappedRE2Set::Init(Napi::Env env)
{
	auto ctr = Napi::Function::New<New>(env, "RE2Set");

	ctr.Get("prototype").As<Napi::Object>().DefineProperties({
		method<Test>(env, "test"),
		method<Match>(env, "match"),
		method<ToString>(env, "toString"),
		Napi::PropertyDescriptor::Accessor<GetFlags>("flags", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetSources>("sources", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetSource>("source", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetSize>("size", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetAnchor>("anchor", napi_configurable),
		Napi::PropertyDescriptor::Accessor<GetMaxMem>("maxMem", napi_configurable),
	});

	getAddonData(env)->re2SetCtor = Napi::Persistent(ctr);
	return ctr;
}
