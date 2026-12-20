#pragma once

#include <napi.h>
#include <re2/re2.h>
#include <re2/set.h>

#include "./addon_data.h"
#include "./util.h"

#include <string>
#include <vector>

class WrappedRE2Set
{
public:
	static Napi::Function Init(Napi::Env env);

	static inline WrappedRE2Set *Unwrap(const Napi::Value &value)
	{
		return unwrapObject<WrappedRE2Set>(value);
	}

	// for methods: a wrong receiver throws, as RegExp methods do
	static inline WrappedRE2Set *This(const Napi::CallbackInfo &info)
	{
		auto object = Unwrap(info.This());
		if (!object)
		{
			throw Napi::TypeError::New(info.Env(), "Illegal invocation");
		}
		return object;
	}

private:
	WrappedRE2Set(const re2::RE2::Options &options, re2::RE2::Anchor anchor, const std::string &flags) : set(options, anchor), flags(flags), anchor(anchor), maxMem(options.max_mem()) {}

	static Napi::Value New(const Napi::CallbackInfo &info);
	static Napi::Value Test(const Napi::CallbackInfo &info);
	static Napi::Value Match(const Napi::CallbackInfo &info);
	static Napi::Value ToString(const Napi::CallbackInfo &info);

	static Napi::Value GetFlags(const Napi::CallbackInfo &info);
	static Napi::Value GetSources(const Napi::CallbackInfo &info);
	static Napi::Value GetSource(const Napi::CallbackInfo &info);
	static Napi::Value GetSize(const Napi::CallbackInfo &info);
	static Napi::Value GetAnchor(const Napi::CallbackInfo &info);
	static Napi::Value GetMaxMem(const Napi::CallbackInfo &info);

	re2::RE2::Set set;
	std::vector<std::string> sources;
	std::string combinedSource;
	std::string flags;
	re2::RE2::Anchor anchor;
	int64_t maxMem;
};

