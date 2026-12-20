#include "./util.h"

bool callBrandGetter(const Napi::FunctionReference &getter, const Napi::Value &value, Napi::Value *result)
{
	if (getter.IsEmpty() || value.Type() != napi_object)
	{
		return false;
	}
	napi_env env = value.Env();
	napi_value returned = nullptr;
	if (napi_call_function(env, value, getter.Value(), 0, nullptr, &returned) != napi_ok)
	{
		bool pending = false;
		if (napi_is_exception_pending(env, &pending) == napi_ok && pending)
		{
			napi_value ignored;
			napi_get_and_clear_last_exception(env, &ignored);
		}
		return false;
	}
	if (result)
	{
		*result = Napi::Value(env, returned);
	}
	return true;
}

bool getRegExpSource(const Napi::Value &value, Napi::Value &source)
{
	auto data = getAddonData(value.Env());
	return data && callBrandGetter(data->regExpSource, value, &source);
}

size_t readUtf8(const Napi::Value &text, std::vector<char> &buffer)
{
	napi_env env = text.Env();
	size_t size = 0;
	check(env, napi_get_value_string_utf8(env, text, nullptr, 0, &size));
	buffer.resize(size + 1);
	check(env, napi_get_value_string_utf8(env, text, &buffer[0], buffer.size(), &size));
	buffer[size] = '\0';
	return size;
}

void printDeprecationWarning(Napi::Env env, const char *warning)
{
	auto console = env.Global().Get("console");
	if (!console.IsObject())
	{
		return;
	}
	auto method = console.As<Napi::Object>().Get("error");
	if (!method.IsFunction())
	{
		return;
	}
	std::string prefixedWarning = "DeprecationWarning: ";
	prefixedWarning += warning;
	method.As<Napi::Function>().Call(console, {Napi::String::New(env, prefixedWarning)});
}
