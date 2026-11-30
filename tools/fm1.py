#!/usr/bin/env python3
"""Host tool for MicroPython on the M-VAVE FM-1, over MIDI SysEx.

The FM-1 port carries its REPL byte stream in SysEx frames
    F0 7D 'M' 'P' <payload> F7
where payload bytes < 0x7E are literal, 0x7E x encodes 0x80|x and 0x7F x
encodes x (for 0x7E/0x7F). See ports/fm1/fm1_bridge.c.

    fm1.py ports                 list MIDI ports
    fm1.py repl                  interactive REPL in this terminal (Ctrl-] quits)
    fm1.py bridge                expose the REPL as a pseudo-serial port, so
                                 `mpremote connect <path>` works (repl, exec,
                                 run, raw-paste)
    fm1.py run script.py         bytecode-loader firmware (FM1_REPL=0): compile
                                 with mpy-cross, send, print output
    fm1.py exec "code"           same, for a snippet

Options: --port NAME (substring of the MIDI port name, default "FM"),
         --mpy-cross PATH (default micropython/mpy-cross/build/mpy-cross).
Needs: pip install mido python-rtmidi
"""
import argparse, os, queue, select, subprocess, sys, tempfile, threading, time

HEADER = (0x7d, ord('M'), ord('P'))
MAX_FRAME = 128            # device side limit for one SysEx message
LOADER_WINDOW = 256        # bytes per flow-control grant (\x01) in the loader
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def encode(data):
    """Split bytes into SysEx payloads (mido data, without F0/F7)."""
    frames, cur = [], list(HEADER)
    for b in data:
        enc = [b] if b < 0x7e else [0x7e if b >= 0x80 else 0x7f, b & 0x7f]
        if len(cur) + len(enc) + 2 > MAX_FRAME:
            frames.append(cur)
            cur = list(HEADER)
        cur += enc
    if len(cur) > len(HEADER):
        frames.append(cur)
    return frames


def decode(data):
    """SysEx data (without F0/F7) -> bytes, or None if not a REPL frame."""
    if tuple(data[:3]) != HEADER:
        return None
    out, i = bytearray(), 3
    while i < len(data):
        c = data[i]
        if c in (0x7e, 0x7f) and i + 1 < len(data):
            i += 1
            c = data[i] | (0x80 if c == 0x7e else 0)
        out.append(c)
        i += 1
    return bytes(out)


class Link:
    """A byte stream to the FM-1 over a pair of MIDI ports."""

    def __init__(self, name='FM', inport=None, outport=None):
        import mido
        self.mido = mido
        if inport is None:
            ins = [n for n in mido.get_input_names() if name.lower() in n.lower()]
            outs = [n for n in mido.get_output_names() if name.lower() in n.lower()]
            if not ins or not outs:
                sys.exit('no MIDI port matching %r (try: fm1.py ports)' % name)
            inport, outport = mido.open_input(ins[0]), mido.open_output(outs[0])
        self.inp, self.out = inport, outport
        self.rx = queue.Queue()
        self.inp.callback = self._on_message

    def _on_message(self, msg):
        if msg.type == 'sysex':
            data = decode(msg.data)
            if data:
                self.rx.put(data)

    def write(self, data):
        for frame in encode(data):
            self.out.send(self.mido.Message('sysex', data=frame))
            time.sleep(0.002)   # keep well inside the device's 512-byte input ring

    def read(self, timeout=None):
        try:
            return self.rx.get(timeout=timeout)
        except queue.Empty:
            return b''

    def close(self):
        self.inp.close()
        self.out.close()


def cmd_ports(args):
    import mido
    print('inputs: ', mido.get_input_names())
    print('outputs:', mido.get_output_names())


def cmd_repl(args):
    import termios, tty
    link = Link(args.port)
    fd = sys.stdin.fileno()
    old = termios.tcgetattr(fd)
    print('Connected; Ctrl-] to quit.\r')
    try:
        tty.setraw(fd)
        link.write(b'\r')
        while True:
            while True:
                data = link.read(timeout=0)
                if not data:
                    break
                os.write(sys.stdout.fileno(), data)
            r, _, _ = select.select([fd], [], [], 0.01)
            if r:
                key = os.read(fd, 256)
                if b'\x1d' in key:
                    break
                link.write(key.replace(b'\n', b'\r'))
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, old)
        link.close()
        print()


def cmd_bridge(args):
    """Pseudo-terminal <-> SysEx, so serial tools (mpremote) can drive the REPL."""
    import tty
    link = Link(args.port)
    master, slave = os.openpty()
    tty.setraw(slave)
    path = os.ttyname(slave)
    print('FM-1 REPL bridged to %s' % path, flush=True)
    print('  mpremote connect %s repl' % path)
    print('Ctrl-C here to stop.', flush=True)

    def pump_out():
        while True:
            data = link.read()
            if data:
                os.write(master, data)

    threading.Thread(target=pump_out, daemon=True).start()
    try:
        while True:
            r, _, _ = select.select([master], [], [], 0.1)
            if r:
                try:
                    data = os.read(master, 1024)
                except OSError:
                    continue
                if data:
                    link.write(data)
    except KeyboardInterrupt:
        pass
    finally:
        link.close()


def compile_mpy(args, path):
    mpy_cross = args.mpy_cross
    if not os.path.exists(mpy_cross):
        sys.exit('mpy-cross not found at %s (make -C micropython/mpy-cross)' % mpy_cross)
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, 'main.mpy')
        # The firmware has no long ints, so small ints are 31 bits.
        subprocess.run([mpy_cross, '-msmall-int-bits=31', '-s', os.path.basename(path), '-o', out, path], check=True)
        with open(out, 'rb') as f:
            return f.read()


def run_bytecode(args, mpy):
    """Bytecode loader: 'L' <u32 len> <mpy>, one \\x01 grant per 256 bytes."""
    link = Link(args.port)
    try:
        link.write(b'L' + len(mpy).to_bytes(4, 'little'))
        pending = b''
        for i in range(0, len(mpy), LOADER_WINDOW):
            if i:
                deadline = time.time() + 5
                while b'\x01' not in pending:
                    pending += link.read(timeout=max(0.0, deadline - time.time()))
                    if time.time() > deadline:
                        sys.exit('\nno flow-control grant from the device')
                pending = pending.replace(b'\x01', b'', 1)
            link.write(mpy[i:i + LOADER_WINDOW])
        sys.stdout.buffer.write(pending.replace(b'\x01', b''))
        while True:
            data = link.read(timeout=args.timeout)
            if not data:
                sys.exit('\ntimed out waiting for the script to finish')
            data = data.replace(b'\x01', b'')
            if b'\x04' in data:
                sys.stdout.buffer.write(data.split(b'\x04')[0])
                break
            sys.stdout.buffer.write(data)
            sys.stdout.flush()
    except KeyboardInterrupt:
        link.write(b'\x03')
    finally:
        sys.stdout.flush()
        link.close()


def cmd_run(args):
    run_bytecode(args, compile_mpy(args, args.script))


def cmd_exec(args):
    with tempfile.NamedTemporaryFile('w', suffix='.py', delete=False) as f:
        f.write(args.code + '\n')
    try:
        run_bytecode(args, compile_mpy(args, f.name))
    finally:
        os.unlink(f.name)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port', default='FM', help='MIDI port name substring (default: FM)')
    p.add_argument('--mpy-cross', default=os.path.join(ROOT, 'micropython/mpy-cross/build/mpy-cross'))
    p.add_argument('--timeout', type=float, default=30, help='seconds to wait for script output')
    sub = p.add_subparsers(dest='cmd', required=True)
    sub.add_parser('ports').set_defaults(fn=cmd_ports)
    sub.add_parser('repl').set_defaults(fn=cmd_repl)
    sub.add_parser('bridge').set_defaults(fn=cmd_bridge)
    s = sub.add_parser('run')
    s.add_argument('script')
    s.set_defaults(fn=cmd_run)
    s = sub.add_parser('exec')
    s.add_argument('code')
    s.set_defaults(fn=cmd_exec)
    args = p.parse_args()
    args.fn(args)


if __name__ == '__main__':
    main()
