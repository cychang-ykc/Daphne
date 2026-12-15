# Changelog

What a user or a host can notice, newest first. The version rules are in
[CONTRIBUTING.md](CONTRIBUTING.md#versions-and-compatibility). Daphne has not been released yet: everything up to now
is 0.1.0, and its history before this file is in the git log and in [N26's archive](doc/N26_archive.md).

## Unreleased (0.1.0)

C ABI 6, settings 1.

### Fixed

- Player: the waits for room in the ring give up after 2 s without progress, on a device failure and on a cancel. A DSD
  lead-in longer than the ring no longer hangs the start. (#89)
- C API: when the event queue is full (256), informational events are dropped first, so control events (track, ended,
  failed, changed, ...) are kept up to a hard limit of 4096. (#94)
- ASIO: the driver's callbacks reach the stream through a gate that `close()` waits on, so a late callback no longer
  touches a closed stream. (#88)
- Core Audio: a DAC with only 16 bits behind a 24-in-32 stream is now quantized and dithered to its 16 bits (the
  report gives the reason), and DoP is not sent to it. Checked by tests only, not yet on such a device. (#87)
- Player: at most two next tracks are prepared at a time. When their files are stuck opening (a network drive, a
  sleeping disk), the next track is not prepared ahead and the boundary is not gapless, instead of piling up threads.
  (#91)
- Player: at a track boundary, waiting for a next track that is still opening gives way to a seek, a settings change
  and a ring about to run dry: that track then ends without gapless, instead of holding up the playback. (#98)
- Player: a second `start()` on the same player returns false and leaves the playback alone (it used to end the
  process). Filter cache: prunes run one at a time, and a cancelled one removes nothing. (#93, #92)

### Added

- `dc_state` has `seq`, which moves at every start, track change, end and failure, so a host can tell that something
  happened between two polls. (#98) It came with C ABI 6: #98 added it without raising the version, and #112 fixed
  that.
- Tests for cancellation, the `Player` lifecycle, output capabilities, two players at once, the helper's queue and
  the MIKU extension's load order (C# xUnit). (#100)
- CI builds the MIKU extension for Windows and macOS every week and when the packaging scripts change. (#95)
- CONTRIBUTING (with the version and compatibility rules), SECURITY (settings are trusted input), this changelog and
  `third_party/README.md` (versions, local changes, how to update). (#101)
