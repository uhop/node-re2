#include "./wrapped_re2.h"

#include <vector>

Napi::Value WrappedRE2::Exec(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	// unpack arguments

	auto re2 = WrappedRE2::This(info);

	PrepareLastString prep(re2, info[0]);
	StrVal& str = prep;

	const bool globalOrSticky = re2->global || re2->sticky;

	if (globalOrSticky)
	{
		if (!str.isValidIndex)
		{
			re2->lastIndex = 0;
			return env.Null();
		}
	}

	// actual work

	std::vector<re2::StringPiece> groups(re2->regexp.NumberOfCapturingGroups() + 1);

	if (!re2->findMatch(str, str.byteIndex, str.size, re2->sticky ? re2::RE2::ANCHOR_START : re2::RE2::UNANCHORED, &groups[0], groups.size()))
	{
		if (globalOrSticky)
		{
			re2->lastIndex = 0;
		}
		return env.Null();
	}

	// form a result

	auto result = Napi::Array::New(env);
	Napi::Array indices;
	if (re2->hasIndices)
	{
		indices = Napi::Array::New(env);
	}
	int indexOffset = globalOrSticky ? re2->lastIndex : 0;

	if (str.isBuffer)
	{
		for (size_t i = 0, n = groups.size(); i < n; ++i)
		{
			const auto &item = groups[i];
			const auto data = item.data();
			if (data)
			{
				result.Set(i, newBuffer(env, data, item.size()));
				if (re2->hasIndices)
				{
					auto pair = Napi::Array::New(env);
					auto offset = data - str.data - str.byteIndex;
					auto length = item.size();
					pair.Set(0u, Napi::Number::New(env, indexOffset + static_cast<int>(offset)));
					pair.Set(1u, Napi::Number::New(env, indexOffset + static_cast<int>(offset + length)));
					indices.Set(i, pair);
				}
			}
			else
			{
				result.Set(i, env.Undefined());
				if (re2->hasIndices)
				{
					indices.Set(i, env.Undefined());
				}
			}
		}
		result.Set("index", Napi::Number::New(env, indexOffset + static_cast<int>(groups[0].data() - str.data - str.byteIndex)));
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
				if (re2->hasIndices)
				{
					auto pair = Napi::Array::New(env);
					auto offset = toUtf16Index(str.isAscii, str.data + str.byteIndex, data);
					auto length = toUtf16Index(str.isAscii, data, data + item.size());
					pair.Set(0u, Napi::Number::New(env, indexOffset + static_cast<int>(offset)));
					pair.Set(1u, Napi::Number::New(env, indexOffset + static_cast<int>(offset + length)));
					indices.Set(i, pair);
				}
			}
			else
			{
				result.Set(i, env.Undefined());
				if (re2->hasIndices)
				{
					indices.Set(i, env.Undefined());
				}
			}
		}
		result.Set(
			"index",
			Napi::Number::New(env, indexOffset +
								  static_cast<int>(toUtf16Index(str.isAscii, str.data + str.byteIndex, groups[0].data()))));
	}

	if (globalOrSticky)
	{
		re2->lastIndex +=
			str.isBuffer ? groups[0].data() - str.data + groups[0].size() - str.byteIndex : toUtf16Index(str.isAscii, str.data + str.byteIndex, groups[0].data() + groups[0].size());
	}

	result.Set("input", info[0]);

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

	return result;
}
