#pragma once

#include <napi.h>

struct AddonData
{
	Napi::FunctionReference re2Ctor;
	Napi::FunctionReference re2SetCtor;
	Napi::FunctionReference objectCreate;
	Napi::FunctionReference uint8Array;
	// Getters that throw for a receiver of another kind: brand checks that work across realms.
	Napi::FunctionReference regExpSource;
	Napi::FunctionReference sharedArrayBufferByteLength; // empty when the global is missing
};

inline AddonData *getAddonData(Napi::Env env)
{
	return env.GetInstanceData<AddonData>();
}
