#include "./wrapped_re2.h"

#include <limits>
#include <string>
#include <vector>

Napi::Value WrappedRE2::GetSource(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return Napi::String::New(env, "(?:)");
	}
	return Napi::String::New(env, re2->source);
}

Napi::Value WrappedRE2::GetInternalSource(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return Napi::String::New(env, "(?:)");
	}
	return Napi::String::New(env, re2->regexp.pattern());
}

Napi::Value WrappedRE2::GetFlags(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return Napi::String::New(env, "");
	}

	std::string flags;
	if (re2->hasIndices)
	{
		flags += "d";
	}
	if (re2->global)
	{
		flags += "g";
	}
	if (re2->ignoreCase)
	{
		flags += "i";
	}
	if (re2->multiline)
	{
		flags += "m";
	}
	if (re2->dotAll)
	{
		flags += "s";
	}
	flags += "u";
	if (re2->sticky)
	{
		flags += "y";
	}

	return Napi::String::New(env, flags);
}

Napi::Value WrappedRE2::GetGlobal(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->global);
}

Napi::Value WrappedRE2::GetIgnoreCase(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->ignoreCase);
}

Napi::Value WrappedRE2::GetMultiline(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->multiline);
}

Napi::Value WrappedRE2::GetDotAll(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->dotAll);
}

Napi::Value WrappedRE2::GetUnicode(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	if (!WrappedRE2::Unwrap(info.This()))
	{
		return env.Undefined();
	}

	return Napi::Boolean::New(env, true);
}

Napi::Value WrappedRE2::GetSticky(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->sticky);
}

Napi::Value WrappedRE2::GetHasIndices(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Boolean::New(env, re2->hasIndices);
}

Napi::Value WrappedRE2::GetLastIndex(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		return env.Undefined();
	}
	return Napi::Number::New(env, static_cast<int>(re2->lastIndex));
}

void WrappedRE2::SetLastIndex(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	auto re2 = WrappedRE2::Unwrap(info.This());
	if (!re2)
	{
		throw Napi::TypeError::New(env, "Cannot set lastIndex of an invalid RE2 object.");
	}

	if (info[0].IsNumber())
	{
		const double n = info[0].As<Napi::Number>().DoubleValue();
		const double max = std::numeric_limits<int>::max();
		re2->lastIndex = n >= max ? static_cast<size_t>(max) : n > 0 ? static_cast<size_t>(n) : 0;
	}
}

std::atomic<WrappedRE2::UnicodeWarningLevels> WrappedRE2::unicodeWarningLevel{WrappedRE2::NOTHING};

Napi::Value WrappedRE2::GetUnicodeWarningLevel(const Napi::CallbackInfo &info)
{
	auto env = info.Env();
	std::string level;
	switch (unicodeWarningLevel)
	{
	case THROW:
		level = "throw";
		break;
	case WARN:
		level = "warn";
		break;
	case WARN_ONCE:
		level = "warnOnce";
		break;
	default:
		level = "nothing";
		break;
	}
	return Napi::String::New(env, level);
}

void WrappedRE2::SetUnicodeWarningLevel(const Napi::CallbackInfo &info)
{
	if (!info[0].IsString())
	{
		return;
	}
	const std::string level = info[0].As<Napi::String>().Utf8Value();
	if (level == "throw")
	{
		unicodeWarningLevel = THROW;
	}
	else if (level == "warn")
	{
		unicodeWarningLevel = WARN;
	}
	else if (level == "warnOnce")
	{
		unicodeWarningLevel = WARN_ONCE;
		alreadyWarnedAboutUnicode = false;
	}
	else if (level == "nothing")
	{
		unicodeWarningLevel = NOTHING;
	}
}
