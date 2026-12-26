#include "./wrapped_re2.h"
#include "./util.h"
#include "./pattern.h"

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

NAN_METHOD(WrappedRE2::New)
{

	if (!info.IsConstructCall())
	{
		// call a constructor and return the result

		std::vector<v8::Local<v8::Value>> parameters(info.Length());
		for (size_t i = 0, n = info.Length(); i < n; ++i)
		{
			parameters[i] = info[i];
		}
		auto isolate = v8::Isolate::GetCurrent();
		auto data = getAddonData(isolate);
		if (!data) return;
		auto newObject = Nan::NewInstance(Nan::GetFunction(data->re2Tpl.Get(isolate)).ToLocalChecked(), parameters.size(), &parameters[0]);
		if (!newObject.IsEmpty())
		{
			info.GetReturnValue().Set(newObject.ToLocalChecked());
		}
		return;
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

	auto context = Nan::GetCurrentContext();
	bool needFlags = true;

	if (info.Length() > 1 && !info[1]->IsUndefined())
	{
		if (info[1]->IsString())
		{
			auto isolate = v8::Isolate::GetCurrent();
			auto t = info[1]->ToString(Nan::GetCurrentContext());
			auto s = t.ToLocalChecked();
			size = utf8Length(s, isolate);
			buffer.resize(size + 1);
			data = &buffer[0];
			writeUtf8(s, isolate, data, buffer.size());
			buffer[size] = '\0';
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
		size = 0;
		needFlags = false;
	}

	// before the pattern is read: a getter of the options can run JS
	int64_t maxMem = 0;
	if (info.Length() > 2 && !parseMaxMem(info[2], maxMem))
	{
		return Nan::ThrowTypeError("Invalid maxMem option for RE2: must be a positive integer.");
	}

	const WrappedRE2 *original = nullptr;
	auto binPattern = getBinaryData(info[0]);

	if (binPattern.isBinary)
	{
		// a deprecation warning can run JS, which can detach the pattern
		size = binPattern.size;
		buffer.assign(binPattern.data, binPattern.data + size);
		buffer.push_back('\0');
		data = &buffer[0];

		source = escapeRegExp(data, size);
	}
	else if (info[0]->IsRegExp())
	{
		const auto *re = v8::RegExp::Cast(*info[0]);

		auto isolate = v8::Isolate::GetCurrent();
		auto t = re->GetSource()->ToString(Nan::GetCurrentContext());
		auto s = t.ToLocalChecked();
		size = utf8Length(s, isolate);
		buffer.resize(size + 1);
		data = &buffer[0];
		writeUtf8(s, isolate, data, buffer.size());
		buffer[size] = '\0';

		source = escapeRegExp(data, size);

		if (needFlags)
		{
			v8::RegExp::Flags flags = re->GetFlags();
			global = bool(flags & v8::RegExp::kGlobal);
			ignoreCase = bool(flags & v8::RegExp::kIgnoreCase);
			multiline = bool(flags & v8::RegExp::kMultiline);
			dotAll = bool(flags & v8::RegExp::kDotAll);
			unicode = bool(flags & v8::RegExp::kUnicode);
			sticky = bool(flags & v8::RegExp::kSticky);
			hasIndices = bool(flags & v8::RegExp::kHasIndices);
			needFlags = false;
		}
	}
	else if (info[0]->IsObject() && !info[0]->IsString())
	{
		auto object = info[0]->ToObject(context).ToLocalChecked();
		if (WrappedRE2::HasInstance(object))
		{
			original = Nan::ObjectWrap::Unwrap<WrappedRE2>(object);
		}
		if (original)
		{
			// not the translated pattern: it includes the m flag of the original
			source = original->source;
			size = source.size();
			buffer.assign(source.begin(), source.end());
			buffer.push_back('\0');
			data = &buffer[0];

			if (needFlags)
			{
				global = original->global;
				ignoreCase = original->ignoreCase;
				multiline = original->multiline;
				dotAll = original->dotAll;
				unicode = true;
				sticky = original->sticky;
				hasIndices = original->hasIndices;
				needFlags = false;
			}
		}
	}
	else if (info[0]->IsString())
	{
		auto isolate = v8::Isolate::GetCurrent();
		auto t = info[0]->ToString(Nan::GetCurrentContext());
		auto s = t.ToLocalChecked();
		size = utf8Length(s, isolate);
		buffer.resize(size + 1);
		data = &buffer[0];
		writeUtf8(s, isolate, data, buffer.size());
		buffer[size] = '\0';

		source = escapeRegExp(data, size);
	}

	if (!data)
	{
		return Nan::ThrowTypeError("Expected string, Buffer, TypedArray, DataView, ArrayBuffer, SharedArrayBuffer, RegExp, or RE2 as the 1st argument.");
	}

	if (!unicode)
	{
		switch (unicodeWarningLevel)
		{
		case THROW:
			return Nan::ThrowSyntaxError(deprecationMessage);
		case WARN:
			printDeprecationWarning(deprecationMessage);
			break;
		case WARN_ONCE:
			if (!alreadyWarnedAboutUnicode.exchange(true))
			{
				printDeprecationWarning(deprecationMessage);
			}
			break;
		default:
			break;
		}
	}

	if (original)
	{
		const auto originalMaxMem = original->regexp.options().max_mem();
		if (!maxMem)
		{
			maxMem = originalMaxMem;
		}

		// the g, y, and d flags don't change the compiled pattern
		if (ignoreCase == original->ignoreCase && multiline == original->multiline && dotAll == original->dotAll && maxMem == originalMaxMem)
		{
			(new WrappedRE2(*original, global, sticky, hasIndices))->Wrap(info.This());
			info.GetReturnValue().Set(info.This());
			return;
		}
	}

	if (translateRegExp(data, size, multiline, buffer))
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
	if (maxMem)
	{
		options.set_max_mem(maxMem);
	}

	std::unique_ptr<WrappedRE2> re2(new WrappedRE2(re2::StringPiece(data, size), options, source, global, ignoreCase, multiline, dotAll, sticky, hasIndices));
	if (!re2->regexp.ok())
	{
		return Nan::ThrowSyntaxError(re2->regexp.error().c_str());
	}
	if (!ensureUniqueNamedGroups(re2->regexp.CapturingGroupNames()))
	{
		return Nan::ThrowSyntaxError("duplicate capture group name");
	}
	re2->Wrap(info.This());
	re2.release();

	info.GetReturnValue().Set(info.This());
}
