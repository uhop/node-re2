#include "./wrapped_re2.h"

#include <string>

Napi::Value WrappedRE2::ToString(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	// actual work

	std::string buffer("/");
	buffer += re2->source;
	buffer += "/";

	if (re2->hasIndices)
	{
		buffer += "d";
	}
	if (re2->global)
	{
		buffer += "g";
	}
	if (re2->ignoreCase)
	{
		buffer += "i";
	}
	if (re2->multiline)
	{
		buffer += "m";
	}
	if (re2->dotAll)
	{
		buffer += "s";
	}
	buffer += "u";
	if (re2->sticky)
	{
		buffer += "y";
	}

	return Napi::String::New(env, buffer);
}
