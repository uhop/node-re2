# node-re2 [![NPM version][npm-img]][npm-url]

[npm-img]: https://img.shields.io/npm/v/re2.svg
[npm-url]: https://npmjs.org/package/re2

This project provides Node.js bindings for [RE2](https://github.com/google/re2):
a fast, safe alternative to backtracking regular expression engines written by [Russ Cox](http://swtch.com/~rsc/) in C++.
To learn more about RE2, start with [Regular Expression Matching in the Wild](http://swtch.com/~rsc/regexp/regexp3.html). More resources are on his [Implementing Regular Expressions](http://swtch.com/~rsc/regexp/) page.

`RE2`'s regular expression language is almost a superset of what `RegExp` provides
(see [Syntax](https://github.com/google/re2/wiki/Syntax)),
but it lacks backreferences and lookahead assertions. See below for details.

`RE2` always works in [Unicode mode](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/unicode) &mdash; character codes are interpreted as Unicode code points, not as binary values of UTF-16.
See [Unicode support](https://github.com/uhop/node-re2/wiki/Unicode-support) for details.

`RE2` emulates standard `RegExp`, making it a practical drop-in replacement in most cases.
It also provides `String`-based regular expression methods. The constructor accepts `RegExp` directly, honoring all properties.

It can work with binary data directly &mdash; [Node.js Buffers](https://nodejs.org/api/buffer.html), typed arrays, `DataView`, `ArrayBuffer`, `SharedArrayBuffer` &mdash; reducing overhead and making processing of long files fast.

The project is a C++ addon built with [nan](https://github.com/nodejs/nan). It cannot be used in web browsers.
All documentation is in this README and in the [wiki](https://github.com/uhop/node-re2/wiki) &mdash; browse the [index](https://github.com/uhop/node-re2/wiki/Home), or [search it](https://uhop.github.io/wiki-search/app/?wiki=uhop/node-re2) by name.

## Why use node-re2?

The built-in Node.js regular expression engine can run in exponential time with a special combination:
 - A vulnerable regular expression
 - "Evil input"

This can lead to what is known as a [Regular Expression Denial of Service (ReDoS)](https://www.owasp.org/index.php/Regular_expression_Denial_of_Service_-_ReDoS).
To check if your regular expressions are vulnerable, try one of these projects:
 - [rxxr2](http://www.cs.bham.ac.uk/~hxt/research/rxxr2/)
 - [safe-regex](https://github.com/substack/safe-regex)

Neither project is perfect.

node-re2 protects against ReDoS by evaluating patterns in `RE2` instead of the built-in regex engine.

To run the bundled benchmark (make sure node-re2 is built first):

```bash
npx nano-bench bench/bad-pattern.mjs
```

### Threat model

node-re2 is designed to match untrusted text, such as user input or data from the network, against patterns that you write. Matching time grows linearly with the length of the text, whatever the text contains.

node-re2 makes no promise for untrusted patterns. A pattern decides how much memory and time it takes to compile, and a long pattern full of Unicode property classes can exhaust the memory of the process. For more information, see [Memory cost of Unicode classes](https://github.com/uhop/node-re2/wiki/Unicode-support#memory-cost-of-unicode-classes) in the wiki. If your application compiles patterns that its users supply, treat them as untrusted input and limit their size before you build them.

## Standard features

`RE2` objects are created just like `RegExp`:

* [`new RE2(pattern[, flags])`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp)

Supported flags: `g` (global), `i` (ignoreCase), `m` (multiline), `s` (dotAll), `u` (unicode, always on), `y` (sticky), `d` (hasIndices).

Supported properties:

* [`re2.lastIndex`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/lastIndex)
* [`re2.global`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/global)
* [`re2.ignoreCase`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/ignoreCase)
* [`re2.multiline`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/multiline)
* [`re2.dotAll`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/dotAll)
* [`re2.unicode`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/unicode) &mdash; always `true`; see details below.
* [`re2.sticky`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/sticky)
* [`re2.hasIndices`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/hasIndices)
* [`re2.source`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/source)
* [`re2.flags`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/flags)

Supported methods:

* [`re2.exec(str)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/exec)
* [`re2.test(str)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/test)
* [`re2.toString()`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/RegExp/toString)

Well-known symbol-based methods are supported (see [Symbols](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol)):

* [`re2[Symbol.match](str)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol/match)
* [`re2[Symbol.matchAll](str)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol/matchAll)
* [`re2[Symbol.search](str)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol/search)
* [`re2[Symbol.replace](str, newSubStr|function)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol/replace)
* [`re2[Symbol.split](str[, limit])`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Symbol/split)

This lets you use `RE2` instances on strings directly, just like `RegExp`:

```js
const re = new RE2('1');
'213'.match(re);        // [ '1', index: 1, input: '213' ]
'213'.search(re);       // 1
'213'.replace(re, '+'); // 2+3
'213'.split(re);        // [ '2', '3' ]

Array.from('2131'.matchAll(new RE2('1', 'g'))); // matchAll requires the g flag
// [['1', index: 1, input: '2131'], ['1', index: 3, input: '2131']]
```

[Named groups](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Regular_expressions/Named_capturing_group) are supported.

## Extensions

### Shortcut construction

`RE2` can be created from a regular expression:

```js
const re1 = new RE2(/ab*/ig); // from a RegExp object
const re2 = new RE2(re1);     // from another RE2 object
```

### `String` methods

`RE2` provides the standard `String` regex methods with swapped receiver and argument:

* `re2.match(str)`
  * See [`str.match(regexp)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/String/match)
* `re2.matchAll(str)`
  * See [`str.matchAll(regexp)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/String/matchAll)
* `re2.replace(str, newSubStr|function)`
  * See [`str.replace(regexp, newSubStr|function)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/String/replace)
* `re2.search(str)`
  * See [`str.search(regexp)`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/String/search)
* `re2.split(str[, limit])`
  * See [`str.split(regexp[, limit])`](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/String/split)

These methods are also available as well-known symbol-based methods for transparent use with ES6 string/regex machinery.

### UTF-8 bytes

<a name="buffer-support"></a>

Most methods accept UTF-8 bytes instead of a string, which skips the conversion that a string needs.
Pass the bytes in any standard binary object: a `TypedArray` such as `Uint8Array`, a `DataView`,
an `ArrayBuffer`, or a `SharedArrayBuffer`. A Node.js `Buffer` is a `Uint8Array`, so it works too.
Views are read at their byte offset and length.

The following example searches the bytes of a string:

```js
const bytes = new TextEncoder().encode('тест матч тест');
const result = new RE2('матч').exec(bytes);

result.index; // 9, in bytes
new TextDecoder().decode(result[0]); // 'матч'
```

The following methods accept bytes:

* `re2.exec(bytes)`
* `re2.test(bytes)`
* `re2.match(bytes)`
* `re2.matchAll(bytes)`
* [`re2.offsets(bytes[, options])`](#offsets)
* `re2.search(bytes)`
* `re2.split(bytes[, limit])`
* `re2.replace(bytes, replacer)`

To visit every match in bytes, call `re2.matchAll(bytes)`. The standard `re2[Symbol.matchAll]()` converts its argument to a string,
as `RegExp` does, so a `Uint8Array` becomes a list of numbers, such as `"209,130"`.

Patterns, flags, and `replace()` replacement values can be binary objects too.

Differences from string-based versions:

* All binary input is assumed to be encoded as [UTF-8](https://en.wikipedia.org/wiki/UTF-8)
  (ASCII is a proper subset of UTF-8).
* Results are `Buffer` objects for any binary input, even in composite objects.
  They work wherever a `Uint8Array` does. To get a string, use `TextDecoder` or
  [`buf.toString()`](https://nodejs.org/api/buffer.html#buffer_buf_tostring_encoding_start_end).
* All offsets and lengths are in bytes, not characters (each UTF-8 character occupies 1–4 bytes).
  This lets you slice the bytes directly without costly character-to-byte recalculations.
* Writing to a `SharedArrayBuffer` concurrently while it is being matched yields unspecified
  match results (reads are always kept in bounds).

When you pass a replacer function to `re2.replace()`, it receives the match and groups as strings, and the offset in characters. To receive `Buffer` objects and a byte offset instead, set `useBuffers` to `true` on the function. Either way, the input argument is a string for string input, or the binary object that you passed:

```js
function strReplacer(match, offset, input) {
	// typeof match == "string"
	return "<= " + offset + " characters|";
}

RE2("б").replace("абв", strReplacer);
// "а<= 1 characters|в"

function bufReplacer(match, offset, input) {
	// match is a Buffer
	return "<= " + offset + " bytes|";
}
bufReplacer.useBuffers = true;

RE2("б").replace("абв", bufReplacer);
// "а<= 2 bytes|в"
```

This works for both string and binary input. Binary input produces `Buffer` output; string input produces string output.

### `offsets()`

To find where the matches are without copying their text, call `re2.offsets(input[, options])`.
On a large text with many matches, it is several times faster than a loop over `exec()`.

```js
const page = Buffer.from('<a href="/x">one</a> <a href="/y">two</a>');
const re = new RE2('href="(?<url>[^"]*)"', 'g');

const groups = 1, step = 2 * (1 + groups);
const url = 2 * re.groupNames.indexOf('url');
const offsets = re.offsets(page, {groups});

for (let i = 0; i < offsets.length; i += step) {
  const start = offsets[i + url], end = offsets[i + url + 1];
  if (start >= 0) console.log(page.toString('utf8', start, end));
}
// /x
// /y
```

The result is an `Int32Array` of start and end pairs: the pair of a match, then the pairs of its groups,
then the next match. The end is exclusive, as in `slice()`. A group that didn't take part in the match is `-1, -1`.
If nothing matches, the array is empty.

* Offsets are in characters for a string, and in bytes for [UTF-8 bytes](#utf-8-bytes).
* With the `g` flag, the result has every match from `lastIndex` on. Otherwise, it has the first match only.
* `options.groups` is how many groups to report. The default is 0, the match alone, which is also the fastest.
  Each match takes `2 * (1 + groups)` numbers, even if the pattern has fewer groups.
* `options.limit` is the largest number of matches to return with the `g` flag. By default, there is no limit.

To process a very large text in parts, set `limit` and repeat the call until it finds nothing:

```js
for (let part; (part = re.offsets(page, {limit: 10000})).length; ) {
  // process the part
}
```

With `limit`, `lastIndex` works as in `exec()`: each call continues after the last match, and a call that finds nothing
sets it to 0. To stop early and search again from the start, set `lastIndex` to 0. Without `limit`, it is always 0 afterward.

`re2.groupNames` is an array of group names by group number. The item at index 0 stands for the whole match.
That item and the items of unnamed groups are empty strings.

### `RE2.Set`

Use `RE2.Set` when the same string must be tested against many patterns. It builds a single automaton and frequently beats running individual regular expressions one by one.

While `test()` can be simulated by combining patterns with `|`, `match()` returns which patterns matched &mdash; something a single regular expression cannot do.

* `new RE2.Set(patterns[, flagsOrOptions][, options])`
  * `patterns` is any iterable of strings, binary objects (`Buffer`, `TypedArray`, `DataView`, `ArrayBuffer`, `SharedArrayBuffer`), `RegExp`, or `RE2` instances; flags (if provided) apply to the whole set.
  * `flagsOrOptions` can be a string or binary object with standard flags (`i`, `m`, `s`, `u`, `g`, `y`, `d`).
  * `options.anchor` can be `'unanchored'` (default), `'start'`, or `'both'`.
  * `options.maxMem` is the DFA memory budget in bytes (positive integer). Default is 8 MiB &mdash; raise it to compile sets that would otherwise fail with `"RE2.Set could not be compiled."`.
* `set.test(str)` returns `true` if any pattern matches and `false` otherwise.
* `set.match(str)` returns an array of indexes of matching patterns.
  * This is an array of integer indices of patterns that matched sorted in ascending order.
  * If no patterns matched, an empty array is returned.
* Read-only properties:
  * `set.size` (number of patterns), `set.flags` (`RegExp` flags as a string), `set.anchor` (anchor mode as a string)
  * `set.source` (all patterns joined with `|` as a string), `set.sources` (individual pattern sources as an array of strings)
  * `set.maxMem` (number) &mdash; effective DFA memory budget in bytes

It is based on [RE2::Set](https://github.com/google/re2/blob/main/re2/set.h).

Example:

```js
const routes = new RE2.Set([
  '^/users/\\d+$',
  '^/posts/\\d+$'
], 'i', {anchor: 'start'});

routes.test('/users/7');     // true
routes.match('/posts/42');   // [1]
routes.sources;              // ['^/users/\\d+$', '^/posts/\\d+$']
routes.toString();           // '/^/users/\\d+$|^/posts/\\d+$/iu'
```

To run the bundled benchmark (make sure node-re2 is built first):

```bash
npx nano-bench bench/set-match.mjs
```

### Other features

* [`new RE2(pattern, flags, {maxMem})`](https://github.com/uhop/node-re2/wiki/Good-practices#raise-maxmem-for-a-counted-repeat-of-a-large-class) &mdash; raise the memory budget of a pattern that repeats a large Unicode class many times, such as `\p{L}{2,100}`.
* [Length helpers and `internalSource`](https://github.com/uhop/node-re2/wiki/Helpers) &mdash; convert between UTF-8 and UTF-16 sizes, and inspect the RE2-translated pattern.
* [`RE2.unicodeWarningLevel`](https://github.com/uhop/node-re2/wiki/Unicode-support#unicode-warning-level) &mdash; decide what happens when a non-Unicode regular expression is created.

## How to install

```bash
npm install re2
```

The project works with other package managers but is not tested with them.
See the wiki for notes on [yarn](https://github.com/uhop/node-re2/wiki/Using-with-yarn) and [pnpm](https://github.com/uhop/node-re2/wiki/Using-with-pnpm).

### Supported Node.js versions

`re2` supports every non-EOL Node.js release &mdash; current and active LTS lines. As a native (`nan`) addon it runs on Node.js only, not Bun or Deno. The authoritative supported range is the `engines` field in `package.json`; it also pins the minimum patch releases the build toolchain ([`node-gyp`](https://github.com/nodejs/node-gyp) 13) requires. Check `engines` for the exact floor rather than a version repeated here.

### Install scripts (npm 12+)

`re2` downloads or builds its native binary in an `install` script. Starting with npm 12
(July 2026), npm skips the install scripts of a dependency unless the `allowScripts` field of
your project's `package.json` lists it. Without that entry, `npm install re2` succeeds with a
warning but installs no binary, and loading `re2` fails with
`Cannot find module './build/Release/re2.node'`. npm 11.16 and later 11.x versions run the
scripts and print a warning.

Allow `re2` before installing:

```bash
npm pkg set allowScripts.re2=true --json
npm install re2
```

If `re2` is already installed without its binary, approve the script and run it. Another
`npm install` doesn't run a skipped script, so `npm rebuild` is required:

```bash
npm approve-scripts re2
npm rebuild re2
```

`npm approve-scripts` pins the approval to the installed version. After an update, npm skips the
script again, and `re2` doesn't load until you repeat both commands. To allow all versions, pass
`--no-allow-scripts-pin`, or use the `allowScripts.re2=true` entry from the first example.

If your project turns on npm's `strict-allow-scripts` setting, `npm install re2` without an
approval fails with `ESTRICTALLOWSCRIPTS` and installs nothing. Allow `re2` first.

No other package in the `re2` dependency tree runs install scripts. For more information, see
[NPM 12 and install scripts](https://github.com/uhop/install-artifact-from-github/wiki/NPM-12-and-install-scripts)
and GitHub's official [announcement of the npm v12 breaking changes](https://github.blog/changelog/2026-06-09-upcoming-breaking-changes-for-npm-v12/).

### Precompiled artifacts

The [install script](https://github.com/uhop/install-artifact-from-github/blob/master/bin/install-from-cache.js) attempts to download a prebuilt artifact from GitHub Releases. A download from GitHub is [verified](https://github.com/uhop/install-artifact-from-github/wiki/Verifying-artifacts) against the SHA-256 hashes pinned in this package's `artifactHashes` field before it is used &mdash; a binary that is not byte-for-byte the one published is rejected. Override the download location with the `RE2_DOWNLOAD_MIRROR` environment variable (a mirror serves your own builds and is not hash-checked). To skip the download entirely and always build from source, set `RE2_DOWNLOAD_FORCE_BUILD` to a non-empty value.

If the download fails or is rejected, the script builds RE2 locally using [node-gyp](https://github.com/nodejs/node-gyp).

Install `re2` from npm. Installing from git (for example, `npm install uhop/node-re2#X.Y.Z`) fails, because npm downloads the repository without the submodules that hold the RE2 and Abseil sources.

## How to use

It is used just like `RegExp`.

```js
const RE2 = require('re2');

// with default flags
let re = new RE2('a(b*)');
let result = re.exec('abbc');
console.log(result[0]); // 'abb'
console.log(result[1]); // 'bb'

result = re.exec('aBbC');
console.log(result[0]); // 'a'
console.log(result[1]); // ''

// with explicit flags
re = new RE2('a(b*)', 'i');
result = re.exec('aBbC');
console.log(result[0]); // 'aBb'
console.log(result[1]); // 'Bb'

// from regular expression object
const regexp = new RegExp('a(b*)', 'i');
re = new RE2(regexp);
result = re.exec('aBbC');
console.log(result[0]); // 'aBb'
console.log(result[1]); // 'Bb'

// from regular expression literal
re = new RE2(/a(b*)/i);
result = re.exec('aBbC');
console.log(result[0]); // 'aBb'
console.log(result[1]); // 'Bb'

// from another RE2 object
const rex = new RE2(re);
result = rex.exec('aBbC');
console.log(result[0]); // 'aBb'
console.log(result[1]); // 'Bb'

// shortcut
result = new RE2('ab*').exec('abba');

// factory
result = RE2('ab*').exec('abba');
```

## Limitations (things RE2 does not support)

`RE2` avoids any regular expression features that require worst-case exponential time to evaluate.
The most notable missing features are backreferences and lookahead assertions.
If your application uses them, you should continue to use `RegExp` &mdash;
but since they are fundamentally vulnerable to
[ReDoS](https://www.owasp.org/index.php/Regular_expression_Denial_of_Service_-_ReDoS),
consider replacing them.

`RE2` throws `SyntaxError` for unsupported features.
Wrap `RE2` declarations in a try-catch to fall back to `RegExp`:

```js
let re = /(a)+(b)*/;
try {
  re = new RE2(re);
  // use RE2 as a drop-in replacement
} catch (e) {
  // use the original RegExp
}
const result = re.exec(sample);
```

`RE2` may also behave differently from the built-in engine in corner cases.

### Backreferences

`RE2` does not support backreferences &mdash; numbered references to previously
matched groups (`\1`, `\2`, etc.). Example:

```js
/(cat|dog)\1/.test("catcat"); // true
/(cat|dog)\1/.test("dogdog"); // true
/(cat|dog)\1/.test("catdog"); // false
/(cat|dog)\1/.test("dogcat"); // false
```

### Lookahead assertions

`RE2` does not support lookahead assertions, which make a match depend on subsequent contents.

```js
/abc(?=def)/; // match abc only if it is followed by def
/abc(?!def)/; // match abc only if it is not followed by def
```

### Mismatched behavior

`RE2` and the built-in engine may disagree in edge cases. Verify your regular expressions before switching. They should work in the vast majority of cases. For limits and differences you rarely meet, see [Edge cases](https://github.com/uhop/node-re2/wiki/Edge-cases).

Text with Windows line endings (`\r\n`) gives different results: with the `m` flag, `^` and `$` treat only `\n` as a line break, and `.` matches `\r`. For details, see [Differences that come from RE2 syntax](https://github.com/uhop/node-re2/wiki/Edge-cases#differences-that-come-from-re2-syntax).

Example:

```js
const RE2 = require('re2');

const pattern = '(?:(a)|(b)|(c))+';

const built_in = new RegExp(pattern);
const re2 = new RE2(pattern);

const input = 'abc';

const bi_res = built_in.exec(input);
const re2_res = re2.exec(input);

console.log('bi_res: ' + bi_res);    // prints: bi_res: abc,,,c
console.log('re2_res : ' + re2_res); // prints: re2_res : abc,a,b,c
```

### Unicode

`RE2` always works in Unicode mode. `\p{...}` and `\P{...}` accept the same property escapes as the built-in `RegExp` with the `u` flag, except *Properties of Strings*. For details, see [Unicode support](https://github.com/uhop/node-re2/wiki/Unicode-support).

## Release history

- 1.28.0 *New: `matchAll()` for strings and UTF-8 bytes, `offsets()` to get the positions of matches without copying text, `groupNames`, and the `maxMem` option. Faster matching on new strings, such as user input, and faster `matchAll()`. Security fix (GHSA-qr2q-7ffc-3v7c): a search with `\B` takes linear time on non-ASCII text, where a rare kind of pattern took quadratic time since 1.27.1. Dropped `RE2.Set` objects, and objects with a large Unicode class, are collected sooner. Fixes for `lastIndex`, pattern escapes, and the `m` flag of a copy. Thx, [guimard](https://github.com/guimard) and [Claniel](https://github.com/Claniel).*
- 1.27.3 *Security fix (GHSA-q869-jw9f-fxrg): `replace()` no longer reads freed memory when its replacer function uses the same `RE2` object on another string. Dropped `RE2` objects are collected sooner, so programs that create many of them use less memory (#294). Detaching or resizing a binary input during a call no longer crashes the process. Updated RE2. Thx, [Rui Wang](https://github.com/rui-wang-8), [Aditay Kumar (Aditya Sunny)](https://github.com/adityasunny06help-coder), [ConnorDev1337](https://github.com/ConnorDev1337), [野口 晋義 (Kuniyoshi Noguchi)](https://github.com/KuniNogu), 島峰 泰平 (Taihei Shimamine), and [Mitchy25](https://github.com/Mitchy25).*
- 1.27.2 *Security fix (GHSA-8c7q-3287-wq7p): `replace()` with a function replacer runs in linear time on non-ASCII text, where it took quadratic time. `match()` with the `d` and `y` flags reports `indices` from the start of the input. Embedders recover the memory of freed Node.js environments (#292). Thx, [AmirWilayah](https://github.com/AmirWilayah) (ADGepuk Research) and [YT](https://github.com/magurotuna).*
- 1.27.1 *Two DoS security fixes: `split()` on a zero-width match no longer takes quadratic time (GHSA-7gf8-v4c4-pph7), and an amplifying `replace()` template throws a `RangeError` before allocating its result (GHSA-x77q-8rq8-rq6v). `\B` no longer matches inside a multi-byte character. Thx, [AmirWilayah](https://github.com/AmirWilayah) (ADGepuk Research).*
- 1.27.0 *Binary input beyond `Buffer`: typed arrays, `DataView`, `ArrayBuffer`, and `SharedArrayBuffer` (#233). Passing a non-`RE2` native object to the constructor throws a `TypeError` instead of crashing (thx, [theosotr](https://github.com/theosotr)).*
- 1.26.1 *Security fix (GHSA-j4r3-hg7j-8chg): a `Buffer` subject, pattern, or replacement ending in a truncated multi-byte UTF-8 character no longer reads past the end of the buffer &mdash; for `replace()` and `split()` those stray bytes were copied into the returned `Buffer`. Buffer input only; strings were never affected. Thx, [Ovo](https://github.com/OvOhao).*
- 1.26.0 *Verified prebuilt downloads. Thx, [ataberk-xyz](https://github.com/ataberk-xyz).*
- 1.25.2 *Two DoS security fixes: a global `match()` with an empty-matchable pattern (`a*`, `(?:)`, &hellip;) no longer loops forever exhausting memory (GHSA-6hxr-mr5r-9836), and an out-of-range `lastIndex` on a non-ASCII subject no longer reads past the buffer and crashes (GHSA-ff84-5f28-78qj). Both now match the built-in engine. Thx, [ataberk-xyz](https://github.com/ataberk-xyz).*
- 1.25.1 *Security fix (GHSA-8hcv-x26h-mcgp): a global `replace()` using an output-amplifying template (`$'` or `` $` ``) on very large input could exceed V8's maximum string length and abort the whole process. It now throws a catchable `RangeError`, matching the built-in engine. Thx, [ataberk-xyz](https://github.com/ataberk-xyz).*
- 1.25.0 *Full Unicode 17.0.0 property classes (Fixes #226). New `maxMem` option for `RE2.Set`. Faster matching on pure-ASCII inputs. Narrowed Node support &mdash; drops Node 25.x and older patch releases.*
- 1.24.1 *Support for Node 22, 24, 26 + precompiled binaries.*
- 1.24.0 *Fixed multi-threaded crash in worker threads (#235). Added named import: `import {RE2} from 're2'`. Added CJS test. Updated docs and dependencies.*
- 1.23.3 *Updated Abseil and dev dependencies.*
- 1.23.2 *Updated dev dependencies.*
- 1.23.1 *Updated Abseil and dev dependencies.*
- 1.23.0 *Updated all dependencies, upgraded tooling. New feature: `RE2.Set` (thx, [Wes](https://github.com/wrmedford)).*
- 1.22.3 *Technical release: upgraded QEMU emulations to native ARM runners to speed up the build process.*
- 1.22.2 *Updated all dependencies and the list of pre-compiled targets: Node 20, 22, 24, 25 (thx, [Jiayu Liu](https://github.com/jimexist)).*
- 1.22.1 *Added support for translation of scripts as Unicode classes.*
- 1.22.0 *Added support for translation of Unicode classes (thx, [John Livingston](https://github.com/JohnXLivingston)). Added [attestations](https://github.com/uhop/node-re2/attestations).*
- 1.21.5 *Updated all dependencies and the list of pre-compiled targets. Fixed minor bugs. C++ style fix (thx, [Benjamin Brienen](https://github.com/BenjaminBrienen)). Added Windows 11 ARM build runner (thx, [Kagami Sascha Rosylight](https://github.com/saschanaz)).*
- 1.21.4 *Fixed a regression reported by [caroline-matsec](https://github.com/caroline-matsec), thx! Added pre-compilation targets for Alpine Linux on ARM. Updated deps.*
- 1.21.3 *Fixed an empty string regression reported by [Rhys Arkins](https://github.com/rarkins), thx! Updated deps.*
- 1.21.2 *Fixed another memory regression reported by [matthewvalentine](https://github.com/matthewvalentine), thx! Updated deps. Added more tests and benchmarks.*
- 1.21.1 *Fixed a memory regression reported by [matthewvalentine](https://github.com/matthewvalentine), thx! Updated deps.*
- 1.21.0 *Fixed the performance problem reported by [matthewvalentine](https://github.com/matthewvalentine) (thx!). The change improves performance for multiple use cases.*
- 1.20.12 *Updated deps. Maintenance chores. Fixes for buffer-related bugs: `exec()` index (reported by [matthewvalentine](https://github.com/matthewvalentine), thx) and `match()` index.*
- 1.20.11 *Updated deps. Added support for Node 22 (thx, [Elton Leong](https://github.com/eltonkl)).*
- 1.20.10 *Updated deps. Removed files the pack used for development (thx, [Haruaki OTAKE](https://github.com/aaharu)). Added arm64 Linux prebilds (thx, [Christopher M](https://github.com/cmanou)). Fixed non-`npm` `corepack` problem (thx, [Steven](https://github.com/styfle)).*
- 1.20.9 *Updated deps. Added more `absail-cpp` files that manifested itself on NixOS. Thx, [Laura Hausmann](https://github.com/zotanmew).*
- 1.20.8 *Updated deps: `install-artifact-from-github`. A default HTTPS agent is used for fetching precompiled artifacts avoiding unnecessary long wait times.*
- 1.20.7 *Added more `absail-cpp` files that manifested itself on ARM Alpine. Thx, [Laura Hausmann](https://github.com/zotanmew).*
- 1.20.6 *Updated deps, notably `node-gyp`.*
- 1.20.5 *Updated deps, added Node 21 and retired Node 16 as pre-compilation targets.*
- 1.20.4 *Updated deps. Fix: the 2nd argument of the constructor overrides flags. Thx, [gost-serb](https://github.com/gost-serb).*
- 1.20.3 *Fix: subsequent numbers are incorporated into group if they would form a legal group reference. Thx, [Oleksii Vasyliev](https://github.com/le0pard).*
- 1.20.2 *Fix: added a missing C++ file, which caused a bug on Alpine Linux. Thx, [rbitanga-manticore](https://github.com/rbitanga-manticore).*
- 1.20.1 *Fix: files included in the npm package to build the C++ code.*
- 1.20.0 *Updated RE2. New version uses `abseil-cpp` and required the adaptation work. Thx, [Stefano Rivera](https://github.com/stefanor).*

The rest can be consulted in the project's wiki [Release history](https://github.com/uhop/node-re2/wiki/Release-history).

## License

BSD-3-Clause
