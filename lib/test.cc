#include "./wrapped_re2.h"

#include <vector>

Napi::Value WrappedRE2::Test(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	PrepareLastString prep(re2, info[0]);
	StrVal& str = prep;

	if (!re2->global && !re2->sticky)
	{
		return Napi::Boolean::New(env, re2->findMatch(str, 0, str.size, re2::RE2::UNANCHORED, NULL, 0));
	}

	if (!str.isValidIndex)
	{
		re2->lastIndex = 0;
		return Napi::Boolean::New(env, false);
	}

	// actual work

	re2::StringPiece match;
	if (re2->findMatch(str, str.byteIndex, str.size, re2->sticky ? re2::RE2::ANCHOR_START : re2::RE2::UNANCHORED, &match, 1))
	{
		re2->lastIndex +=
			str.isBuffer ? match.data() - str.data + match.size() - str.byteIndex : toUtf16Index(str.isAscii, str.data + str.byteIndex, match.data() + match.size());
		return Napi::Boolean::New(env, true);
	}
	re2->lastIndex = 0;
	return Napi::Boolean::New(env, false);
}
