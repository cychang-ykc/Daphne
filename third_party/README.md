# Third-party code

These libraries are copied into the repository, so a build needs nothing else. Each one keeps its licence file next to
it; the README's "Third-party software" table lists them with their licences.

| Library | Files | Version | Upstream | Local changes |
|---|---|---|---|---|
| dr_flac | `dr_libs/dr_flac.h` | 0.13.4 (a development snapshot from `master`: the header says "v0.13.4 - TBD") | [mackron/dr_libs](https://github.com/mackron/dr_libs) | **one**, below |
| dr_wav | `dr_libs/dr_wav.h` | 0.14.6 | [mackron/dr_libs](https://github.com/mackron/dr_libs) | none |
| minimp3 | `minimp3/minimp3.h`, `minimp3_ex.h` | a snapshot from `master` (minimp3 has no releases) | [lieff/minimp3](https://github.com/lieff/minimp3) | none |
| nlohmann/json | `nlohmann/json.hpp` (single header) | 3.11.3 | [nlohmann/json](https://github.com/nlohmann/json) | none |
| Catch2 | `catch2/catch_amalgamated.hpp`, `.cpp` (tests only) | 3.7.1 | [catchorg/Catch2](https://github.com/catchorg/Catch2) | none |

FFmpeg, the ASIO SDK and the portable build tools are not here: scripts download them, each pinned to a version and
checked by its SHA-256 (`scripts/fetch_*.ps1`, `miku/pack-mac.sh`).

## Local changes

Each one is marked in the source with a comment that starts with `Daphne (local change)`, so that
`grep -rn "Daphne (local change)" third_party` lists them all.

1. **dr_flac: the seek estimate is checked before it becomes an integer** (`dr_flac.h`, in
   `drflac__seek_to_pcm_frame__binary_search_internal`, about line 6052; commit `465f888`).
   With `pcmRangeLo == 0` the compression ratio is inf or NaN, and on a damaged stream the estimate can be negative.
   Converting either to `drflac_uint64` is undefined behavior; the fuzz job found it. The estimate goes to
   `byteRangeHi` instead, which is where the clamp after it puts what x86 and ARM gave, so seeking behaves as before.
   The crashing input is a fuzz seed (`fuzz/corpus/decoder/regress_flac_seek_ratio`).
   Upstream still has the same code (checked in December 2026 against dr_flac 0.13.5-TBD).

## Updating a library

1. Download the new version's files from the upstream release (or `master` for minimp3 and dr_libs), and replace the
   files here. Keep the licence file up to date.
2. Put every local change from the list above back in, unless upstream has fixed it (then delete its entry). Compare
   with `git diff` against the previous version to be sure nothing else of ours was lost.
3. Update the version in the table above and in the README's "Third-party software" table.
4. Build with warnings as errors on all three systems, and run the whole test suite, the sanitizers, and the fuzz
   targets on their corpora (`fuzz/`). The decoder tests compare every sample, so a change in decoding shows up there.
5. Write the update in CHANGELOG.md.
