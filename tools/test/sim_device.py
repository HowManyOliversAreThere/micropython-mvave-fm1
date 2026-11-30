#!/usr/bin/env python3
"""Simulated bytecode loader, for testing tools/fm1.py without hardware.

Opens virtual MIDI ports named "FM1 SIM" and answers the loader protocol in
the port's SysEx framing: 'L' <u32 length> <mpy>, granting 0x01 per 256
bytes (and reporting anything sent beyond the window, which the real
512-byte ring would drop), then "loaded N bytes" and EOT.

    python tools/test/sim_device.py &
    python tools/fm1.py --port "FM1 SIM" run tools/test/pattern.py
"""
import sys, time, mido
sys.path.insert(0, __file__.rsplit('/', 3)[0] + '/tools/mpremote-midi')
from mpremote_midi import encode, decode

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
