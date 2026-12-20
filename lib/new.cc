#include "./wrapped_re2.h"
#include "./util.h"
#include "./pattern.h"

#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

std::atomic<bool> WrappedRE2::alreadyWarnedAboutUnicode{false};

static const char *deprecationMessage = "BMP patterns aren't supported by node-re2. An implicit \"u\" flag is assumed by the RE2 constructor. In a future major version, calling the RE2 constructor without the \"u\" flag may become forbidden, or cause a different behavior. Please see https://github.com/uhop/node-re2/issues/21 for more information.";

inline bool ensureUniqueNamedGroups(const std::map<int, std::string> &groups)
{
	std::unordered_set<std::string> names;

	for (auto group : groups)
	{
		if (!names.insert(group.second).second)
		{
			return false;
		}
	}

	return true;
}

static void parseFlags(const char *data, size_t size, bool &global, bool &ignoreCase, bool &multiline, bool &dotAll, bool &unicode, bool &sticky, bool &hasIndices)
{
	for (size_t i = 0; i < size; ++i)
	{
		switch (data[i])
		{
		case 'g':
			global = true;
			break;
		case 'i':
			ignoreCase = true;
			break;
		case 'm':
			multiline = true;
			break;
		case 's':
			dotAll = true;
			break;
		case 'u':
			unicode = true;
			break;
		case 'y':
			sticky = true;
			break;
		case 'd':
			hasIndices = true;
			break;
		}
	}
}

Napi::Value WrappedRE2::New(const Napi::CallbackInfo &info)
{
	auto env = info.Env();

	if (!info.IsConstructCall())
	{
		// call a constructor and return the result

		std::vector<napi_value> parameters(info.Length());
		for (size_t i = 0, n = info.Length(); i < n; ++i)
		{
			parameters[i] = info[i];
		}
		auto data = getAddonData(env);
		if (!data)
		{
			return env.Undefined();
		}
		return data->re2Ctor.New(parameters);
	}

	// process arguments

	std::vector<char> buffer;

	char *data = NULL;
	size_t size = 0;

	std::string source;
	bool global = false;
	bool ignoreCase = false;
	bool multiline = false;
	bool dotAll = false;
	bool unicode = false;
	bool sticky = false;
	bool hasIndices = false;

	bool needFlags = true;

	if (info.Length() > 1)
	{
		if (info[1].IsString())
		{
			size = readUtf8(info[1], buffer);
			data = &buffer[0];
		}
		else
		{
			auto bin = getBinaryData(info[1]);
			if (bin.isBinary)
			{
				size = bin.size;
				data = bin.data;
			}
		}
		parseFlags(data, size, global, ignoreCase, multiline, dotAll, unicode, sticky, hasIndices);
		size = 0;
		needFlags = false;
	}

	bool needConversion = true;

	auto binPattern = getBinaryData(info[0]);

	if (binPattern.isBinary)
	{
		size = binPattern.size;
		data = binPattern.data;

		source = escapeRegExp(data, size);
	}
	else if (auto re2 = WrappedRE2::Unwrap(info[0]))
	{
		const auto &pattern = re2->regexp.pattern();
		size = pattern.size();
		buffer.resize(size + 1);
		data = &buffer[0];
		memcpy(data, pattern.data(), size);
		needConversion = false;

		source = re2->source;

		if (needFlags)
		{
			global = re2->global;
			ignoreCase = re2->ignoreCase;
			multiline = re2->multiline;
			dotAll = re2->dotAll;
			unicode = true;
			sticky = re2->sticky;
			hasIndices = re2->hasIndices;
			needFlags = false;
		}
	}
	else if (Napi::Value reSource; getRegExpSource(info[0], reSource))
	{
		auto re = info[0].As<Napi::Object>();

		if (needFlags)
		{
			std::vector<char> flags;
			const size_t flagsSize = readUtf8(re.Get("flags").ToString(), flags);
			parseFlags(&flags[0], flagsSize, global, ignoreCase, multiline, dotAll, unicode, sticky, hasIndices);
			needFlags = false;
		}

		size = readUtf8(reSource.ToString(), buffer);
		data = &buffer[0];

		source = escapeRegExp(data, size);
	}
	else if (info[0].IsString())
	{
		size = readUtf8(info[0], buffer);
		data = &buffer[0];

		source = escapeRegExp(data, size);
	}

	if (!data)
	{
		throw Napi::TypeError::New(env, "Expected string, Buffer, TypedArray, DataView, ArrayBuffer, SharedArrayBuffer, RegExp, or RE2 as the 1st argument.");
	}

	if (!unicode)
	{
		switch (unicodeWarningLevel)
		{
		case THROW:
			throw Napi::SyntaxError::New(env, deprecationMessage);
		case WARN:
			printDeprecationWarning(env, deprecationMessage);
			break;
		case WARN_ONCE:
			if (!alreadyWarnedAboutUnicode.exchange(true))
			{
				printDeprecationWarning(env, deprecationMessage);
			}
			break;
		default:
			break;
		}
	}

	if (needConversion && translateRegExp(data, size, multiline, buffer))
	{
		size = buffer.size() - 1;
		data = &buffer[0];
	}

	// create and return an object

	re2::RE2::Options options;
	options.set_case_sensitive(!ignoreCase);
	options.set_one_line(!multiline); // to track this state, otherwise it is ignored
	options.set_dot_nl(dotAll);
	options.set_log_errors(false); // inappropriate when embedding

	std::unique_ptr<WrappedRE2> re2(new WrappedRE2(re2::StringPiece(data, size), options, source, global, ignoreCase, multiline, dotAll, sticky, hasIndices));
	if (!re2->regexp.ok())
	{
		throw Napi::SyntaxError::New(env, re2->regexp.error());
	}
	if (!ensureUniqueNamedGroups(re2->regexp.CapturingGroupNames()))
	{
		throw Napi::SyntaxError::New(env, "duplicate capture group name");
	}
	wrapObject(info.This().As<Napi::Object>(), std::move(re2));

	return info.This();
}
