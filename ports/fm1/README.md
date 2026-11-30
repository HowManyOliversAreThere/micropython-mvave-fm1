# FM-1 port: reference

The overview, the decisions and the device-testing steps are in the
[top-level README](../../README.md). This page has the details.

## How it fits together

```
libfm1_engine.a (M-VAVE, binary)   boot, RTOS, audio engine (DX7/303/808/PSG/pluck/sampler),
                                   sequencer, FX, USB/BLE/DIN MIDI, USB + Bluetooth audio
M-VAVE app code (unchanged)        MIDI router, projects, samples, DX7 library + factory bank,
                                   factory songs, workbench transfers, board/panel drivers
this port                          replaces the stock UI (app/screen.c):
  panel.c        C panel: keys play the selected track, OCT-/OCT+, PLAY, track select,
                 master knob, status screen
  main.c, ctx.S  MicroPython as a coroutine in the SDK control task; setjmp/longjmp
  fm1_stdio.c    MicroPython's stdin/stdout over MIDI SysEx (F0 7D 'M' 'P' ... F7)
  fm1_flash.c    the filesystem's block device (fm1.Flash) and mounting it
  modules/       `fm1` (hardware) and `synth` (instrument) Python modules
```

The SDK exports only its `fm1_*` and `groove_*` functions; its RTOS is
private, so MicroPython can't have a task of its own. It runs on the SDK's
guarded control-task stack and saves the VM's live bytes to an 8 KiB SRAM
buffer on each yield. Before resuming, it restores the bytes to the same
addresses. No guard register is changed. It yields:

- while it waits for input or sleeps
- when its output buffer is full
- after every 4 ms of bytecode (`FM1_MP_SLICE_MS`)

Because Python runs in the control task, it can call the SDK's "control task
only" functions directly.

## Build options

| Variable | Default | Meaning |
|---|---|---|
| `FM1_REPL` | `1` | `1`: compiler, REPL (mpremote works), error messages, `gc`, `sys`, `micropython`, `time`. `0`: bytecode loader only (`tools/fm1.py run`). |
| `FM1_SAMPLE_GIVE` | `65536` (`0` if `FM1_REPL=0`) | Bytes of sample storage given to the app slot (multiple of 4096). Anything but 0 moves projects, samples, DX7 library and tuning in flash. |
| `FM1_FS_BYTES` | `65536` (`0` if `FM1_REPL=0`) | Bytes for the littlefs filesystem, also from the sample bank (multiple of 4096). Needs `FM1_REPL=1`. |
| `FM1_CUT` | empty | Stock features to leave out, see below. |
| `BUILD` | `build-FM1` | Output directory. |

## Flash space

The 1 MiB flash holds the boot area, the app slot, the settings and Bluetooth
areas, and the 524 KiB user partition (projects, samples, DX7 library,
tuning). In M-VAVE's layout the app slot is 453,921 bytes. The partition's
size is a build setting: the SDK checks the package's `USER` record against
its layout, and every hard-coded offset is in app code that this port
compiles.

| Build | App image | Slot | Free |
|---|---|---|---|
| Stock FM1 Open V14 (same toolchain) | 453,576 | 453,921 | 345 |
| **Default:** REPL, 64 KiB given, 64 KiB filesystem | 507,432 | 519,457 | 12,025 |
| REPL, 64 KiB given, no filesystem | 480,168 | 519,457 | 39,289 |
| REPL in M-VAVE's layout (no filesystem) | 480,168 | 453,921 | −26,247 |
| `FM1_REPL=0`: bytecode loader in M-VAVE's layout | 453,736 | 453,921 | 185 |

Other ways to make room, measured on the REPL build:

| Option | Saves (bytes) | Cost |
|---|---|---|
| `FM1_CUT=factory_voices` | 10,528 | the ROM copy of the 128 DX7 factory voices; write them into the DX7 library first and every program plays as stock |
| `FM1_CUT=transfer` | 6,368 | M-VAVE workbench backup/restore, sample upload and DX7 SysEx import (firmware updates still work) |
| `FM1_CUT=factory_songs` | 3,872 | the 16 factory demo songs |
| `FM1_CUT=status_screen` | 1,376 | the C status screen and `fm1.text()` |
| `FM1_CUT=no_autocomplete` | 608 | Tab completion in the REPL |

All five cuts together still leave the REPL 2,439 bytes over in M-VAVE's
layout. Bluetooth audio can't be cut: the engine needs it. Raising
MicroPython's feature level (`enumerate`, `min`/`max`, `set`, `%`, `struct`
and more) costs about 16.5 KB.

## Filesystem

littlefs, mounted at `/`, in the last `FM1_FS_BYTES` of the user partition.

- `open()`, `os`, imports from it, and `boot.py` then `main.py` at start-up
  (`main.py` only in the normal REPL, not when mpremote is connected).
- The first boot formats it (`MPY: making the filesystem`). So does any boot
  where it doesn't mount.
- The partition ends at the same flash address whatever `FM1_SAMPLE_GIVE`
  is, so the filesystem stays where it is when the code grows. Changing
  `FM1_FS_BYTES` moves it, and it is formatted again.
- `fm1.Flash()` is its block device.
- Close files (`with open(...)`) before relying on their contents: littlefs
  commits data when a file is closed.

## Python API

```python
import fm1, synth
synth.note(60)            # note on, current track (velocity 100); synth.note(60, 0) = off
synth.play(); synth.stop(); synth.tempo(128)
synth.track(2); synth.octave(-1); synth.source(2, synth.B303)
synth.step(0, 0, 36, 100) # track, step, note, velocity
synth.length(0, 32); synth.arp(1, True); synth.mute(3); synth.factory(0)
synth.view()              # (type, program, volume, playing, play_step, muted, solo,
                          #  length, tempo, step_note, step_velocity)
synth.save(slot); synth.load(slot)   # the stock firmware's project slots
fm1.panel(False)          # take keys/buttons/encoders from the C panel
fm1.controls()            # (keys, buttons, encoder deltas, knob, battery)
fm1.panel_draw(False)     # take the LCD
fm1.fill(0, 0, 240, 240, 0); fm1.text(10, 10, "HELLO", 0xffff, 0, 3); fm1.blit(x, y, w, h, buf)
fm1.led(14, 1); fm1.midi_send(b"\x90\x3c\x64", fm1.USB); fm1.ble(); fm1.stats()
```

## Building

You need Docker. JieLi's toolchain is Linux x86-64; on Apple silicon it runs
under amd64 emulation. From the repository root:

```bash
git submodule update --init                     # micropython, fm1_open, m-bootloader, fm1-emu
mkdir -p ~/.jieli && curl -fL https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C ~/.jieli
ln -sfn "$(ls -d ~/.jieli/jieli-linux-toolchains-* | tail -1)" ~/.jieli/toolchain
docker build --platform linux/amd64 -t fm1-build -f tools/Dockerfile tools
cd ports/fm1
../../tools/dock make package                   # -> build-FM1/firmware.fwsc (the default build)
../../tools/dock make FM1_REPL=0 BUILD=build-FM1-bytecode package
```

Each build prints its size and runs M-VAVE's post-link checks
(`tools/fm1_check.py`, a port of `Build.ps1`'s). `tools/fm1_package.py` is a
port of M-VAVE's `sdk/Package.cs`; `../../tools/verify_package.sh ELF OUTDIR`
runs the original C# in a .NET container and checks the two give identical
bytes (set `FM1_USER_BYTES=$((536576 - FM1_SAMPLE_GIVE))` for non-default
layouts).

Built against MicroPython `67af131` (master `cbe3d6a` plus the mpremote hook,
on HowManyOliversAreThere/micropython `mpremote-url-handlers`), FM1 Open V14
and JieLi's Linux toolchain `20260730.1` (clang 4.0.1, as M-VAVE's Windows
toolchain 2.5.3).

## Checks before flashing

**m-bootloader's start-up checks** (`tools/mboot_check`): extracts
`flash.bin` with m-bootloader's own package code and runs its own checks,
unmodified (`ref/m-bootloader/rust/src/formats.rs`): flash header, chip key,
app directory and entry point, the CRC of every app file, and MIDI mode's
size limits. If these fail, m-bootloader would refuse to start the firmware.
All builds pass, with chip key `980f`, the same as a real unit's in
m-bootloader's tests.

```bash
../../tools/mboot_check/run.sh build-FM1/firmware.fwsc
```

**The emulator** (`tools/emu_test.py`): boots a package in
[fm1-emu](https://github.com/joakimeriksson/fm1-emu), which emulates the
FM-1's CPU and hardware, and drives it over the emulated USB cable.

```bash
docker build -t fm1-emu -f ../../tools/emu/Dockerfile ../../tools/emu   # once
../../tools/emu_test.py --fs build-FM1/firmware.fwsc        # default build
../../tools/emu_test.py build-FM1-bytecode/firmware.fwsc     # bytecode loader
../../tools/emu_test.py --stock ../../stock/build/verify/csharp.fwsc   # control: stock boots
```

It checks the banner, arithmetic, the modules, exceptions, `gc`, Ctrl-C out
of a busy loop (which only works if the 4 ms time slices do), formatting the
filesystem, files, imports, `main.py` across a soft reset, and mpremote's
raw REPL and raw-paste handshakes. All pass. The emulator is strong
evidence, not proof: its hardware models are reverse-engineered, and by
default it is more forgiving than a real unit.

## Host tools

- **mpremote** (REPL build): `pip install -e micropython/tools/mpremote -e
  tools/mpremote-midi`, then `mpremote connect "midi://FM1" ...`.
- **`tools/fm1.py`** (bytecode-loader build only): `fm1.py run script.py`
  compiles with mpy-cross (`make -C micropython/mpy-cross`) and sends the
  bytecode. `tools/test/sim_device.py` simulates that loader for testing.
- **`stock/`**: `make` rebuilds M-VAVE's stock firmware with the same
  toolchain, as a size and behaviour baseline (`make NOSCREEN=1` without its UI).

## Still unknown

Remaining hardware checks:

- whether the control loop runs often enough for the keys to feel immediate
  while Python is busy
- how fast the SysEx REPL is in practice
- whether the 64 KiB filesystem's sectors are clear of anything the SDK
  writes during a firmware update (the stock updater's staging area is at
  `0xE3000`–`0xE7FFF`; the filesystem is at `0xEF000`–`0xFEFFF`)
