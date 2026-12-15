# Contributing to Daphne

The code, comments, commit messages and this file are in English. The design notes in [`doc/`](doc) are in Chinese:
each processing stage, its measurements and the decisions behind it are in N0–N29, and the open work is in
[N26](doc/N26_todo.md). Issues and pull requests are welcome in either language.

## Before you change something

- Read the design note for the part you are changing (the README's signal chain and repository layout say which one).
  A change that contradicts a note changes the note in the same pull request.
- Bit-perfect output is the first rule: a stage that would not change the signal must not be in the chain, and a
  path that was bit-perfect must stay so (`tests/test_player.cpp` checks it).
- The playback thread and the device callbacks must not wait on a lock, a file or the allocator (N23, N24).

## Building and testing

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

On Windows, `scripts\build.cmd` does the same (README, "Building"). Before you open a pull request:

- The whole test suite passes in Release.
- A change to threads, the player, the C API or a device output also passes under the sanitizers, as CI runs
  them (`.github/workflows/sanitizers.yml`):

  ```sh
  cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDAPHNE_SANITIZE=address,undefined
  cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDAPHNE_SANITIZE=thread
  build-tsan/bin/daphne_tests "[player],[capi],[live],[modulator],[gate]"
  ```

- Some player tests depend on timing and on the filter cache (under `~/.cache` on Linux, `~/Library/Caches` on macOS and
  `%LOCALAPPDATA%` on Windows). For repeatable runs, point `DAPHNE_FILTER_CACHE` at an empty folder, or set it to `off`.
- A fix comes with a test that fails without it. A test name must not contain a comma, which Catch2 reads as a list of
  test specs.
- The build has no warnings (`DAPHNE_WARNINGS_AS_ERRORS` is on in CI). MSVC warns about things GCC and Clang do not, such as
  a local that hides a member (C4458) or `std::getenv` (C4996; use `platform::get_env`), so a change that builds
  cleanly on Linux can still fail the Windows job.

CI (`build.yml`) builds and tests on Windows, Linux (with and without FFmpeg) and macOS. `package.yml` builds the MIKU
extension for both systems once a week and when the packaging scripts change.

## Commits and pull requests

- One topic per pull request, on its own branch; `main` only takes merges.
- The subject line starts with a tag: `[FIX]`, `[FEATURE]`, `[TEST]`, `[DOC]`, `[REFACTOR]`, `[CI]`, and names the issue
  it closes, as in `[FIX] Player: ... (#89)`. The body says what was wrong and what changed.
- A change that a user or a host can notice goes into [CHANGELOG.md](CHANGELOG.md) under "Unreleased".

## Versions and compatibility

Daphne has four version numbers. Each one moves on its own, by the rules below.

| What | Where | Now |
|---|---|---|
| Project | `project(daphne VERSION ...)` in `CMakeLists.txt`, `dc_version()` | 0.1.0 |
| C ABI | `dc_abi_version()` in `capi/c_api.cpp`; its history is in N4 ("C API") and N25 | 6 |
| Settings | `kSettingsVersion`, the `"version"` key of the settings JSON | 1 |
| Helper protocol | the `hello` message: `{"e": "hello", "version": dc_version(), "abi": dc_abi_version()}` | follows the C ABI |

**C ABI** (`capi/daphne_core.h`):

- **Add one** for every addition a host may want to use, and for every change of contract a host must handle:
  - a new function or a new error code;
  - a new field in a JSON the API returns (version 4 added `loading` to `dc_state`, version 6 added `seq`);
  - a function whose contract changes, so that a host has to act differently (for example, version 5 made `dc_load`
    return `DC_ERR_INTERNAL` where it had returned `DC_ERR_FILE`).

  Record it in N4's `dc_abi_version` row, in N25's version history and in the CHANGELOG.
- **No version change** for a bug fix that makes a function do what its contract already said (a wait that now gives
  up, an event that is no longer dropped, a crash that is now an error), nor for changes inside the engine that a host
  cannot see through the API.
- A host checks `dc_abi_version() >= n` for the features it needs, never `== n`: a newer engine keeps everything an older
  one had. Reading a JSON, a host ignores the fields it does not know.
- **Never** change the signature or the meaning of an existing function, or remove one. Add a new function instead.
  If a removal can't be avoided, that is a breaking change: it needs the project's major version to move (from 1.0 on;
  before 1.0, the minor version) and a CHANGELOG entry that says what a host has to change.

**Settings JSON** (`core/src/settings.cpp`):

- **No version change** for a new key, a new value of an existing key or a wider range. Settings written by an older
  build must load unchanged and sound the same: a newer build fills in the default for a key that is missing.
- What an **older build** does with settings from a newer one:
  - an unknown key: a warning ("unknown field (ignored)"), and the rest loads;
  - an unknown value of a key it knows (an enum value it does not have) or a number outside its range: an error, and
    `dc_load` / `dc_apply` refuse the settings. This is deliberate: a missing feature replaced by a default would
    play something other than what was asked for, without saying so.

  So a host sends a new value or a wider range only to an engine that has it. It tells from `dc_version()`, or ships the
  engine with itself, as the MIKU extension does (one package, one version).
- **Add one to `kSettingsVersion`** when an existing key changes its meaning or unit, its range gets narrower, or it
  is removed. Teach `settings_from_json` to read the old version and convert it. A build that reads a newer version only warns
  ("newer than this build") and ignores what it does not know.

**Helper protocol** (`helper/main.cpp`, JSON lines):

- It follows the C ABI: a new command, event or field is an addition, and the ABI version in `hello` tells the host
  what is there. The same rules as the C ABI apply to changing or removing a command or a field.

**Project version**:

- Move it when a release is tagged: the patch number for fixes only, the minor number for new features and for any
  C ABI or settings version change. Before 1.0, the minor number also carries breaking changes.
- `CMakeLists.txt` and `dc_version()` change together. The CHANGELOG's "Unreleased" section becomes the release's section.

## Third-party code

The libraries in [`third_party/`](third_party) are copied in, some with local changes. Read
[`third_party/README.md`](third_party/README.md) before updating one.

## Security

Read [SECURITY.md](SECURITY.md) for what Daphne trusts and how to report a vulnerability.
