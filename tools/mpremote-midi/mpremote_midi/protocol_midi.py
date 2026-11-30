"""pyserial URL handler: ``midi://<port>[?header=7d4d50]``.

<port> is matched, case-insensitively, as a substring of the MIDI input and
output port names (spaces may be written as %20). The connection is a byte
stream like a serial port's: what is written goes out as SysEx frames
(mpremote_midi.encode), and frames with the header that come in are decoded
into the read buffer; other MIDI messages are ignored.
"""
import threading
import time
from urllib.parse import parse_qs, unquote, urlsplit

import mido
from serial.serialutil import PortNotOpenError, SerialBase, SerialException, Timeout

from . import DEFAULT_HEADER, decode, encode

FRAME_GAP = 0.002  # seconds between frames, so small devices keep up


def _find(names, want):
    want = want.lower()
    for n in names:
        if want in n.lower():
            return n
    raise SerialException("no MIDI port matching {!r} (have: {})".format(want, ", ".join(names) or "none"))


class Serial(SerialBase):
    def open(self):
        if self._port is None:
            raise SerialException("port must be configured before it can be used")
        if self.is_open:
            raise SerialException("port already open")
        name, self._header = self.from_url(self.portstr)
        self._buf = bytearray()
        self._cond = threading.Condition()
        try:
            self._out = mido.open_output(_find(mido.get_output_names(), name))
            self._in = mido.open_input(_find(mido.get_input_names(), name), callback=self._rx)
        except (OSError, IOError) as e:
            raise SerialException("cannot open MIDI port {!r}: {}".format(name, e))
        self.is_open = True

    def from_url(self, url):
        parts = urlsplit(url)
        if parts.scheme != "midi":
            raise SerialException("expected a URL of the form midi://<port name>, not {!r}".format(url))
        name = unquote(url[len("midi://") :].split("?", 1)[0])
        header = DEFAULT_HEADER
        q = parse_qs(parts.query)
        if "header" in q:
            header = tuple(bytes.fromhex(q["header"][0]))
        if not name:
            raise SerialException("no MIDI port name in {!r}".format(url))
        return name, header

    def _rx(self, msg):
        if msg.type != "sysex":
            return
        data = decode(msg.data, self._header)
        if data:
            with self._cond:
                self._buf += data
                self._cond.notify_all()

    def close(self):
        if self.is_open:
            self.is_open = False
            self._in.close()
            self._out.close()

    def _reconfigure_port(self):
        pass

    @property
    def in_waiting(self):
        if not self.is_open:
            raise PortNotOpenError()
        return len(self._buf)

    def read(self, size=1):
        if not self.is_open:
            raise PortNotOpenError()
        timeout = Timeout(self._timeout)
        with self._cond:
            while len(self._buf) < size and not timeout.expired():
                left = timeout.time_left()
                self._cond.wait(None if left is None else max(left, 0))
            data = bytes(self._buf[:size])
            del self._buf[:size]
        return data

    def write(self, data):
        if not self.is_open:
            raise PortNotOpenError()
        data = bytes(data)
        for i, frame in enumerate(encode(data, self._header)):
            if i:
                time.sleep(FRAME_GAP)
            self._out.send(mido.Message("sysex", data=frame))
        return len(data)

    def reset_input_buffer(self):
        with self._cond:
            self._buf.clear()

    def reset_output_buffer(self):
        pass

    def flush(self):
        pass

    # No modem lines on MIDI.
    def _update_dtr_state(self):
        pass

    def _update_rts_state(self):
        pass

    def _update_break_state(self):
        pass

    @property
    def cts(self):
        return True

    @property
    def dsr(self):
        return True

    @property
    def ri(self):
        return False

    @property
    def cd(self):
        return True
