#pragma once

#include <napi.h>

struct AddonData
{
	Napi::FunctionReference re2Ctor;
	Napi::FunctionReference re2SetCtor;
	Napi::FunctionReference objectCreate;
	Napi::FunctionReference objectToString;
	Napi::FunctionReference uint8Array;
	Napi::FunctionReference sharedArrayBuffer; // empty when the global is missing
};

inline AddonData *getAddonData(Napi::Env env)
{
	return env.GetInstanceData<AddonData>();
}
