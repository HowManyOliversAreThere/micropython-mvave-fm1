# mpremote-midi

Talk to a MicroPython device over MIDI SysEx with
[mpremote](https://docs.micropython.org/en/latest/reference/mpremote.html):

```bash
pip install mpremote-midi
mpremote connect "midi://FM1" repl
mpremote connect "midi://FM1" exec "print(1 + 1)"
```

`midi://<name>` picks the first MIDI input and output whose names contain
`<name>` (case-insensitive; `%20` for spaces). The device must carry its REPL
in SysEx frames `F0 7D 4D 50 <payload> F7`, payload bytes below 0x7E as they
are, `7E x` for `0x80|x` and `7F x` for `x`, at most 128 bytes a frame.
`?header=HEX` sets another header, for example `midi://synth?header=7d4d51`.

It needs an mpremote that loads pyserial URL handlers from the
`mpremote.serial_url_handlers` entry point group. The M-VAVE FM-1 MicroPython
port (this repository) speaks this protocol.
