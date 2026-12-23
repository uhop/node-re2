#include "./wrapped_re2.h"

#include <vector>

NAN_METHOD(WrappedRE2::Match)
{

	// unpack arguments

	auto re2 = Nan::ObjectWrap::Unwrap<WrappedRE2>(info.This());
	if (!re2)
	{
		info.GetReturnValue().SetNull();
		return;
	}

	PrepareLastString prep(re2, info[0], re2->global || !re2->sticky);
	StrVal& str = prep;
	if (str.isBad) return; // throws an exception

	if (!str.isValidIndex)
	{
		re2->lastIndex = 0;
		info.GetReturnValue().SetNull();
		return;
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
			re2->lastIndex = 0;
			info.GetReturnValue().SetNull();
			return;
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
			info.GetReturnValue().SetNull();
			return;
		}
	}

	// form a result

	const bool needIndices = !re2->global && re2->hasIndices;
	const size_t indexOffset = re2->sticky ? re2->lastIndex : 0;
	auto result = Nan::New<v8::Array>(), indices = Nan::New<v8::Array>();

	if (str.isBuffer)
	{
		for (size_t i = 0, n = groups.size(); i < n; ++i)
		{
			const auto &item = groups[i];
			const auto data = item.data();
			if (data)
			{
				defineItem(result, i, Nan::CopyBuffer(data, item.size()).ToLocalChecked());
				if (needIndices)
				{
					auto pair = Nan::New<v8::Array>();
					auto offset = indexOffset + (data - str.data - byteIndex);
					auto length = item.size();
					defineItem(pair, 0, Nan::New<v8::Integer>(static_cast<int>(offset)));
					defineItem(pair, 1, Nan::New<v8::Integer>(static_cast<int>(offset + length)));
					defineItem(indices, i, pair);
				}
			}
			else
			{
				defineItem(result, i, Nan::Undefined());
				if (needIndices)
					defineItem(indices, i, Nan::Undefined());
			}
		}
		if (!re2->global)
		{
			defineProperty(result, "index", Nan::New<v8::Integer>(static_cast<int>(groups[0].data() - str.data)));
			defineProperty(result, "input", info[0]);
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
				defineItem(result, i, Nan::New(data, item.size()).ToLocalChecked());
				if (needIndices)
				{
					auto pair = Nan::New<v8::Array>();
					auto offset = indexOffset + toUtf16Index(str.isAscii, str.data + byteIndex, data);
					auto length = toUtf16Index(str.isAscii, data, data + item.size());
					defineItem(pair, 0, Nan::New<v8::Integer>(static_cast<int>(offset)));
					defineItem(pair, 1, Nan::New<v8::Integer>(static_cast<int>(offset + length)));
					defineItem(indices, i, pair);
				}
			}
			else
			{
				defineItem(result, i, Nan::Undefined());
				if (needIndices)
				{
					defineItem(indices, i, Nan::Undefined());
				}
			}
		}
		if (!re2->global)
		{
			defineProperty(result, "index", Nan::New<v8::Integer>(static_cast<int>(toUtf16Index(str.isAscii, str.data, groups[0].data()))));
			defineProperty(result, "input", info[0]);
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
			auto groups = Nan::New<v8::Object>();
			Nan::SetPrototype(groups, Nan::Null());

			for (auto group : groupNames)
			{
				auto value = Nan::Get(result, group.first);
				if (!value.IsEmpty())
				{
					Nan::Set(groups, Nan::New(group.second).ToLocalChecked(), value.ToLocalChecked());
				}
			}

			defineProperty(result, "groups", groups);

			if (re2->hasIndices)
			{
				auto indexGroups = Nan::New<v8::Object>();
				Nan::SetPrototype(indexGroups, Nan::Null());

				for (auto group : groupNames)
				{
					auto value = Nan::Get(indices, group.first);
					if (!value.IsEmpty())
					{
						Nan::Set(indexGroups, Nan::New(group.second).ToLocalChecked(), value.ToLocalChecked());
					}
				}

				defineProperty(indices, "groups", indexGroups);
			}
		}
		else
		{
			defineProperty(result, "groups", Nan::Undefined());
			if (re2->hasIndices)
			{
				defineProperty(indices, "groups", Nan::Undefined());
			}
		}
		if (re2->hasIndices)
		{
			defineProperty(result, "indices", indices);
		}
	}

	info.GetReturnValue().Set(result);
}
