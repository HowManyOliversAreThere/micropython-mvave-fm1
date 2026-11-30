#!/usr/bin/env python3
"""Simulated FM-1 for testing tools/fm1.py without hardware.

Opens virtual CoreMIDI ports named "FM1 SIM" and speaks the port's SysEx REPL
framing. Two modes, chosen by the first byte the host sends:
  'L' <u32> <mpy>  bytecode loader: grants 0x01 per 256 bytes (and drops
                   anything sent beyond the window, like the real 512-byte
                   ring would), checks the payload is a MicroPython .mpy,
                   replies "loaded N bytes" + EOT.
  anything else    echo (for repl/bridge tests), upper-cased.
"""
import sys, time, mido
sys.path.insert(0, __file__.rsplit('/', 2)[0])
from fm1 import encode, decode

inp = mido.open_input('FM1 SIM', virtual=True)
out = mido.open_output('FM1 SIM', virtual=True)

def send(data):
    for frame in encode(data):
        out.send(mido.Message('sysex', data=frame))

state = {'buf': b'', 'need': None, 'granted': 0}
def on(msg):
    if msg.type != 'sysex':
        return
    data = decode(msg.data)
    if data is None:
        return
    st = state
    st['buf'] += data
    while True:
        if st['need'] is None:
            if not st['buf']:
                return
            if st['buf'][:1] == b'L':
                if len(st['buf']) < 5:
                    return
                st['need'] = int.from_bytes(st['buf'][1:5], 'little')
                st['buf'], st['got'], st['granted'] = st['buf'][5:], b'', 256
            else:
                send(st['buf'].upper())
                st['buf'] = b''
                return
        take = st['buf'][:st['granted'] - len(st['got'])]
        if len(st['buf']) > len(take):
            print('OVERRUN: host sent beyond its window', file=sys.stderr)
        st['got'] += take
        st['buf'] = b''
        if len(st['got']) >= st['need']:
            ok = st['got'][:1] == b'M'
            send(b'loaded %d bytes, mpy header %s\r\n\x04' % (len(st['got']), b'ok' if ok else b'BAD'))
            st['need'] = None
            return
        if len(st['got']) == st['granted']:
            st['granted'] += 256
            send(b'\x01')
        return

inp.callback = on
print('sim ready', flush=True)
while True:
    time.sleep(1)
