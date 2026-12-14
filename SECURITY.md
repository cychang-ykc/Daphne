# Security

## Reporting a vulnerability

Report it privately through GitHub's private vulnerability reporting (the repository's Security tab, "Report a
vulnerability"). If that button is not there, open an issue that says only that you have a security report, without
details, and the maintainer will contact you. Include the file or settings that trigger it, the platform and the
Daphne version (`daphne version` or `dc_version()`).

Daphne is maintained by one person, in their spare time. A report is answered when it can be. A fix is made on `main`
and released with the next version; older versions are not patched.

## What Daphne trusts

**Audio files are untrusted.** Every decoder must handle a damaged or hostile file by failing that file, without
crashing, hanging, or reading or writing outside its buffers. The decoders are fuzzed in CI (`fuzz/`), and a crash
found there is a bug to fix. FFmpeg, when it is used, is subject to its own security updates.

**The settings JSON is trusted input.** It is written by the host (the MIKU extension) or by the user on their own
machine. A settings document can make Daphne:

- **load and run a native library**: `stage.lib` is the path of an external DSP module, which is loaded into the
  process (N29, "外部模組");
- **read any file the process can read**: `stage.ir.path` (an impulse response) and `stage.space.hrtf` (an HRTF set)
  are paths that are opened and read as data;
- use a lot of memory and CPU (long filters, high rates, double-double arithmetic) within the validated ranges.

So a host must **never apply settings from an untrusted source** without checking them: a preset shared online, a
file from a download, a message from the network. Loading someone else's settings with a non-empty `stage.lib` is
the same as running their program.

MIKU follows this rule (N29, "模組路徑只來自 MIKU 本體"): `stage.lib` comes only from the module information that
MIKU itself provides, and neither Daphne's own options (the settings page) nor MIKU's DSP settings carry a path, so the
settings page and the remote control on a phone cannot make Daphne load a library. A host that adds a way to import
settings must clear `stage.lib`, `stage.ir.path` and `stage.space.hrtf`, or ask the user, before applying them.

**The helper's input is trusted.** `daphne-helper` reads commands from its parent process over stdin. It does not
listen on the network and does not check who sent a command.

## Out of scope

- A user who points `stage.lib` at a library of their choice runs that library: this is what the setting is for.
- Denial of service by settings within their validated ranges (they can make processing too slow for real time).
