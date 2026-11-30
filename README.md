# MicroPython for the M-VAVE FM-1

## What this is

- A MicroPython firmware for the M-VAVE FM-1 synth (JieLi AC791N, pi32v2 CPU).
- The FM-1 keeps working as an instrument. M-VAVE's FM1 Open engine and app
  code are linked unchanged, and the keys play the selected track, as on stock.
- On top of that: MicroPython with a REPL over USB MIDI, `fm1` (hardware) and
  `synth` (instrument) modules, and a 64 KiB filesystem.
- From a computer, standard `mpremote` talks to it over MIDI, with the
  `mpremote-midi` package in this repository.

## Things to know

- **Tested on a real FM-1:** the guarded-stack build boots, the keys play,
  and the USB MIDI REPL can evaluate Python and play notes. The earlier
  alternate-stack build reset because it ran outside the SDK task's hardware
  stack bounds.
- **Installing it moves your projects, samples, DX7 library and tuning in
  flash.** Back up the whole flash first; going back to stock means restoring
  that backup.
- **128 KiB of the 456 KiB sample storage is gone:** 64 KiB for MicroPython's
  code and 64 KiB for the filesystem. About 14 of the 19.5 seconds remain.
- **The stock screen UI is gone.** In its place is a status screen, and the
  keys, OCT-/OCT+, PLAY, track select and the master knob still work. Menus
  and editing are done from Python.
- **The REPL is over USB MIDI (SysEx), not a serial port.** The FM-1's
  firmware library keeps USB serial to itself.
- **No floats or big integers** (`1/2` raises `TypeError`; use `//`).

## Decisions made

| Decision | Why |
|---|---|
| Build on M-VAVE's FM1 Open SDK and keep its app code | The FM-1 stays a working synth; only the stock UI (`screen.c`) is replaced. |
| MicroPython runs as a coroutine inside the SDK's control task | The SDK's RTOS is private. The VM runs within the task's hardware stack bounds, saves its live frames on yield, and yields after at most 4 ms of bytecode. |
| Give 64 KiB of sample storage to code | The REPL and compiler don't fit in M-VAVE's layout (26 KB over). |
| A 64 KiB littlefs filesystem at the end of the user partition | MicroPython users expect one. Its flash address doesn't move if the code grows. |
| The REPL over MIDI SysEx (`F0 7D 'M' 'P' … F7`) | The only host channel the SDK exposes. |
| `mpremote` over MIDI via a pyserial plugin | A small, generic hook in mpremote (on our micropython fork) plus a separate `mpremote-midi` package, so mpremote gains no new dependencies. Not proposed upstream until it has run on hardware. |
| Our own `setjmp`/`longjmp` | M-VAVE's `longjmp` restores special registers the emulator can't run, and that MicroPython doesn't need. |
| Install with M-Flasher, with m-bootloader installed first | M-Flasher installs a package without touching the boot area, and m-bootloader refuses to start damaged firmware and gives a recovery menu. |
| MIT licence | See [Licence](#licence). |

## Testing on a real FM-1

Read all of this before starting. If anything fails, stop, and report what
you saw before trying anything else. The community's advice, which applies
here too, is in
[fm1-custom-fw-hub](https://github.com/fabiomorena/fm1-custom-fw-hub). Never
erase flash or write addresses by hand.

**You need:** a charged FM-1, a good USB data cable, a computer that won't
sleep, [M-Flasher](https://github.com/jvitkauskas/m-flasher), and the
firmware package `firmware.fwsc` (from whoever built it, or build it: see
[ports/fm1/README.md](ports/fm1/README.md#building)).

1. **Back up.** Put the FM-1 in download mode and back up the whole flash
   with M-Flasher. Do it twice and check that the two files are identical.
   Keep them safe: they are the way back.
2. **Install [m-bootloader](https://github.com/jvitkauskas/m-bootloader)**
   with M-Flasher, if it isn't installed already. Afterwards, holding REC at
   power-on gives download mode, and holding PLAY gives its recovery menu.
3. **Install `firmware.fwsc`** with M-Flasher's *Install firmware* (download
   mode: hold REC at power-on). Don't unplug or interrupt it.
4. **First start.** The screen should show `MICROPYTHON`, the track, the sound
   source, the octave and the tempo. The keys should play notes.
5. **Connect from the computer:**

   ```bash
   uv venv --python 3.12 .venv
   source .venv/bin/activate
   SETUPTOOLS_SCM_PRETEND_VERSION=0.0.0+fm1 uv pip install \
     -e ./micropython/tools/mpremote -e ./tools/mpremote-midi
   python -c "import mido; print(mido.get_input_names()); print(mido.get_output_names())"
   mpremote connect "midi://FM1" repl
   ```

   Use a substring common to the FM-1's MIDI input and output names
   (for example, `midi://USB-Midi`). The version override avoids a Hatch
   build error on older MicroPython tags; it does not replace the local fork.
   If WSL lacks `/dev/snd/seq`, use native Windows Python and `uv` in
   PowerShell: activate with `.\.venv\Scripts\Activate.ps1` and set
   `$env:SETUPTOOLS_SCM_PRETEND_VERSION = "0.0.0+fm1"` before `uv pip install`.

   The first boot prints `MPY: making the filesystem (64 KiB)`. If you
   connect after that, press Enter to get `>>>`.
6. **Try it:**

   ```python
   >>> import synth, fm1, os, time
   >>> synth.note(60); time.sleep_ms(500); synth.note(60, 0)  # hold for half a second
   >>> synth.play(); synth.stop()
   >>> os.listdir()
   ```

   ```bash
   mpremote connect "midi://FM1" cp somefile.py :
   mpremote connect "midi://FM1" exec "print(sum(range(100)))"
   ```

7. **Report back** (see [What to report](#what-to-report)).

**If it won't start:** m-bootloader opens its recovery menu by itself for
damaged firmware. If the firmware starts but hangs, hold REC at power-on for
download mode, and restore your backup with M-Flasher. If the unit doesn't
show up on USB at all, stop and ask: that needs the hardware recovery route
(RP2040 / FM-1 Unbricker).

### What to report

- Did the install complete? Any M-Flasher warnings?
- Does it start, and does the status screen look right?
- Do the keys play straight away, without lag or stuck notes?
- Does audio glitch while Python runs a loop (`while True: pass`, then Ctrl-C)?
- Does mpremote connect? How long does `mpremote cp` of a 10 KB file take?
- Do files survive a power cycle?
- Do the DIN MIDI and Bluetooth MIDI still work as on stock?
- Anything printed in the REPL that looks like an error, especially
  `MPY: fatal` or `no filesystem`.

## Repository

| Path | What |
|---|---|
| [ports/fm1/](ports/fm1/README.md) | the port: details, building, flash layout, Python API, checks |
| [tools/mpremote-midi/](tools/mpremote-midi/README.md) | `midi://` for mpremote |
| `tools/` | build container (`dock`), package checks, emulator tests, `fm1.py` for the bytecode-only build |
| `stock/` | rebuilds M-VAVE's stock firmware with the same toolchain, as a baseline |
| `micropython/` | MicroPython (submodule: our fork, branch `mpremote-url-handlers`) |
| `ref/fm1_open/`, `ref/m-bootloader/`, `ref/fm1-emu/` | M-VAVE's SDK, m-bootloader and fm1-emu (submodules) |

```bash
git clone --recurse-submodules https://github.com/HowManyOliversAreThere/micropython-mvave-fm1
```

## Licence

This repository's own code is [MIT](LICENSE), except
`ports/fm1/text.c`, whose glyph tables come from M-VAVE's FM1 Open and stay
GPL-3.0-only with M-VAVE's SDK linking exception.

A **built firmware** (`.fwsc`) links M-VAVE's FM1 Open app code (GPL-3.0-only
with the linking exception) and the binary FM1 SDK, so it is distributed under
GPL-3.0 as a whole. Ship `ref/fm1_open/LICENSE.md` and `THIRD_PARTY.md` with
it, and point to this repository at the matching commit as its source. The SDK
engine may only be redistributed as firmware for M-VAVE FM-1 devices.
