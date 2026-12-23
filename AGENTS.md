# AGENTS.md — node-re2

> `node-re2` provides Node.js bindings for [RE2](https://github.com/google/re2): a fast, safe alternative to backtracking regular expression engines. The npm package name is `re2`. It is a C++ native addon built with `node-gyp` and `nan`.

For project structure, module dependencies, and the architecture overview see [ARCHITECTURE.md](./ARCHITECTURE.md).
For detailed usage docs see the [README](./README.md) and the [wiki](https://github.com/uhop/node-re2/wiki).

## Setup

This project uses git submodules for vendored dependencies (RE2 and Abseil):

```bash
git clone --recursive https://github.com/uhop/node-re2.git
cd node-re2
npm install
```

If the native addon fails to download a prebuilt artifact, it builds locally via `node-gyp`.

**Supported Node.js versions:** every non-EOL release (active LTS + current); the `engines` field is the source of truth for the exact floor and also pins the minimum patches `node-gyp` 13 requires. Native (`nan`) addon — Node.js only, no Bun/Deno.

## Commands

- **Install:** `npm install` (downloads prebuilt artifact or builds from source)
- **Build (release):** `npm run rebuild` (or `node-gyp -j max rebuild`)
- **Build (debug):** `npm run rebuild:dev` (or `node-gyp -j max rebuild --debug`)
- **Test:** `npm test` (runs `tape6 --flags FO`, worker threads)
- **Test (sequential):** `npm run test:seq`
- **Test (multi-process):** `npm run test:proc`
- **Test (multi-environment):** `npm run test:multi-env` (builds an embedder harness, needs Node.js 26.11+; outside `npm test`, so CI runs it in `tests.yml` only, never in `build.yml`)
- **Test (single file):** `node tests/test-<name>.mjs`
- **TypeScript check:** `npm run ts-check`
- **Lint:** `npm run lint` (Prettier check)
- **Lint fix:** `npm run lint:fix` (Prettier write)
- **Verify build:** `npm run verify-build`

## Project structure

```
node-re2/
├── package.json          # Package config; "tape6" section configures test discovery
├── binding.gyp           # node-gyp build configuration for the C++ addon
├── re2.js                # Main entry point: loads native addon, sets up Symbol aliases
├── re2.d.ts              # TypeScript declarations for the public API
├── tsconfig.json         # TypeScript config (noEmit, strict, types: ["node"])
├── lib/                  # C++ source code (native addon)
│   ├── addon.cc          # Node.js addon initialization, method registration
│   ├── wrapped_re2.h     # WrappedRE2 class definition (core C++ wrapper)
│   ├── wrapped_re2_set.h # WrappedRE2Set class definition (RE2.Set wrapper)
│   ├── isolate_data.h    # Per-isolate data struct for thread-safe addon state
│   ├── external_memory.h # Reports native memory to V8, by the longest text scanned
│   ├── new.cc            # Constructor: parse pattern/flags, create RE2 instance
│   ├── exec.cc           # RE2.prototype.exec() implementation
│   ├── test.cc           # RE2.prototype.test() implementation
│   ├── match.cc          # RE2.prototype.match() implementation
│   ├── offsets.cc        # RE2.prototype.offsets() implementation
│   ├── replace.cc        # RE2.prototype.replace() implementation
│   ├── search.cc         # RE2.prototype.search() implementation
│   ├── split.cc          # RE2.prototype.split() implementation
│   ├── to_string.cc      # RE2.prototype.toString() implementation
│   ├── accessors.cc      # Property accessors (source, flags, lastIndex, etc.)
│   ├── pattern.cc        # Pattern translation (RegExp → RE2 syntax, Unicode classes)
│   ├── set.cc            # RE2.Set implementation (multi-pattern matching)
│   ├── util.cc           # Shared utilities (UTF-8/UTF-16 conversion, buffer helpers)
│   ├── util.h            # Utility declarations
│   └── pattern.h         # Pattern translation declarations
├── scripts/
│   └── verify-build.js   # Quick smoke test for the built addon
├── tests/                # Test files (test-*.mjs using tape-six)
│   └── multi-env/        # Embedder harness and its test (npm run test:multi-env)
├── ts-tests/             # TypeScript type-checking tests
│   └── test-types.ts     # Verifies type declarations compile correctly
├── bench/                # Benchmarks
├── vendor/               # Vendored C++ dependencies (git submodules)
│   ├── re2/              # Google RE2 library source
│   └── abseil-cpp/       # Abseil C++ library (RE2 dependency)
└── .github/              # CI workflows, Dependabot config, actions
```

## Code style

- **CommonJS** throughout (`"type": "commonjs"` in package.json).
- **No transpilation** — JavaScript code runs directly.
- **C++ code** uses tabs for indentation, 4-wide. JavaScript uses 2-space indentation.
- **Prettier** for JS/TS formatting (see `.prettierrc`): 80 char width, single quotes, no bracket spacing, no trailing commas, arrow parens "avoid".
- **nan** (Native Abstractions for Node.js) for the C++ addon API.
- Semicolons are enforced by Prettier (default `semi: true`).
- Imports use `require()` syntax in source, `import` in tests (`.mjs`).

## Critical rules

- **Do not modify vendored code.** Never edit files under `vendor/`. They are git submodules.
- **Do not modify or delete test expectations** without understanding why they changed.
- **No narrating comments.** Comments are short *why*-markers only — a non-trivial decision or constraint, an algorithm reference, or required JSDoc. Never restate *what* the code does.
- **Keep `re2.js` and `re2.d.ts` in sync.** All public API exposed from `re2.js` must be typed in `re2.d.ts`.
- **The addon must build on all supported platforms:** Linux (x64, arm64, Alpine), macOS (x64, arm64), Windows (x64, arm64).
- **RE2 is always Unicode-mode.** The `u` flag is always added implicitly.
- **Threat model: untrusted text, developer-written patterns.** node-re2 promises linear-time matching of untrusted text against patterns the developer writes; untrusted patterns are out of scope, since compiling one can exhaust memory. A security report that needs an attacker-supplied pattern is out of scope.
- **Binary input is a first-class feature.** All methods that accept strings must also accept binary objects — `Buffer`, any `TypedArray`, `DataView`, `ArrayBuffer`, `SharedArrayBuffer` — read as UTF-8 bytes, returning Buffers for binary input.

## Architecture

- `re2.js` is the main entry point. It loads the native C++ addon from `build/Release/re2.node` and sets up `Symbol.match`, `Symbol.search`, `Symbol.replace`, `Symbol.split`, `Symbol.matchAll`, and `matchAll()` on the prototype.
- The C++ addon (`lib/*.cc`) wraps Google's RE2 library via nan. Each RegExp method has its own `.cc` file.
- `lib/new.cc` handles construction: parsing patterns, translating RegExp syntax to RE2 syntax (via `lib/pattern.cc`), and creating the underlying `re2::RE2` instance.
- `lib/pattern.cc` translates JavaScript RegExp features to RE2 equivalents. General_Category and Script are mapped to RE2-native names (`\p{Letter}` → `\p{L}`, `\p{Script=Latin}` → `\p{Latin}`); binary properties (Emoji, Alphabetic, ASCII, ID_Start, …) and Script_Extensions are expanded inline to codepoint-range character classes using tables in `lib/unicode_properties.h`. The full accepted set matches [MDN's Unicode character class escape reference](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Regular_expressions/Unicode_character_class_escape) (excluding `v`-flag Properties of Strings). Tables are auto-generated from `@unicode/unicode-17.0.0` via `node scripts/gen-unicode-properties.mjs`.
- `lib/set.cc` implements `RE2.Set` for multi-pattern matching using `re2::RE2::Set`.
- `lib/util.cc` provides UTF-8 ↔ UTF-16 conversion helpers and buffer utilities.
- Prebuilt native artifacts are hosted on GitHub Releases and downloaded at install time via `install-artifact-from-github`.

## Writing tests

```js
import test from 'tape-six';
import {RE2} from '../re2.js';

test('example', t => {
  const re = new RE2('a(b*)', 'i');
  const result = re.exec('aBbC');
  t.ok(result);
  t.equal(result[0], 'aBb');
  t.equal(result[1], 'Bb');
});
```

- Test files use `tape-six`: `.mjs` for runtime tests, `.ts` for TypeScript typing tests.
- Test file naming convention: `test-*.mjs` in `tests/`, `test-*.ts` in `ts-tests/`.
- Tests are configured in `package.json` under the `"tape6"` section.
- Test files should be directly executable: `node tests/test-foo.mjs`.
- `tests/test-regexp-parity.mjs` compares `RE2` with `RegExp` on generated patterns and texts. `npm test` repeats the same cases. To search new random ones, set their number: `RE2_PARITY_RUNS=400000 node tests/test-regexp-parity.mjs`. CI does that in `tests.yml` only, never in `build.yml`. A failure prints the seed and the path that replay it.

## Key conventions

- The library is a drop-in replacement for `RegExp` — the `RE2` object emulates the standard `RegExp` API.
- `RE2.Set` provides multi-pattern matching: `new RE2.Set(patterns, flags, options)`.
- Static helpers: `RE2.getUtf8Length(str)`, `RE2.getUtf16Length(buf)`.
- `RE2.unicodeWarningLevel` controls behavior when non-Unicode regexps are created.
- The `install` script tries to download a prebuilt `.node` artifact before falling back to `node-gyp rebuild`; GitHub downloads are verified against `package.json#artifactHashes`.
- All C++ source is in `lib/`, all vendored third-party C++ is in `vendor/`.

## Releasing

This project follows the generic `/release-check` checklist plus native-addon steps it does not cover. The version-bump commit also resets `artifactHashes` to `{}` (`npm pkg set artifactHashes='{}' --json`): the hashes belong to the publish, not the tag, and an empty bag makes no false claim — a stale bag from the previous release would, and an absent key would disable verification altogether (`install-from-cache` skips the check when there is no bag). Push the version tag (`X.Y.Z`, no `v` prefix) first: `.github/workflows/build.yml` triggers on the tag — it auto-creates the GitHub release and builds + uploads a prebuilt `re2.node` for every cell of its build matrix (each OS/arch × each supported Node version) as a brotli `.br` asset via `npm run save-to-github`, each with a build-provenance attestation. Run `npm publish` only after **all** assets are uploaded: the `prepublishOnly` hook (`hash-github-cache --write`) hashes the release's assets and stamps the `artifactHashes` map into `package.json`, which `install-from-cache` verifies downloads against. Commit the stamped `package.json` after the release. The tag therefore never carries its own release's hashes, and the npm tarball is the verified artifact. Installing from git (`npm install uhop/node-re2#X.Y.Z`) isn't supported: npm fetches the repository without its submodules, so the source build fails. Automating the round-trip is deferred to the N-API build overhaul.

- **Vendored code:** before a release, check that `vendor/re2` and `vendor/abseil-cpp` sit on their upstream's latest release tag: compare `git -C vendor/re2 describe --tags` with `gh api repos/google/re2/releases/latest --jq .tag_name`, and the same for `abseil/abseil-cpp`. A bump can change Abseil's file list, so reconcile `binding.gyp` after one.
- **Verify** the release at <https://github.com/uhop/node-re2/releases> carries one asset per matrix cell. `build.yml`'s matrix is the source of truth for which platforms and Node versions ship — cross-check the asset list against it, not against a fixed count.
- **Recovery:** for a transient/system failure, re-run the failed jobs; for a real failure, delete the release and its tag, fix, then re-tag to trigger a fresh build.

Windows and macOS binaries are produced only in CI, so this release build is the real cross-platform validation — e.g. after a `vendor/abseil-cpp` bump that required reconciling the `binding.gyp` source list.
