#!/usr/bin/env python3
"""Boot .fwsc packages in fm1-emu (ref/fm1-emu) and check them over emulated USB.

    tools/emu_test.py PACKAGE.fwsc [--stock]     (needs Docker)

A scenario is a list of (time ms, bytes to the REPL, text expected back). Each
step's bytes go out at its time over the emulated USB cable as REPL SysEx
frames (tools/fm1.py's encoding); the device's frames are decoded, and each
expected text must appear in the output after the previous one's.

The package's identity picks the scenario: the REPL build (FM1_REPL=1) gets the
interactive one; the bytecode-loader build gets a script compiled by mpy-cross
and sent through the loader. --stock only checks that the package boots and
draws (the stock control). The first run builds fm1-live into build/emu-target.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from fm1 import encode, decode, LOADER_WINDOW  # noqa: E402

EMU = os.path.join(ROOT, 'ref', 'fm1-emu')
TARGET = os.path.join(ROOT, 'build', 'emu-target')
MPY_CROSS = os.path.join(ROOT, 'micropython', 'mpy-cross', 'build', 'mpy-cross')
BOOT_MS = 1500

REPL = [
    (BOOT_MS, b'\r', '>>> '),
    (2000, b'1+1\r', '2\r\n>>> '),
    (2500, b'import fm1, synth, gc, sys, micropython\r', '>>> '),
    (3000, b'synth.view()[8]\r', '120\r\n'),
    (3500, b'1//0\r', 'ZeroDivisionError'),
    (4000, b'gc.collect(); gc.mem_free() > 30000\r', 'True'),
    (4500, b'synth.note(60); synth.note(60, 0); fm1.millis() > 0\r', 'True'),
    # a busy loop: only the 4 ms time slices let the control task (and with
    # it the SysEx input) run, so Ctrl-C getting through shows they work
    (5000, b'while True: pass\r', None),
    (5100, b'\r', None),
    (7000, b'\x03', 'KeyboardInterrupt'),
    (7500, b'fm1.millis() > 7000\r', 'True'),
    # Sleep while recursive frames are live, then unwind using their locals.
    (7700, b"import time; exec('def f(n):\\n if n: return f(n-1)+n\\n"
           b" time.sleep_ms(30)\\n return 0'); f(5)\r", '15\r\n>>> '),
]

# A REPL build with a filesystem (FM1_FS_BYTES): made on first boot, files,
# imports, survives a soft reset, runs main.py; then mpremote's raw REPL and
# raw-paste handshakes.
FS = [
    (8000, b'import os, time; os.listdir()\r', '[]'),
    (8500, b"with open('hello.py', 'w') as f: f.write('def hi(): return 42\\n')\r\r", '>>> '),
    (9000, b"with open('main.py', 'w') as f: f.write('print(\\'main ran\\')\\n')\r\r", '>>> '),
    (9500, b'import hello; hello.hi()\r', '42'),
    (10000, b'sorted(os.listdir()), os.statvfs("/")[0]\r', "(['hello.py', 'main.py'], 4096)"),
    (10500, b'time.ticks_ms() > 0\r', 'True'),
    (11000, b'\x04', 'soft reboot'),
    (11000, b'', 'main ran'),
    (12000, b"open('hello.py').read()\r", 'return 42'),
    # mpremote: raw REPL, a command, raw paste, back to the friendly REPL
    (12500, b'\r\x01', 'raw REPL; CTRL-B to exit\r\n>'),
    (13000, b'print(6 * 7)\x04', 'OK42\r\n\x04\x04>'),
    (13500, b'\x05A\x01', 'R\x01\x80\x00\x01'),
    (13700, b"print('pasted')\x04", 'pasted'),
    (14500, b'\x02', '>>> '),
]

LOADED = b'''print(1 + 1)
import synth
print(synth.view()[8])
'''


def frames_at(ms, data):
    return [(ms, bytes([0xf0, *f, 0xf7])) for f in encode(data)]


def run(package, sends, shot_ms):
    if not os.path.exists(os.path.join(TARGET, 'release', 'fm1-live')):
        os.makedirs(TARGET, exist_ok=True)
        subprocess.run(['docker', 'run', '--rm', '-v', f'{EMU}:/src', '-v', f'{TARGET}:/target', '-w', '/src',
                        '-e', 'CARGO_TARGET_DIR=/target', 'fm1-emu',
                        'cargo', 'build', '-q', '--release', '-p', 'fm1-live'], check=True)
    work = tempfile.mkdtemp(prefix='fm1emu-', dir=os.path.join(ROOT, 'build'))
    shutil.copy(package, os.path.join(work, 'fw.fwsc'))
    with open(os.path.join(work, 'send.txt'), 'w') as f:
        f.write(';'.join(f'{t}:{m.hex()}' for t, m in sends))
    os.makedirs(os.path.join(work, 'work'))
    out = subprocess.run(['docker', 'run', '--rm', '-v', f'{TARGET}:/target:ro', '-v', f'{work}:/w', '-w', '/w',
                          '-e', 'FM1_USB_SEND=@/w/send.txt', 'fm1-emu',
                          '/target/release/fm1-live', '--fwsc', '/w/fw.fwsc', '--usb', '--lcd-only',
                          '--shot', str(shot_ms)], capture_output=True, text=True, timeout=900)
    log = out.stdout + out.stderr
    received = []
    for m in re.finditer(r'\[\s*(\d+) ms\] usb in:\s+([0-9a-f ]+)', log):
        b = bytes.fromhex(m.group(2))
        if b[:1] == b'\xf0' and b[-1:] == b'\xf7':
            d = decode(list(b[1:-1]))
            if d is not None:
                received.append((int(m.group(1)), d))
    return log, received, work


def check(text, expected):
    pos, ok = 0, True
    for want in expected:
        at = text.find(want, pos)
        print(f"{'ok  ' if at >= 0 else 'FAIL'} {want!r}")
        if at < 0:
            ok = False
        else:
            pos = at + len(want)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('package')
    ap.add_argument('--stock', action='store_true', help='only boot and draw (the stock control)')
    ap.add_argument('--fs', action='store_true', help='REPL build with a filesystem (FM1_FS_BYTES)')
    ap.add_argument('-v', '--verbose', action='store_true')
    a = ap.parse_args()
    if a.stock:
        log, received, work = run(a.package, [], 3000)
        ok = 'Configured' in log or 'lcd' in log
        lcd = os.path.join(work, 'work', 'lcd.ppm')
        ok = os.path.exists(lcd) and len(set(open(lcd, 'rb').read()[-240 * 240 * 3:])) > 4
        print(f"{'ok  ' if ok else 'FAIL'} boots and draws ({lcd})")
        return 0 if ok else 1
    # the REPL build prints a banner at boot: find out which build this is
    log, received, work = run(a.package, frames_at(BOOT_MS, b'\r'), BOOT_MS + 500)
    banner = b''.join(d for _, d in received)
    if b'>>>' in banner:
        steps = REPL + (FS if a.fs else [])
        sends = [s for t, data, _ in steps for s in frames_at(t, data)]
        expected = [e for _, _, e in steps if e]
        shot = steps[-1][0] + 1000
        print('REPL build:', banner.split(b'\r\n')[0].decode(errors='replace'))
    else:
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, 't.py')
            open(src, 'wb').write(LOADED)
            subprocess.run([MPY_CROSS, '-msmall-int-bits=31', src], check=True)
            mpy = open(os.path.join(tmp, 't.mpy'), 'rb').read()
        # no flow control in a script: one 256-byte window every 200 ms, well
        # behind the device's grants
        sends, t = frames_at(BOOT_MS, b'L' + len(mpy).to_bytes(4, 'little')), BOOT_MS
        for i in range(0, len(mpy), LOADER_WINDOW):
            t += 200
            sends += frames_at(t, mpy[i:i + LOADER_WINDOW])
        expected = ['2\r\n120\r\n', '\x04']
        shot = t + 1500
        print(f'bytecode-loader build: {len(mpy)}-byte .mpy')
    log, received, work = run(a.package, sends, shot)
    text = b''.join(d for _, d in received).decode('latin-1')
    if a.verbose:
        print(text)
    ok = check(text if a.fs or '>>>' in text else text.replace('\x01', ''), expected)
    print(f"{'PASSED' if ok else 'FAILED'} ({work})")
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
