"""Serial harness for scripted board tests (Task 58). Logs every line, sent and received, with a timestamp.

    from node_serial import Node
    n = Node("<port>", "logs/x.log")
    n.reset()                       # hard reset through RTS (native USB-CDC), then read the boot lines
    n.send("s"); n.expect("# status", 2)
    n.keepalive = True              # send "k" every 0.25 s while waiting (the firmware's 1 s command watchdog)

Written for a bare board with nothing wired (no motor, no RioRand).
"""
import os
import re
import time

import serial

# Task 72: on the bench board, closing a port opened with DTR/RTS high reset the chip (boot 3 -> 4, and again 4 -> 5).
# NODE_LINES_LOW=1 opens the port with DTR and RTS held low (as the bench logger does): open and close then leave the
# chip alone (checked three times, 15 Dec). reset() still works: it sets the lines itself.
LINES_LOW = os.environ.get("NODE_LINES_LOW") == "1"


def _open(port, baud):
    if not LINES_LOW:
        return serial.Serial(port, baud, timeout=0.02)
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, baud, 0.02
    s.dtr = False
    s.rts = False
    s.open()
    return s


class Node:
    def __init__(self, port, logpath=None, baud=115200):
        self.s = _open(port, baud)
        self.log = open(logpath, "a", encoding="utf-8") if logpath else None
        self.buf = b""
        self.lines = []          # (t, line) received since the last mark()
        self.keepalive = False
        self._lastk = 0.0
        self.t0 = time.time()

    # The node prints its setup password on serial when setup mode starts; it is kept out of every log file.
    REDACT = [re.compile(r"(WPA2 password )\S+"), re.compile(r'("wifi_pass"\s*:\s*")[^"]*'), re.compile(r"(cfg wifi_pass=)\S+"),
              re.compile(r"(cfg set wifi_pass )\S+")]   # Task 59: a command sent with it is hidden too

    def _w(self, tag, text):
        for rx in self.REDACT:
            text = rx.sub(lambda m: m.group(1) + "<not logged>", text)
        stamp = time.strftime("%H:%M:%S") + f".{int((time.time() % 1) * 1000):03d}"
        if self.log:
            self.log.write(f"{stamp} {tag} {text}\n")
            self.log.flush()

    def note(self, text):
        self._w("##", text)

    def pump(self):
        if self.keepalive and time.time() - self._lastk > 0.25:
            self.s.write(b"k\n")
            self._lastk = time.time()
        d = self.s.read(4096)
        if d:
            self.buf += d
            while b"\n" in self.buf:
                ln, self.buf = self.buf.split(b"\n", 1)
                t = ln.decode("utf-8", "replace").rstrip("\r")
                self.lines.append((time.time(), t))
                self._w("<", t)

    def mark(self):
        self.pump()
        self.lines = []

    def send(self, cmd):
        self.pump()
        self.s.write((cmd + "\n").encode())
        self._lastk = time.time()
        self._w(">", cmd)

    def wait(self, secs):
        end = time.time() + secs
        while time.time() < end:
            self.pump()

    def expect(self, pattern, timeout=2.0, since=0):
        """Wait for a received line matching the regex; returns the line (or None). Looks at lines since mark()."""
        rx = re.compile(pattern)
        end = time.time() + timeout
        i = since
        while True:
            while i < len(self.lines):
                if rx.search(self.lines[i][1]):
                    return self.lines[i][1]
                i += 1
            if time.time() > end:
                return None
            self.pump()

    def cmd(self, c, pattern, timeout=2.0):
        self.mark()
        self.send(c)
        return self.expect(pattern, timeout)

    def reset(self, settle=2.5):
        # esptool's USB-Serial-JTAG hard reset. On Windows (usbser.sys) an RTS change is only sent to the chip together
        # with a DTR request, so DTR is written again after each RTS change (the same work-around esptool uses).
        self.s.dtr = False
        self.s.rts = True
        self.s.dtr = self.s.dtr
        time.sleep(0.2)
        self.s.rts = False
        self.s.dtr = self.s.dtr
        self.mark()
        self._w("##", "hard reset (RTS)")
        t = time.time()
        while time.time() - t < settle:
            try:
                self.pump()
            except serial.SerialException:
                time.sleep(0.2)
                self._reopen()
        return [l for _, l in self.lines]

    def _reopen(self):
        port = self.s.port
        try:
            self.s.close()
        except Exception:  # noqa: BLE001
            pass
        for _ in range(50):
            try:
                self.s = _open(port, 115200)
                return
            except serial.SerialException:
                time.sleep(0.1)

    def text(self):
        return [l for _, l in self.lines]

    def close(self):
        self.s.close()
        if self.log:
            self.log.close()
