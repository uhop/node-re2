#pragma once

#include <napi.h>

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "./addon_data.h"

inline void check(napi_env env, napi_status status)
{
	if (status != napi_ok)
	{
		throw Napi::Error::New(env);
	}
}

[[noreturn]] inline void throwInvalidLength(napi_env env)
{
	bool pending = false;
	if (napi_is_exception_pending(env, &pending) == napi_ok && pending)
	{
		napi_value ignored;
		napi_get_and_clear_last_exception(env, &ignored);
	}
	throw Napi::RangeError::New(env, "Invalid string length");
}

// Node-API cannot ask the engine for its string limit. This is V8's on 64-bit
// platforms; a smaller engine limit still fails in newString().
constexpr size_t kMaxStringLength = (1 << 29) - 24;

inline Napi::Value newString(napi_env env, const char *data, size_t size)
{
	napi_value result;
	if (napi_create_string_utf8(env, data, size, &result) != napi_ok)
	{
		throwInvalidLength(env);
	}
	return Napi::Value(env, result);
}

inline Napi::Value newBuffer(napi_env env, const char *data, size_t size)
{
	napi_value result;
	if (napi_create_buffer_copy(env, size, data, nullptr, &result) != napi_ok)
	{
		throwInvalidLength(env);
	}
	return Napi::Value(env, result);
}

inline Napi::Object newNullObject(Napi::Env env)
{
	return getAddonData(env)->objectCreate.Call({env.Null()}).As<Napi::Object>();
}

// Node-API runs finalizers from the event loop, so a synchronous loop that
// creates objects would keep every native part until it ends. A holder lets a
// sweep free the native part as soon as GC collects the JS object.
template <typename T>
struct Holder
{
	T *native;
	napi_env env;
	napi_ref weak;
	size_t index;
};

// Per thread, as an environment is. A wrapped object of another class, or of
// another addon, unwraps to a foreign pointer, so an unwrapped pointer is used
// only if `holders` lists it: cheaper than a Node-API type tag check.
template <typename T>
struct Registry
{
	static constexpr size_t kMinSweep = 1024;

	std::unordered_set<const void *> holders;
	std::vector<Holder<T> *> unswept;
	size_t created = 0, threshold = kMinSweep;

	static Registry &get()
	{
		thread_local Registry registry;
		return registry;
	}

	void freeNative(Holder<T> *holder)
	{
		delete holder->native;
		holder->native = nullptr;
		auto last = unswept.back();
		unswept[holder->index] = last;
		last->index = holder->index;
		unswept.pop_back();
	}

	// amortized O(1) per created object: the next sweep waits for as many new objects as survived
	void sweep(napi_env env)
	{
		constexpr size_t kScopeSize = 4096;
		for (size_t i = 0; i < unswept.size();)
		{
			Napi::HandleScope scope(env);
			for (size_t n = 0; n < kScopeSize && i < unswept.size(); ++n)
			{
				auto holder = unswept[i];
				napi_value value = nullptr;
				if (holder->env == env && napi_get_reference_value(env, holder->weak, &value) == napi_ok && !value)
				{
					freeNative(holder);
				}
				else
				{
					++i;
				}
			}
		}
		created = 0;
		threshold = std::max(kMinSweep, unswept.size());
	}
};

template <typename T>
inline void wrapObject(const Napi::Object &object, std::unique_ptr<T> native)
{
	napi_env env = object.Env();
	auto &registry = Registry<T>::get();
	if (++registry.created >= registry.threshold)
	{
		registry.sweep(env);
	}
	std::unique_ptr<Holder<T>> holder(new Holder<T>{native.get(), env, nullptr, registry.unswept.size()});
	check(env, napi_wrap(
				   env, object, holder.get(), [](napi_env env, void *data, void *)
				   {
					   auto &registry = Registry<T>::get();
					   auto holder = static_cast<Holder<T> *>(data);
					   if (holder->native)
					   {
						   registry.freeNative(holder);
					   }
					   napi_delete_reference(env, holder->weak);
					   registry.holders.erase(holder);
					   delete holder;
				   },
				   nullptr, &holder->weak));
	native.release();
	registry.holders.insert(holder.get());
	registry.unswept.push_back(holder.release());
}

template <typename T>
inline T *unwrapObject(const Napi::Value &value)
{
	void *data = nullptr;
	if (napi_unwrap(value.Env(), value, &data) != napi_ok || !Registry<T>::get().holders.count(data))
	{
		return nullptr;
	}
	return static_cast<Holder<T> *>(data)->native;
}

// calls a getter of AddonData as a brand check: false, with no exception left, if it throws
bool callBrandGetter(const Napi::FunctionReference &getter, const Napi::Value &value, Napi::Value *result = nullptr);

// false if the value is not a RegExp of any realm
bool getRegExpSource(const Napi::Value &value, Napi::Value &source);

// reads a string as NUL-terminated UTF-8, returns its size without the NUL
size_t readUtf8(const Napi::Value &text, std::vector<char> &buffer);

void printDeprecationWarning(Napi::Env env, const char *warning);
