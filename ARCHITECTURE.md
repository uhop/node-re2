# Architecture

`node-re2` provides Node.js bindings for Google's [RE2](https://github.com/google/re2) regular expression engine. It is a C++ native addon built with `node-gyp` and Node-API (`node-addon-api`). The `RE2` object is a drop-in replacement for `RegExp` with guaranteed linear-time matching (no ReDoS).

## Project layout

```
package.json              # Package config; "tape6" section configures test discovery
binding.gyp               # node-gyp build configuration for the C++ addon
re2.js                    # Main entry point: loads native addon, sets up Symbol aliases
re2.d.ts                  # TypeScript declarations for the public API
tsconfig.json             # TypeScript config (noEmit, strict, types: ["node"])
lib/                      # C++ source code (native addon)
├── addon.cc              # Node.js addon initialization, method registration
├── wrapped_re2.h         # WrappedRE2 class definition (core C++ wrapper)
├── wrapped_re2_set.h     # WrappedRE2Set class definition (RE2.Set wrapper)
├── addon_data.h          # Per-environment data struct for thread-safe addon state
├── new.cc                # Constructor: parse pattern/flags, create RE2 instance
├── exec.cc               # RE2.prototype.exec() implementation
├── test.cc               # RE2.prototype.test() implementation
├── match.cc              # RE2.prototype.match() implementation
├── replace.cc            # RE2.prototype.replace() implementation
├── search.cc             # RE2.prototype.search() implementation
├── split.cc              # RE2.prototype.split() implementation
├── to_string.cc          # RE2.prototype.toString() implementation
├── accessors.cc          # Property accessors (source, flags, lastIndex, etc.)
├── pattern.cc            # Pattern translation (RegExp → RE2 syntax, Unicode classes)
├── pattern.h             # Pattern translation declarations
├── set.cc                # RE2.Set implementation (multi-pattern matching)
├── util.cc               # Shared utilities (UTF-8/UTF-16 conversion, buffer helpers)
└── util.h                # Utility declarations
scripts/
└── verify-build.js       # Quick smoke test for the built addon
tests/                    # Test files (test-*.mjs using tape-six)
└── multi-env/            # Embedder harness and its test (npm run test:multi-env)
ts-tests/                 # TypeScript type-checking tests
└── test-types.ts         # Verifies type declarations compile correctly
bench/                    # Benchmarks
vendor/                   # Vendored C++ dependencies (git submodules) — DO NOT MODIFY
├── re2/                  # Google RE2 library source
└── abseil-cpp/           # Abseil C++ library (RE2 dependency)
.github/                  # CI workflows, Dependabot config, actions
```

## Core concepts

### How the addon works

1. `re2.js` is the entry point. It loads the compiled C++ addon from `build/Release/re2.node`.
2. The addon exposes an `RE2` constructor that wraps `re2::RE2` from Google's RE2 library.
3. `re2.js` adds `Symbol.match`, `Symbol.search`, `Symbol.replace`, `Symbol.split`, and `Symbol.matchAll` to the prototype so `RE2` instances work with ES6 string methods.
4. The `RE2` constructor can be called with or without `new` (factory mode).

### Node-API constraints

The addon uses only Node-API (`node-addon-api`, C++ exceptions), so one binary per platform serves every supported Node.js version. Three places work around what Node-API does not offer:

- **Wrapped objects** (`util.h`). A JS object wraps a `Holder`, and a per-thread `Registry` lists the live holders. A method uses an unwrapped pointer only if the registry lists it, so a wrong receiver throws instead of being read as an `RE2`. Node-API runs finalizers from the event loop, so the registry also sweeps: it frees the native part of an object as soon as GC collects it, and a synchronous loop that creates `RE2` objects does not keep them all.
- **String cache** (`addon.cc`). A string argument is copied to UTF-8 into a buffer the `RE2` object owns. Node-API has no weak reference to a string, so a kept copy pins its string, and the policy bounds that: a copy under 1 KB is never kept (a new copy is cheaper than checking a kept one), a copy up to 256 KB is always kept, and a larger one is kept only while a `lastIndex`-driven loop is in progress (`global` or `sticky`, `lastIndex > 0`), which keeps an `exec()` loop linear.
- **Accessors** live on the prototype, as in `RegExp`, and answer with a default for a receiver that is not an `RE2`.

### C++ addon structure

Each RegExp method has its own `.cc` file for maintainability:

| File            | Purpose                                                          |
| --------------- | ---------------------------------------------------------------- |
| `addon.cc`      | Node.js module initialization, registers all methods/accessors   |
| `addon_data.h`  | Per-environment data struct (`AddonData`) for thread-safe addon state |
| `wrapped_re2.h` | `WrappedRE2` class: holds `re2::RE2*`, flags, lastIndex, source; `findMatch()` wraps every search so a `\B` match cannot land inside a character |
| `new.cc`        | Constructor: parses pattern + flags, translates syntax, creates RE2 instance |
| `exec.cc`       | `exec()` — find match with capture groups                       |
| `test.cc`       | `test()` — boolean match check                                  |
| `match.cc`      | `match()` — String.prototype.match equivalent                   |
| `replace.cc`    | `replace()` — substitution with string or function replacer     |
| `search.cc`     | `search()` — find index of first match                          |
| `split.cc`      | `split()` — split string by pattern                             |
| `to_string.cc`  | `toString()` — `/pattern/flags` representation                  |
| `accessors.cc`  | Property getters: `source`, `flags`, `lastIndex`, `global`, `ignoreCase`, `multiline`, `dotAll`, `unicode`, `sticky`, `hasIndices`, `internalSource` |
| `pattern.cc`    | Translates JS RegExp syntax to RE2 syntax, maps Unicode property names |
| `set.cc`        | `RE2.Set` — multi-pattern matching via `re2::RE2::Set`          |
| `util.cc`       | UTF-8 ↔ UTF-16 conversion, buffer/string helpers                |

### Pattern translation (pattern.cc)

JavaScript RegExp features are translated to RE2 equivalents:

- Named groups: `(?<name>...)` syntax is preserved (RE2 supports it natively).
- Unicode classes follow [MDN's Unicode character class escape reference](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Regular_expressions/Unicode_character_class_escape) — the same set the JS `RegExp` accepts with the `u` flag, minus `v`-flag Properties of Strings.
- General_Category long names like `\p{Letter}` are mapped to RE2 short names `\p{L}`. `gc=` and `General_Category=` prefixes are stripped and resolved the same way.
- Script names like `\p{Script=Latin}` are mapped to `\p{Latin}` and handled by RE2 natively. Both `Script=`/`sc=` prefixes and ISO 15924 codes (`Latn`, `Cyrl`) are accepted.
- Binary properties (~52: Emoji, Alphabetic, ASCII, ID_Start, White_Space, Math, …) and Script_Extensions (`\p{scx=Hani}`, expanded since RE2 has no native `scx=`) are expanded to explicit codepoint ranges from `lib/unicode_properties.h` (auto-generated by `scripts/gen-unicode-properties.mjs` from `@unicode/unicode-17.0.0`).
- Backreferences and lookahead assertions are **not supported** — RE2 throws `SyntaxError`.

### Buffer support

All methods accept strings and binary objects (`Buffer`, any `TypedArray`, `DataView`, `ArrayBuffer`, `SharedArrayBuffer`):

- Binary inputs are assumed UTF-8 encoded; views are read at their byte offset and length.
- Binary inputs produce Buffer outputs (in composite result objects too).
- Offsets and lengths are in bytes (not characters) for binary input.
- The `useBuffers` property on replacer functions controls offset reporting in `replace()`.
- `getBinaryData()` in `lib/wrapped_re2.h` is the single classifier/extractor every input site uses.

### RE2.Set (set.cc)

Multi-pattern matching using `re2::RE2::Set`:

- `new RE2.Set(patterns, flags?, options?)` — compile multiple patterns into a single automaton.
- `options.anchor` — `'unanchored'` (default), `'start'`, `'both'`.
- `options.maxMem` — DFA memory budget in bytes (positive integer; default 8 MiB).
- `set.test(str)` — returns `true` if any pattern matches.
- `set.match(str)` — returns array of indices of matching patterns.
- Properties: `size`, `source`, `sources`, `flags`, `anchor`, `maxMem`.

### Build system

- `binding.gyp` defines the node-gyp build: compiles all `.cc` files in `lib/` plus vendored RE2 and Abseil sources.
- Platform-specific compiler flags are set for GCC, Clang, and MSVC.
- The `install` npm script first tries to download a prebuilt `re2.node` from GitHub Releases via `install-artifact-from-github`, falling back to a local `node-gyp rebuild`. GitHub downloads are verified against SHA-256 hashes in `package.json#artifactHashes`, stamped at publish time by `hash-github-cache` (the `prepublishOnly` hook).
- Prebuilt artifacts cover: Linux (x64, arm64, Alpine/musl), macOS (x64, arm64), Windows (x64, arm64).

## Module dependency graph

```
re2.js ──→ build/Release/re2.node (compiled C++ addon)
                │
                ├── lib/addon.cc (init)
                │     ├── lib/new.cc ──→ lib/pattern.cc
                │     ├── lib/exec.cc
                │     ├── lib/test.cc
                │     ├── lib/match.cc
                │     ├── lib/replace.cc
                │     ├── lib/search.cc
                │     ├── lib/split.cc
                │     ├── lib/to_string.cc
                │     ├── lib/accessors.cc
                │     └── lib/set.cc
                │
                ├── lib/wrapped_re2.h (shared class definition)
                ├── lib/wrapped_re2_set.h (RE2.Set class)
                ├── lib/util.cc / lib/util.h (shared utilities)
                │
                └── vendor/ (re2 + abseil-cpp)
```

## Testing

- **Framework**: tape-six (`tape6`)
- **Run all**: `npm test` (worker threads via `tape6 --flags FO`)
- **Run sequential**: `npm run test:seq`
- **Run multi-process**: `npm run test:proc`
- **Run multi-environment**: `npm run test:multi-env` (embedder harness, Node.js 26.11+; outside `npm test`, run by `tests.yml` only)
- **Run single file**: `node tests/test-<name>.mjs`
- **TypeScript check**: `npm run ts-check`
- **Lint**: `npm run lint` (Prettier check)
- **Lint fix**: `npm run lint:fix` (Prettier write)
- **Verify build**: `npm run verify-build` (quick smoke test)

## Import paths

```js
// CommonJS (source, scripts)
const RE2 = require('re2');

// ESM (tests)
import {RE2} from '../re2.js';
```
