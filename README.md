# MicroPython for the M-VAVE FM-1

A MicroPython port for the M-VAVE FM-1 synth (JieLi AC791N, pi32v2 CPU). It
keeps the stock instrument (M-VAVE's FM1 Open engine and app units) and adds
MicroPython on top, with `fm1` and `synth` modules and a REPL over MIDI SysEx.

**Status:** it builds, fits the flash, passes M-VAVE's image checks and
m-bootloader's start-up checks, and boots in the fm1-emu emulator. It has not
been run on a real FM-1 yet.

| Path | What |
|---|---|
| [ports/fm1/](ports/fm1/README.md) | the port: board definition, C modules, build, packaging, install notes |
| [tools/](tools/) | build container (`dock`), host REPL tool (`fm1.py`), package checks |
| [stock/](stock/) | rebuilds M-VAVE's stock FM1 Open firmware with the same toolchain, as a baseline |
| `micropython/` | MicroPython (submodule) |
| `ref/fm1_open/` | M-VAVE's FM1 Open SDK and app units (submodule) |
| `ref/m-bootloader/` | m-bootloader, whose checks `tools/mboot_check` runs (submodule) |
| `ref/fm1-emu/` | the FM-1 emulator used for testing builds (submodule) |

```bash
git clone --recurse-submodules https://github.com/howmanyoliversarethere/micropython-mvave-fm1
```

Then follow [ports/fm1/README.md](ports/fm1/README.md). **Read its install
section before flashing anything.**

## Licence

This repository's own code is [MIT](LICENSE), except
`ports/fm1/text.c`, whose glyph tables come from M-VAVE's FM1 Open and stay
GPL-3.0-only with M-VAVE's SDK linking exception.

A **built firmware** (`.fwsc`) links M-VAVE's FM1 Open app units (GPL-3.0-only
with the linking exception) and the binary FM1 SDK, so it is distributed under
GPL-3.0 as a whole: ship `ref/fm1_open/LICENSE.md` and `THIRD_PARTY.md` with
it, and point to this repository at the matching commit as its source. The SDK
engine may only be redistributed as firmware for M-VAVE FM-1 devices.
