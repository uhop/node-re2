#include "./wrapped_re2.h"

#include <vector>

NAN_METHOD(WrappedRE2::Exec)
{

	// unpack arguments

	auto re2 = Nan::ObjectWrap::Unwrap<WrappedRE2>(info.This());
	if (!re2)
	{
		info.GetReturnValue().SetNull();
		return;
	}

	const bool globalOrSticky = re2->global || re2->sticky;

	PrepareLastString prep(re2, info[0], !globalOrSticky);
	StrVal& str = prep;
	if (str.isBad) return; // throws an exception

	if (globalOrSticky)
	{
		if (!str.isValidIndex)
		{
			re2->lastIndex = 0;
			info.GetReturnValue().SetNull();
			return;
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
		info.GetReturnValue().SetNull();
		return;
	}

	// form a result

	auto result = Nan::New<v8::Array>(), indices = Nan::New<v8::Array>();
	int indexOffset = globalOrSticky ? re2->lastIndex : 0;

	if (str.isBuffer)
	{
		for (size_t i = 0, n = groups.size(); i < n; ++i)
		{
			const auto &item = groups[i];
			const auto data = item.data();
			if (data)
			{
				defineItem(result, i, Nan::CopyBuffer(data, item.size()).ToLocalChecked());
				if (re2->hasIndices)
				{
					auto pair = Nan::New<v8::Array>();
					auto offset = data - str.data - str.byteIndex;
					auto length = item.size();
					defineItem(pair, 0, Nan::New<v8::Integer>(indexOffset + static_cast<int>(offset)));
					defineItem(pair, 1, Nan::New<v8::Integer>(indexOffset + static_cast<int>(offset + length)));
					defineItem(indices, i, pair);
				}
			}
			else
			{
				defineItem(result, i, Nan::Undefined());
				if (re2->hasIndices)
				{
					defineItem(indices, i, Nan::Undefined());
				}
			}
		}
		defineProperty(result, "index", Nan::New<v8::Integer>(indexOffset + static_cast<int>(groups[0].data() - str.data - str.byteIndex)));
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
				if (re2->hasIndices)
				{
					auto pair = Nan::New<v8::Array>();
					auto offset = toUtf16Index(str.isAscii, str.data + str.byteIndex, data);
					auto length = toUtf16Index(str.isAscii, data, data + item.size());
					defineItem(pair, 0, Nan::New<v8::Integer>(indexOffset + static_cast<int>(offset)));
					defineItem(pair, 1, Nan::New<v8::Integer>(indexOffset + static_cast<int>(offset + length)));
					defineItem(indices, i, pair);
				}
			}
			else
			{
				defineItem(result, i, Nan::Undefined());
				if (re2->hasIndices)
				{
					defineItem(indices, i, Nan::Undefined());
				}
			}
		}
		defineProperty(
			result,
			"index",
			Nan::New<v8::Integer>(indexOffset +
								  static_cast<int>(toUtf16Index(str.isAscii, str.data + str.byteIndex, groups[0].data()))));
	}

	if (globalOrSticky)
	{
		re2->lastIndex +=
			str.isBuffer ? groups[0].data() - str.data + groups[0].size() - str.byteIndex : toUtf16Index(str.isAscii, str.data + str.byteIndex, groups[0].data() + groups[0].size());
	}

	defineProperty(result, "input", info[0]);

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

	info.GetReturnValue().Set(result);
}
