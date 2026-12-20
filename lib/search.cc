#include "./wrapped_re2.h"

Napi::Value WrappedRE2::Search(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	PrepareLastString prep(re2, info[0]);
	StrVal& str = prep;

	if (!str.data)
		return env.Undefined();

	// actual work

	re2::StringPiece match;

	if (re2->findMatch(str, 0, str.size, re2->sticky ? re2::RE2::ANCHOR_START : re2::RE2::UNANCHORED, &match, 1))
	{
		return Napi::Number::New(env, static_cast<int>(str.isBuffer ? match.data() - str.data : toUtf16Index(str.isAscii, str.data, match.data())));
	}

	return Napi::Number::New(env, -1);
}
