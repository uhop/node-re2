#include "./wrapped_re2.h"

#include <vector>

Napi::Value WrappedRE2::Match(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	PrepareLastString prep(re2, info[0]);
	StrVal& str = prep;

	if (!str.isValidIndex)
	{
		re2->lastIndex = 0;
		return env.Null();
	}

	std::vector<re2::StringPiece> groups;
	size_t byteIndex = 0;
	auto anchor = re2::RE2::UNANCHORED;

	// actual work

	if (re2->global)
	{
		// global: collect all matches

		re2::StringPiece match;

		if (re2->sticky)
		{
			anchor = re2::RE2::ANCHOR_START;
		}

		while (re2->findMatch(str, byteIndex, str.size, anchor, &match, 1))
		{
			groups.push_back(match);
			size_t offset = match.data() - str.data;
			if (match.size())
			{
				byteIndex = offset + match.size();
			}
			else
			{
				// zero-width match: advance one code point or the loop never terminates
				byteIndex = offset + (offset < str.size ? getUtf8CharSize(str.data[offset], str.size - offset) : 1);
			}
		}

		if (groups.empty())
		{
			return env.Null();
		}
	}
	else
	{
		// non-global: just like exec()

		if (re2->sticky)
		{
			byteIndex = str.byteIndex;
			anchor = RE2::ANCHOR_START;
		}

		groups.resize(re2->regexp.NumberOfCapturingGroups() + 1);
		if (!re2->findMatch(str, byteIndex, str.size, anchor, &groups[0], groups.size()))
		{
			if (re2->sticky)
				re2->lastIndex = 0;
			return env.Null();
		}
	}

	// form a result

	const bool needIndices = !re2->global && re2->hasIndices;
	const size_t indexOffset = re2->sticky ? re2->lastIndex : 0;
	auto result = Napi::Array::New(env);
	Napi::Array indices;
	if (needIndices)
	{
		indices = Napi::Array::New(env);
	}

	if (str.isBuffer)
	{
		for (size_t i = 0, n = groups.size(); i < n; ++i)
		{
			const auto &item = groups[i];
			const auto data = item.data();
			if (data)
			{
				result.Set(i, newBuffer(env, data, item.size()));
				if (needIndices)
				{
					auto pair = Napi::Array::New(env);
					auto offset = indexOffset + (data - str.data - byteIndex);
					auto length = item.size();
					pair.Set(0u, Napi::Number::New(env, static_cast<int>(offset)));
					pair.Set(1u, Napi::Number::New(env, static_cast<int>(offset + length)));
					indices.Set(i, pair);
				}
			}
			else
			{
				result.Set(i, env.Undefined());
				if (needIndices)
					indices.Set(i, env.Undefined());
			}
		}
		if (!re2->global)
		{
			result.Set("index", Napi::Number::New(env, static_cast<int>(groups[0].data() - str.data)));
			result.Set("input", info[0]);
		}
	}
	else
	{
		for (size_t i = 0, n = groups.size(); i < n; ++i)
		{
			const auto &item = groups[i];
			const auto data = item.data();
			if (data)
			{
				result.Set(i, newString(env, data, item.size()));
				if (needIndices)
				{
					auto pair = Napi::Array::New(env);
					auto offset = indexOffset + toUtf16Index(str.isAscii, str.data + byteIndex, data);
					auto length = toUtf16Index(str.isAscii, data, data + item.size());
					pair.Set(0u, Napi::Number::New(env, static_cast<int>(offset)));
					pair.Set(1u, Napi::Number::New(env, static_cast<int>(offset + length)));
					indices.Set(i, pair);
				}
			}
			else
			{
				result.Set(i, env.Undefined());
				if (needIndices)
				{
					indices.Set(i, env.Undefined());
				}
			}
		}
		if (!re2->global)
		{
			result.Set("index", Napi::Number::New(env, static_cast<int>(toUtf16Index(str.isAscii, str.data, groups[0].data()))));
			result.Set("input", info[0]);
		}
	}

	if (re2->global)
	{
		re2->lastIndex = 0;
	}
	else if (re2->sticky)
	{
		re2->lastIndex +=
			str.isBuffer ? groups[0].data() - str.data + groups[0].size() - byteIndex : toUtf16Index(str.isAscii, str.data + byteIndex, groups[0].data() + groups[0].size());
	}

	if (!re2->global)
	{
		const auto &groupNames = re2->regexp.CapturingGroupNames();
		if (!groupNames.empty())
		{
			auto groups = newNullObject(env);

			for (auto group : groupNames)
			{
				groups.Set(group.second, result.Get(static_cast<uint32_t>(group.first)));
			}

			result.Set("groups", groups);

			if (re2->hasIndices)
			{
				auto indexGroups = newNullObject(env);

				for (auto group : groupNames)
				{
					indexGroups.Set(group.second, indices.Get(static_cast<uint32_t>(group.first)));
				}

				indices.Set("groups", indexGroups);
			}
		}
		else
		{
			result.Set("groups", env.Undefined());
			if (re2->hasIndices)
			{
				indices.Set("groups", env.Undefined());
			}
		}
		if (re2->hasIndices)
		{
			result.Set("indices", indices);
		}
	}

	return result;
}
