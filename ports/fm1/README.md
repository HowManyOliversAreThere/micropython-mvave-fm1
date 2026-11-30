# MicroPython for the M-VAVE FM-1

A MicroPython port for the FM-1 (JieLi AC791N / WL82, pi32v2 CPU, 1 MiB flash),
built on M-VAVE's official [FM1 Open](https://github.com/m-vave/fm1_open) SDK.

**Status:** the firmware builds, fits the flash, passes M-VAVE's own post-link
image checks and m-bootloader's start-up checks, is packaged, and boots and
runs its REPL in the fm1-emu emulator. **It has not been run on hardware yet.**

## How it fits together

```
libfm1_engine.a (M-VAVE, binary)   boot, RTOS, audio engine (DX7/303/808/PSG/pluck/sampler),
                                   sequencer, FX, USB/BLE/DIN MIDI, USB + Bluetooth audio
official app units (unchanged)     MIDI router, projects, samples, DX7 library + factory bank,
                                   factory songs, workbench transfers, board/panel drivers
this port                          replaces the stock UI (app/screen.c):
  panel.c       C panel: keys play the selected track, OCT-/OCT+, PLAY, track select, master pot,
                status screen
  main.c, ctx.S MicroPython as a coroutine inside the SDK control task
  fm1_bridge.c  REPL byte stream over MIDI SysEx (F0 7D 'M' 'P' ... F7)
  modules/      `fm1` (hardware) and `synth` (instrument) Python modules
```

The SDK only exports its `fm1_*`/`groove_*` APIs; the RTOS is private. So MicroPython
can't have its own task. It runs on a separate 8 KiB stack and switches with the
control task through `fm1_ctx_switch` in `ctx.S`. It yields:

- while waiting for input or sleeping
- when its output buffer is full
- after every 4 ms of bytecode (`FM1_MP_SLICE_MS`)

Because Python runs on the control task, it can call "control task only" SDK
functions directly.

## Flash space

In M-VAVE's layout the app slot is 453,921 bytes; the stock firmware leaves 345
of them free. The rest of the 1 MiB flash is the settings/Bluetooth area and the
524 KiB user partition (projects, samples, DX7 library). Its size is a build
setting: the SDK checks the packaged `USER` record against `fm1_layout`, and
every hard-coded offset lives in app units this port compiles.

| Build | App image | Slot | Free |
|---|---|---|---|
| Stock FM1 Open V14 (Linux toolchain) | 453,576 | 453,921 | 345 |
| Default: bytecode loader, stock layout | 453,704 | 453,921 | 217 |
| `FM1_REPL=1`, stock layout | 479,336 | 453,921 | −25,415 |
| `FM1_REPL=1 FM1_SAMPLE_GIVE=65536` | 480,168 | 519,457 | 39,289 |
| `FM1_REPL=1 FM1_SAMPLE_GIVE=65536 FM1_FS_BYTES=65536` (filesystem, `os`, `io`, `time`) | 507,432 | 519,457 | 12,025 |
| … plus MicroPython core features (`enumerate`, `min`/`max`, `set`, `%`, `struct`…), measured before the filesystem | 496,008 | 519,457 | 23,449 |

`FM1_REPL=1` gives the on-device compiler and REPL, exception messages, and the
`gc`, `sys` and `micropython` modules. The default bytecode-loader build has
none of these; scripts are compiled on the host (`tools/fm1.py run`).

Ways to make room, measured on the REPL build:

| Option | Saves | Cost |
|---|---|---|
| `FM1_SAMPLE_GIVE=N` | N | N bytes of sample storage (64 KiB ≈ 2.9 s of the 19.55 s); moves the user partition, so back up projects/samples/voices before installing and restore after |
| `FM1_CUT=factory_voices` | 10,528 | ROM copy of the 128 DX7 factory voices. Write them into the DX7 library once and every program plays as stock |
| `FM1_CUT=transfer` | 6,368 | M-VAVE workbench backup/restore, sample upload and DX7 SysEx import (firmware updates still work) |
| `FM1_CUT=factory_songs` | 3,872 | the 16 factory demo songs |
| `FM1_CUT=status_screen` | 1,376 | C status screen and `fm1.text()` |
| `FM1_CUT=no_autocomplete` | 608 | Tab completion in the REPL |
| short calls for the core (on with `FM1_REPL=1`) | 3,328 | none |

All five cuts together still leave the REPL build 2,439 bytes over, so the REPL
needs `FM1_SAMPLE_GIVE`. Bluetooth audio can't be cut: the engine references it
internally.

## Filesystem

`FM1_FS_BYTES=N` (REPL build only) puts a littlefs filesystem of N bytes at
the end of the user partition, mounted at `/`: `open()`, `os`, imports from
it, and `boot.py` / `main.py` at start-up. The first boot formats it. It comes
out of the sample bank on top of `FM1_SAMPLE_GIVE`, and the app units' own
data (projects, samples, DX7 library, tuning) ends before it.

The partition ends at the same physical address whatever `FM1_SAMPLE_GIVE`
is, so the filesystem keeps its place when the app slot changes size, while
projects and samples move as before. Changing `FM1_FS_BYTES` itself moves its
start, so the filesystem would be formatted again.

The filesystem code costs about 28 KB, so the 12 KB left in the 64 KiB-larger
app slot can't hold a useful filesystem on its own; the filesystem's space
comes from the sample bank. With 64 KiB each, 128 KiB of the 456 KiB sample
bank goes (about 5.5 of its 19.5 seconds).

`fm1.Flash()` is the block device, for remounting or `os.VfsLfs2.mkfs`.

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
fm1.panel(False)          # take keys/buttons/encoders from the C panel
fm1.controls()            # (keys, buttons, encoder deltas, knob, battery)
fm1.panel_draw(False)     # take the LCD
fm1.fill(0, 0, 240, 240, 0); fm1.text(10, 10, "HELLO", 0xffff, 0, 3); fm1.blit(x, y, w, h, buf)
fm1.led(14, 1); fm1.midi_send(b"\x90\x3c\x64", fm1.USB); fm1.ble(); fm1.stats()
```

`synth.save(slot)` writes the same user flash slots as the stock firmware does.

## Building

You need Docker. The JieLi toolchain is Linux x86-64, so it runs under amd64
emulation on Apple Silicon.

```bash
mkdir -p ~/.jieli && curl -fL https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C ~/.jieli   # once
ln -sfn "$(ls -d ~/.jieli/jieli-linux-toolchains-* | tail -1)" ~/.jieli/toolchain
docker build --platform linux/amd64 -t fm1-build -f ../../tools/Dockerfile ../../tools
git clone https://github.com/micropython/micropython ../../micropython
git clone https://github.com/m-vave/fm1_open ../../ref/fm1_open
../../tools/dock make            # -> build-FM1/firmware.elf, size report, vendor checks
../../tools/dock make package    # -> build-FM1/firmware.fwsc
../../tools/dock make FM1_REPL=1 FM1_SAMPLE_GIVE=65536 BUILD=build-FM1-repl64 package
../../tools/dock make FM1_REPL=1 FM1_SAMPLE_GIVE=65536 FM1_FS_BYTES=65536 BUILD=build-FM1-fs package
```

`tools/fm1_package.py` is a port of M-VAVE's `sdk/Package.cs`.
`../../tools/verify_package.sh ELF OUTDIR` runs the original C# in a .NET
container and checks that both produce identical bytes. Set `FM1_USER_BYTES`
when checking a build that uses `FM1_SAMPLE_GIVE`.

## Host tool

`mpremote` reaches the REPL build directly through
[`tools/mpremote-midi`](../../tools/mpremote-midi), a pyserial URL handler for
`midi://<port name>`. mpremote loads it through the
`mpremote.serial_url_handlers` entry point, a small change carried on the
micropython fork's `mpremote-url-handlers` branch for now, meant to go
upstream. `tools/fm1.py` is still the way to run scripts on the bytecode
loader build, which has no raw REPL for mpremote.

```bash
python3 -m venv ../../.venv && ../../.venv/bin/pip install mido python-rtmidi pyserial
make -C ../../micropython/mpy-cross
../../.venv/bin/python ../../tools/fm1.py ports              # find the FM-1's MIDI port
../../.venv/bin/python ../../tools/fm1.py repl               # REPL in this terminal (Ctrl-] quits)
../../.venv/bin/pip install -e ../../micropython/tools/mpremote -e ../../tools/mpremote-midi
../../.venv/bin/mpremote connect midi://FM1 repl          # REPL build: mpremote straight over MIDI
../../.venv/bin/mpremote connect midi://FM1 cp app.py :main.py   # with a filesystem
../../.venv/bin/python ../../tools/fm1.py run script.py      # bytecode-loader build: compile + run
```

`../../tools/test/sim_device.py` simulates the device on virtual MIDI ports,
for testing the tool without hardware (`--port "FM1 SIM"`).

`../../stock/` rebuilds the official firmware with the same toolchain, as a
baseline (`make`, or `make NOSCREEN=1`).

This was built against MicroPython `67af131` (master `cbe3d6a` plus the mpremote
change below, on HowManyOliversAreThere/micropython `mpremote-url-handlers`) and FM1 Open V14
with JieLi's Linux toolchain `20260730.1`. M-VAVE pins Windows toolchain 2.5.3;
both are clang 4.0.1, and the stock app built here matches M-VAVE's checks.

## Checking a package before flashing

```bash
../../tools/mboot_check/run.sh build-FM1/firmware.fwsc
```

This extracts `flash.bin` from the package with m-bootloader's own package
code (`ref/m-bootloader/tools/fwsc.py`). It then runs m-bootloader's own
start-up checks (`rust/src/formats.rs`, unmodified, built in the `rust:1-slim`
container) on it:

- the flash header and `isd_config.ini`
- the chip key
- the app directory and entry point
- the CRC of every app file
- the size limits that MIDI mode applies

If these fail, m-bootloader would refuse to start the firmware. Results:

- The stock build, the default build and `FM1_REPL=1 FM1_SAMPLE_GIVE=65536` all
  pass, with chip key `980f`, the same as m-bootloader's tests use for a real
  unit.
- Copies with one flipped bit report `bad CRC`.
- Copies with an erased sector report `incomplete`.

These checks can't tell whether the firmware will *run*. Nothing emulates the
FM-1. The web player at play.thefirmwarehub.com emulates a different device,
the upcoming VIBE FM Mk1. Its "load your own .wasm" takes firmware written
against the VIBE SDK (`vibe_wasm_*` exports), not FM-1 machine code, and the
FM-1 only appears there as a controller (VIBE FM Link). The hub's converter
(thefirmwarehub.com/convert) does turn FM-1 firmwares into such a `.wasm`, but
by compiling their C source against an imitated FM-1. It can't take this port:
most of it is M-VAVE's closed `libfm1_engine.a`, which is pi32v2 machine code
with no source to compile (the hub itself lists FM1 Open as "sound engine
closed source"), and `ctx.S` is pi32v2 assembly.

## Testing in the emulator

[fm1-emu](https://github.com/joakimeriksson/fm1-emu) (`ref/fm1-emu`) emulates
the FM-1's CPU and hardware and runs `.fwsc` packages, M-VAVE's stock firmware
included. `tools/emu_test.py` boots a package in it (Docker, image built from
`tools/emu/Dockerfile`) and talks to it over the emulated USB cable:

```bash
docker build -t fm1-emu -f ../../tools/emu/Dockerfile ../../tools/emu   # once
../../tools/emu_test.py build-FM1-repl64/firmware.fwsc   # REPL: banner, 1+1, modules,
                                                        # exceptions, gc, Ctrl-C out of a busy loop
../../tools/emu_test.py build-FM1/firmware.fwsc          # bytecode loader: a script from mpy-cross
../../tools/emu_test.py --fs build-FM1-fs/firmware.fwsc   # also: format, files, imports, main.py,
                                                        # soft reset, raw REPL and raw paste
../../tools/emu_test.py --stock ../../stock/build/verify/csharp.fwsc   # the control: boots and draws
```

All of these pass. A key press also plays the DX7 voice in both builds, and the
status screen draws. The emulator found one real difference from the stock
firmware: M-VAVE's libc `longjmp` ends with a special-register pop that stock
code never reaches, but MicroPython uses on every exception. The port now uses
its own `setjmp`/`longjmp` (`ctx.S`), saving only r4-r15, `rets` and `sp`.

A pass in the emulator is strong evidence, not proof: its peripheral models
are reverse-engineered, and by default it is more forgiving than a real unit
(`FM1_STRICT=1` is closer).

## Installing (not done yet)

Follow the community guidance in [fm1-custom-fw-hub](https://github.com/fabiomorena/fm1-custom-fw-hub)
and m-bootloader's README. Don't erase flash or write addresses by hand.

1. **Back up the whole flash with M-Flasher, twice, and compare the two backups.**
2. **Install [m-bootloader](https://github.com/jvitkauskas/m-bootloader) first.**
   It CRC-checks the firmware before starting it. Damaged firmware opens its
   recovery menu in MIDI mode instead of being started.
   - Hold PLAY at power-on to open the menu.
   - Hold REC at power-on for download mode.
3. **Install from m-bootloader's MIDI mode**, with a browser installer, keeping
   its tab in front.
   - MIDI mode writes only `[0x4000, end of flash.bin)`, so the boot area and
     key area are never written.
   - Installing this package with M-UPGRADE from a running firmware instead
     runs M-VAVE's updater. That writes the whole `flash.bin`, stock bootloader
     included, which would most likely remove m-bootloader.
   - Which browser installer accepts a custom `.fwsc` file still has to be
     confirmed.
4. **`FM1_SAMPLE_GIVE` builds overwrite the start of the sample area.** The
   64 KiB build's `flash.bin` ends at `0x7A000`, where the stock one ends at
   `0x73000`. Back up projects and samples, and expect to restore them.
5. **If the firmware starts but hangs, m-bootloader can't detect it** (its CRC
   is fine). Hold PLAY at power-on and reinstall stock from MIDI mode.

An interrupted write is the case m-bootloader can't fix. That needs the
RP2040 / Unbricker route, so use a good cable, a charged unit, and keep the
computer from sleeping.

Hardware unknowns to verify on the first run:
- whether running the control task on our own stack trips any RTOS stack check
- whether `groove_screen_control` runs often enough for keys to feel immediate
- SysEx REPL throughput
