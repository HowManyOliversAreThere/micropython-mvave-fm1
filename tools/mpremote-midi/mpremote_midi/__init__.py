"""A MicroPython REPL byte stream carried in MIDI SysEx messages.

Each message is

    F0 <header> <payload> F7

where the header is the device's manufacturer ID and tag (default
``7D 4D 50``: 0x7D, the non-commercial ID, then "MP"). Payload bytes below
0x7E are sent as they are; ``7E x`` stands for ``0x80 | x`` and ``7F x`` for
``x`` (to carry 0x7E and 0x7F). A message holds at most MAX_FRAME bytes from
F0 to F7.
"""

DEFAULT_HEADER = (0x7D, 0x4D, 0x50)
MAX_FRAME = 128


def encode(data, header=DEFAULT_HEADER, max_frame=MAX_FRAME):
    """Bytes -> list of SysEx data lists (without F0/F7)."""
    frames, cur = [], list(header)
    for b in data:
        enc = [b] if b < 0x7E else [0x7E if b >= 0x80 else 0x7F, b & 0x7F]
        if len(cur) + len(enc) + 2 > max_frame:
            frames.append(cur)
            cur = list(header)
        cur += enc
    if len(cur) > len(header):
        frames.append(cur)
    return frames


def decode(data, header=DEFAULT_HEADER):
    """SysEx data (without F0/F7) -> bytes, or None if it has another header."""
    n = len(header)
    if tuple(data[:n]) != tuple(header):
        return None
    out, i = bytearray(), n
    while i < len(data):
        c = data[i]
        if c in (0x7E, 0x7F) and i + 1 < len(data):
            i += 1
            c = data[i] | (0x80 if c == 0x7E else 0)
        out.append(c)
        i += 1
    return bytes(out)
