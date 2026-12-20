#include "./wrapped_re2.h"

#include <algorithm>
#include <limits>
#include <vector>

Napi::Value WrappedRE2::Split(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	auto result = Napi::Array::New(env);

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	// ECMA-262 order. The limit's conversion can run JS, so it precedes the subject's cache.
	Napi::Value subject = info[0];
	if (!isBinaryValue(subject))
	{
		subject = subject.ToString();
	}

	size_t limit = std::numeric_limits<uint32_t>::max();
	if (info.Length() > 1 && !info[1].IsUndefined())
	{
		limit = info[1].ToNumber().Uint32Value();
		if (!limit)
		{
			return result;
		}
	}

	PrepareLastString prep(re2, subject);
	StrVal& str = prep;

	// actual work

	if (!str.size)
	{
		if (!re2->findMatch(str, 0, 0, RE2::UNANCHORED, nullptr, 0))
		{
			result.Set(0u, subject);
		}
		return result;
	}

	std::vector<re2::StringPiece> groups(re2->regexp.NumberOfCapturingGroups() + 1), pieces;
	const auto &match = groups[0];
	size_t pieceStart = 0, searchFrom = 0;

	// ECMAScript SplitMatcher: an unanchored search stands in for its sticky probes
	while (searchFrom < str.size && re2->findMatch(str, searchFrom, str.size, RE2::UNANCHORED, &groups[0], groups.size()))
	{
		const size_t matchStart = match.data() - str.data, matchEnd = matchStart + match.size();
		if (matchStart == str.size)
		{
			break;
		}
		searchFrom = match.size() ? matchEnd : matchStart + getUtf8CharSize(str.data[matchStart], str.size - matchStart);
		if (matchEnd == pieceStart)
		{
			continue;
		}
		pieces.push_back(re2::StringPiece(str.data + pieceStart, matchStart - pieceStart));
		pieces.insert(pieces.end(), groups.begin() + 1, groups.end());
		pieceStart = matchEnd;
		if (pieces.size() >= limit)
		{
			break;
		}
	}
	if (pieces.size() < limit)
	{
		pieces.push_back(re2::StringPiece(str.data + pieceStart, str.size - pieceStart));
	}

	// form a result

	if (str.isBuffer)
	{
		for (size_t i = 0, n = std::min(pieces.size(), limit); i < n; ++i)
		{
			const auto &item = pieces[i];
			if (item.data())
			{
				result.Set(i, newBuffer(env, item.data(), item.size()));
			}
			else
			{
				result.Set(i, env.Undefined());
			}
		}
	}
	else
	{
		for (size_t i = 0, n = std::min(pieces.size(), limit); i < n; ++i)
		{
			const auto &item = pieces[i];
			if (item.data())
			{
				result.Set(i, newString(env, item.data(), item.size()));
			}
			else
			{
				result.Set(i, env.Undefined());
			}
		}
	}

	return result;
}
