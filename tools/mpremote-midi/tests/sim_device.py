#!/usr/bin/env python3
"""A fake MicroPython device on virtual MIDI ports, for testing mpremote-midi.

Opens virtual MIDI ports named "MPMIDI SIM" (macOS / Linux ALSA) and answers
the MicroPython raw REPL over SysEx (mpremote_midi framing), including raw
paste and soft reset, as shared/runtime/pyexec.c does. Code runs in this
CPython process, so it tests the transport, not MicroPython.
"""
import contextlib, io, queue, sys, traceback
import mido
from mpremote_midi import encode, decode

NAME = sys.argv[1] if len(sys.argv) > 1 else "MPMIDI SIM"
rx = queue.Queue()
out = mido.open_output(NAME, virtual=True)


def on(msg):
    if msg.type == "sysex":
        d = decode(msg.data)
        if d:
            for b in d:
                rx.put(b)


inp = mido.open_input(NAME, virtual=True, callback=on)


def send(data):
    if isinstance(data, str):
        data = data.encode()
    for f in encode(data):
        out.send(mido.Message("sysex", data=f))


env = {}


def run(code):
    o, e = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(o):
        try:
            exec(code, env)
        except BaseException:
            e.write(traceback.format_exc())
    send(o.getvalue().replace("\n", "\r\n") + "\x04" + e.getvalue() + "\x04")


def raw_paste():
    window = 128
    send(b"R\x01" + window.to_bytes(2, "little") + b"\x01")
    code, remain = bytearray(), window
    while True:
        c = rx.get()
        if c in (3, 4):
            send(b"\x04")
            break
        code.append(c)
        remain -= 1
        if remain == 0:
            send(b"\x01")
            remain = window
    run(code.decode())


def raw_repl():
    send("raw REPL; CTRL-B to exit\r\n")
    while True:
        send(">")
        line = bytearray()
        while True:
            c = rx.get()
            if c == 1:  # Ctrl-A
                if len(line) == 2 and line[0] == 5:
                    if line[1] == ord("A"):
                        raw_paste()
                    else:
                        send(b"R\x00")
                    line = bytearray()
                    send(">")
                    continue
                send("raw REPL; CTRL-B to exit\r\n>")
                line = bytearray()
            elif c == 2:  # Ctrl-B
                send("\r\n")
                return
            elif c == 3:
                line = bytearray()
            elif c == 4:
                break
            else:
                line.append(c)
        send("OK")
        if not line:
            env.clear()
            send("\r\nMPY: soft reboot\r\nraw REPL; CTRL-B to exit\r\n")
            continue
        run(line.decode())


print("sim ready:", NAME, flush=True)
while True:
    c = rx.get()
    if c == 1:
        raw_repl()
        send(">>> ")
    elif c == 13:
        send("\r\n>>> ")
