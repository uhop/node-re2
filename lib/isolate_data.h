#pragma once

#include <nan.h>

struct AddonData {
	Nan::Global<v8::FunctionTemplate> re2Tpl;
	Nan::Global<v8::FunctionTemplate> re2SetTpl;
	Nan::Global<v8::Function> bufferFrom;
};

AddonData *getAddonData(v8::Isolate *isolate);
void setAddonData(v8::Isolate *isolate, AddonData *data);
void deleteAddonData(v8::Isolate *isolate);
