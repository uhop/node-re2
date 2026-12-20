#include "./util.h"

bool isRegExp(const Napi::Value &value)
{
	if (!value.IsObject())
	{
		return false;
	}
	auto tag = getAddonData(value.Env())->objectToString.Call(value, {});
	return tag.IsString() && tag.As<Napi::String>().Utf8Value() == "[object RegExp]";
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
