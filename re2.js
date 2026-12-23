// @ts-self-types="./re2.d.ts"
'use strict';

const {isAnyArrayBuffer} = require('node:util/types');

const RE2 = require('./build/Release/re2.node');
// const RE2 = require('./build/Debug/re2.node');

const setAliases = (object, dict) => {
  for (let [name, alias] of Object.entries(dict)) {
    Object.defineProperty(
      object,
      alias,
      Object.getOwnPropertyDescriptor(object, name)
    );
  }
};

setAliases(RE2.prototype, {
  match: Symbol.match,
  search: Symbol.search,
  replace: Symbol.replace,
  split: Symbol.split
});

const iterateMatches = function* (source, input, nextIndex) {
  const re = new RE2(source);
  re.lastIndex = source.lastIndex;
  for (;;) {
    const result = re.exec(input);
    if (!result) break;
    if (!result[0].length) re.lastIndex = nextIndex(re.lastIndex);
    yield result;
  }
};

const iterateStringMatches = (source, str) =>
  iterateMatches(
    source,
    str,
    index => index + (str.codePointAt(index) > 0xffff ? 2 : 1)
  );

const getUtf8CharSize = lead =>
  lead < 0xc0 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;

const iterateByteMatches = (source, input) => {
  const bytes = ArrayBuffer.isView(input)
    ? new Uint8Array(input.buffer, input.byteOffset, input.byteLength)
    : new Uint8Array(input);
  return iterateMatches(source, input, index =>
    index < bytes.length
      ? Math.min(index + getUtf8CharSize(bytes[index]), bytes.length)
      : index + 1
  );
};

const nativeOffsets = RE2.prototype.offsets;

const isUint32 = value =>
  Number.isInteger(value) && value >= 0 && value <= 0xffffffff;

RE2.prototype.offsets = function (input, {groups = 0, limit = Infinity} = {}) {
  if (!isUint32(groups))
    throw new RangeError('groups must be a non-negative integer');
  if (limit !== Infinity && (!limit || !isUint32(limit)))
    throw new RangeError('limit must be a positive integer');
  return nativeOffsets.call(
    this,
    input,
    groups,
    limit === Infinity ? 0 : limit
  );
};

RE2.prototype.matchAll = function (input) {
  if (!this.global) throw new TypeError('matchAll() requires the g flag');
  return ArrayBuffer.isView(input) || isAnyArrayBuffer(input)
    ? iterateByteMatches(this, input)
    : iterateStringMatches(this, String(input));
};

RE2.prototype[Symbol.matchAll] = function* (str) {
  if (!this.global)
    throw TypeError(
      'String.prototype.matchAll() is called with a non-global RE2 argument'
    );

  yield* iterateStringMatches(this, String(str));
};

module.exports = RE2;
module.exports.RE2 = RE2;
