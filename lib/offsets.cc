#include "./wrapped_re2.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

// a result is at most as long in bytes as the longest string
static constexpr size_t kMaxNumbers = v8::String::kMaxLength / sizeof(int32_t);

// re2.js checks the arguments: the input, the number of groups, and the limit, 0 for none
NAN_METHOD(WrappedRE2::Offsets)
{
	auto re2 = Nan::ObjectWrap::Unwrap<WrappedRE2>(info.This());
	if (!re2)
	{
		return Nan::ThrowTypeError("Cannot call offsets() of an invalid RE2 object.");
	}

	const size_t groupCount = Nan::To<uint32_t>(info[1]).FromMaybe(0);
	const size_t limit = Nan::To<uint32_t>(info[2]).FromMaybe(0);
	const size_t step = 2 * (1 + groupCount);

	PrepareLastString prep(re2, info[0], !re2->global && !re2->sticky);
	const StrVal &str = prep;
	if (str.isBad) return; // throws an exception

	if (str.size > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
	{
		return Nan::ThrowRangeError("The input is too long for 32-bit offsets.");
	}

	std::vector<int32_t> result;
	size_t nextIndex = 0; // the new lastIndex

	if (str.isValidIndex)
	{
		const auto anchor = re2->sticky ? re2::RE2::ANCHOR_START : re2::RE2::UNANCHORED;
		const bool sameUnits = str.isBuffer || str.isAscii;
		std::vector<re2::StringPiece> groups(1 + std::min(groupCount, static_cast<size_t>(re2->regexp.NumberOfCapturingGroups())));
		const auto &match = groups[0];

		// one position, in bytes and in the units of the result
		size_t byteIndex = str.byteIndex, index = str.index;

		for (size_t count = 1; byteIndex <= str.size && re2->findMatch(str, byteIndex, str.size, anchor, &groups[0], groups.size()); ++count)
		{
			if (result.size() + step > kMaxNumbers)
			{
				return Nan::ThrowRangeError("Too many offsets: use the limit option.");
			}

			index += toUtf16Index(sameUnits, str.data + byteIndex, match.data());
			for (const auto &group : groups)
			{
				if (!group.data())
				{
					result.insert(result.end(), 2, -1);
					continue;
				}
				const size_t start = index + toUtf16Index(sameUnits, match.data(), group.data());
				result.push_back(static_cast<int32_t>(start));
				result.push_back(static_cast<int32_t>(start + toUtf16Index(sameUnits, group.data(), group.data() + group.size())));
			}
			index = result[result.size() - 2 * groups.size() + 1];
			result.insert(result.end(), step - 2 * groups.size(), -1);
			byteIndex = match.data() - str.data + match.size();

			if (!re2->global)
			{
				nextIndex = index;
				break;
			}

			if (!match.size())
			{
				const size_t size = byteIndex < str.size ? getUtf8CharSize(str.data[byteIndex], str.size - byteIndex) : 1;
				byteIndex += size;
				index += sameUnits ? size : size == 4 ? 2 : 1;
			}

			if (limit)
			{
				// as in exec(), only a call that finds nothing resets it
				nextIndex = index;
				if (count == limit) break;
			}
		}
	}

	if (re2->global || re2->sticky)
	{
		re2->lastIndex = nextIndex;
	}

	const size_t size = result.size() * sizeof(int32_t);
	v8::Local<v8::Object> buffer;
	if (!Nan::NewBuffer(size).ToLocal(&buffer)) return; // throws an exception
	if (size) memcpy(node::Buffer::Data(buffer), result.data(), size);

	auto bytes = buffer.As<v8::Uint8Array>();
	info.GetReturnValue().Set(v8::Int32Array::New(bytes->Buffer(), bytes->ByteOffset(), result.size()));
}
