#!/usr/bin/env python3
"""Run scripts on the FM-1's bytecode-loader build (FM1_REPL=0), over MIDI.

That build has no compiler or REPL: this compiles a script with mpy-cross on
the computer and sends the bytecode. For the REPL build use mpremote with
tools/mpremote-midi (`mpremote connect midi://FM1 ...`) instead.

    fm1.py ports                 list MIDI ports
    fm1.py run script.py         compile, send, print the output
    fm1.py exec "code"           same, for a snippet

Options: --port NAME (substring of the MIDI port name, default "FM"),
         --mpy-cross PATH (default micropython/mpy-cross/build/mpy-cross).
Needs: pip install mido python-rtmidi
"""
import argparse, os, queue, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'mpremote-midi'))
from mpremote_midi import encode, decode  # noqa: E402  (the port's SysEx framing)

LOADER_WINDOW = 256        # bytes per flow-control grant (\x01) in the loader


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
