#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""P-Mag / E-Mag ignition simulator for testing the Core2 / CoreS3 firmware on macOS.

Behaves like one ignition on a serial port (USB-RS232 adapter), using the
protocol in lib/Emag/src/EmagProtocol.h:
  - 9600 8N1. Commands "/<chars>" CR. Upper case = command, lower = request.
  - Requests answered with "<letter><2 hex>" CR (--eol for others).
  - "/I1" starts the hex stream "=" + 9 bytes as hex, "/I0" stops it:
    rpm(2) targetAdv byte3 mode volt temp coil1 coil2.
  - Ends lines with CR only (--eol for others): a client that clears its
    buffer at CR would see a CR LF's LF at the start of the next reply.
Requests whose reply format is unknown (b h j q x) get no answer.
Like a real P-Mag, every command is echoed back as a line after its reply
(--no-echo turns that off). Negative shifts are replied in one's complement
(-3 = FC), as a real P-Mag stores them; craw=<byte> sends any raw /c byte.
drop=N ignores the next N setting commands (/M /N /C /D /L /T with a value),
like commands lost on the line. asleep=2 ignores everything, asleep=1 ignores
everything until a "/*" (echoed as "/"), like a P-Mag that just powered up.
The settings n c m d t l exist twice, as in a real P-Mag: the ones it runs on (RAM)
and the permanent ones (flash). Commands, the screen and the control pipe change
the RAM; only "/W" copies it to the flash. power=0 switches the ignition off,
power=1 on again: it then runs on its permanent settings, with the stream off.
At the start both are the same (--set values included).

--log FILE writes every line both ways with timestamps, IGN-MC style:
  LS: 12.345 /C-3            [+12 +11 +10 +11 ms]   controller sent (with byte gaps)
  LR: 12.360 cFC                                    simulator sent
(--side R gives RS / RR.) --control FIFO takes "key=value" lines at run time,
with or without the screen, e.g. echo craw=0xFE > /tmp/left.ctl. Besides the
fields, power=0/1, online=0/1, ramp=0/1 and jitter=0/1 work there and with --set.

Standard library only (no pyserial).
Manual: tools/pmag_sim.md.

  python3 tools/pmag_sim.py /dev/cu.usbserial-XXXX      # real port, TUI
  python3 tools/pmag_sim.py --pty                       # virtual port, prints its name
  python3 tools/pmag_sim.py PORT --headless --set rpm=1500 --set stream=1

Keys: Up/Down select, Left/Right change, [ ] change x10, Enter type a value,
space = online/offline, p = power off/on, r = rpm ramp, j = jitter, q = quit.
"""

import argparse
import collections
import curses
import os
import random
import select
import sys
import termios
import time
import tty

# key, label, min, max, step, initial, formatter
FIELDS = [
    ("rpm",      "RPM",                   0, 9999, 50,   0,   lambda v: f"{v}"),
    ("tadv",     "Target advance  (b2)",  0,  45,   1,  14,   lambda v: f"{v} = {v * 1.4:.1f} deg"),
    ("cadv",     "Byte 3 (1F stopped)",   0, 255,   1,   0,   lambda v: f"0x{v:02X}"),
    ("volts",    "P-Mag volts",          10, 255,   1, 128,   lambda v: f"{v / 10 + 0.5:.1f} V"),
    ("temp",     "Temperature",           0, 150,   1,  35,   lambda v: f"{v} C"),
    ("coil1",    "Coil 1/2 raw",          0, 255,   1,  23,   lambda v: f"{v} (x2 = {v * 2})"),
    ("coil2",    "Coil 3/4 raw",          0, 255,   1,  23,   lambda v: f"{v} (x2 = {v * 2})"),
    ("mode",     "Stream mode byte",      0, 255,   1,   0,   lambda v: f"0x{v:02X}"),
    ("frame",    "Frame bytes",           3,   9,   1,   9,   lambda v: f"{v}"),
    ("rate",     "Stream rate",           1,  20,   1,   5,   lambda v: f"{v} Hz"),
    ("n",        "n max ADV",            14,  35,   1,  20,   lambda v: f"{v} = {v * 1.4:.1f} deg"),
    ("c",        "c ADV shift",          -9,   9,   1,   0,   lambda v: f"{v:+d} = {v * 1.4:+.1f} deg"),
    ("craw",     "c raw override",       -1, 255,   1,  -1,   lambda v: "off" if v < 0 else f"0x{v:02X}"),
    ("drop",     "lose next set cmds",    0,  99,   1,   0,   str),
    ("asleep",   "silent at start",       0,   2,   1,   0,   lambda v: ["no", "until /*", "deaf"][v]),
    ("m",        "m max rpm",             0,  16,   1,  12,   lambda v: f"{v} = {v * 256} rpm"),
    ("p",        "p prop angle",          0, 255,   1,  64,   lambda v: f"{v} = {v * 1.406:.1f} deg"),
    ("d",        "d start delay",         0,   8,   1,   0,   lambda v: f"{v}"),
    ("t",        "t tach ppr",            0,   2,   1,   2,   lambda v: f"{v}"),
    ("l",        "l LED mode",            0,   3,   1,   3,   lambda v: ["Kill", "Mode", "Diag", "Sens"][v]),
    ("u",        "u firmware rev",        0, 255,   1,  40,   lambda v: f"{v}"),
    ("delay",    "Reply delay",           0, 500,   5,  10,   lambda v: f"{v} ms"),
    ("stream",   "Stream (/I)",           0,   1,   1,   0,   lambda v: ["off", "hex"][v]),
]
SPEC = {f[0]: f for f in FIELDS}
FLAGS = ("power", "online", "ramp", "jitter")   # on/off switches (0 / 1); also keys p, space, r, j on the screen
STORED = "ncmdtl"   # settings with a permanent copy, written by "/W"

EOL = "\r"   # line ending of replies, echoes and frames (--eol)
EOLS = {"crlf": "\r\n", "cr": "\r", "lfcr": "\n\r", "lf": "\n"}

# Requests with a "<letter><2 hex>" reply: letter -> function(state) -> byte.
REPLIES = {
    "c": lambda s: s["craw"] if s["craw"] >= 0 else shift_raw(s["c"]),
    "d": lambda s: s["d"],
    "e": lambda s: s["temp"],
    "f": lambda s: 0,
    "g": lambda s: 0,
    "k": lambda s: 0,
    "l": lambda s: s["l"],
    "m": lambda s: s["m"],
    "n": lambda s: s["n"],
    "p": lambda s: s["p"],
    "r": lambda s: s["rot"],
    "t": lambda s: s["t"],
    "u": lambda s: s["u"],
    "v": lambda s: 0,
    "w": lambda s: s["volts"],                 # raw / 10 + 0.5 = volts
    "y": lambda s: 0,
    "z": lambda s: s["maxtemp"],
}


def shift_raw(steps):
    """One's complement for negatives, like a real P-Mag: -1 = FE, -3 = FC."""
    return steps if steps >= 0 else 0xFF + steps


def clamp(key, v):
    _, _, lo, hi, *_ = SPEC[key]
    return max(lo, min(hi, v))


class Port:
    """Raw 9600 8N1 serial device, or the master side of a pty."""

    def __init__(self, path):
        if path is None:
            self.fd, slave = os.openpty()
            self.name = os.ttyname(slave)
            self._slave = slave            # keep it open so the pty stays alive
            self._setup(slave)
        else:
            self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            self.name = path
            self._setup(self.fd)
        os.set_blocking(self.fd, False)
        self.out = bytearray()

    @staticmethod
    def _setup(fd):
        tty.setraw(fd)
        a = termios.tcgetattr(fd)
        a[2] = (a[2] & ~(termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.CRTSCTS)) \
            | termios.CS8 | termios.CREAD | termios.CLOCAL
        a[4] = a[5] = termios.B9600
        termios.tcsetattr(fd, termios.TCSANOW, a)

    def read(self):
        try:
            return os.read(self.fd, 256)
        except (BlockingIOError, OSError):
            return b""

    def write(self, data):
        self.out += data
        self.flush()

    def flush(self):
        if not self.out:
            return
        try:
            n = os.write(self.fd, self.out)
            del self.out[:n]
        except BlockingIOError:
            pass


class Ignition:
    def __init__(self, port, log, wire=None, side="L", echo=True):
        self.port = port
        self.log = log
        self.wire = wire                  # file for the timestamped line log, or None
        self.side = side
        self.echo = echo
        self.echo_line = None
        self.t0 = time.monotonic()
        self.rxt = []                     # receive time of each byte of the current line
        self.txbuf = bytearray()
        self.txt = 0.0
        self.s = {f[0]: f[5] for f in FIELDS}
        self.s["rot"] = 0
        self.s["maxtemp"] = self.s["temp"]
        self.flash = {}
        self.store()
        self._power = True
        self.online = True
        self.ramp = False
        self.jitter = False
        self.manual = False
        self.rx = bytearray()
        self.pending = []                 # (due time, bytes)
        self.next_frame = 0.0
        self.frames = 0                   # stream frames sent (not logged one by one: too many)
        self.tx_lines = 0                 # all lines sent: frames, replies, echoes
        self.rx_lines = 0                 # all lines received
        self.ramp_t0 = time.monotonic()

    # ---- power and permanent settings --------------------------------------
    def store(self):
        """RAM -> flash ("/W")."""
        self.flash = {k: self.s[k] for k in STORED}

    def restart(self):
        """As after power-on: permanent settings, stream off, nothing left to send."""
        self.s.update(self.flash)
        self.s["stream"] = 0
        self.pending = []
        self.rx.clear()
        self.rxt = []
        self.echo_line = None

    @property
    def power(self):
        return self._power

    @power.setter
    def power(self, on):
        if on != self._power:
            self.restart()
        self._power = on

    @property
    def alive(self):
        return self.online and self._power

    def settings(self, values):
        return " ".join(f"{k}={values[k]}" for k in STORED)

    # ---- input -------------------------------------------------------------
    def feed(self, data):
        now = time.monotonic()
        for b in data:
            self.rxt.append(now)
            if b == 0x0D:
                self.rx_lines += 1
                raw = bytes(self.rx)
                line = raw.decode("ascii", "replace").replace("\n", "")
                self.wire_line("S", self.rxt[0], raw, self.rxt)
                self.rx.clear()
                self.rxt = []
                if line:
                    self.echo_line = line
                    self.handle(line)
                    if self.echo and self.alive and self.echo_line:
                        # after the reply, like the real P-Mag ("cFC" then "/c")
                        due = time.monotonic() + self.s["delay"] / 1000   # right behind the reply
                        self.pending.append((due, (self.echo_line + EOL).encode()))
            elif len(self.rx) < 64:
                self.rx.append(b)

    def wire_line(self, kind, t, raw, times=None):
        if not self.wire:
            return
        text = "".join(chr(b) if 32 <= b < 127 else f"<{b:02X}>" for b in raw)
        gaps = ""
        if times and len(times) > 1:
            gaps = "  [" + " ".join(f"+{(b - a) * 1000:.0f}" for a, b in zip(times, times[1:])) + " ms]"
        self.wire.write(f"{self.side}{kind}: {t - self.t0:8.3f} {text}{gaps}\n")
        self.wire.flush()

    def send(self, data):
        """Write to the port and log whole lines."""
        now = time.monotonic()
        for b in data:
            if b in (0x0D, 0x0A):
                if self.txbuf:
                    self.tx_lines += 1
                    self.wire_line("R", self.txt, bytes(self.txbuf))
                    self.txbuf.clear()
            else:
                if not self.txbuf:
                    self.txt = now
                self.txbuf.append(b)
        self.port.write(data)

    def handle(self, line):
        i = line.find("/")
        if i < 0:
            self.log(f"RX ?  {line!r}")
            return
        body = line[i + 1:]
        if not self.alive:
            self.log(f"RX    /{body}  ({'offline' if self._power else 'no power'}, ignored)")
            return
        asleep = self.s["asleep"]
        if asleep == 2 or (asleep == 1 and body != "*"):
            self.log(f"RX    /{body}  ({'deaf' if asleep == 2 else 'waiting for /*'}, ignored)")
            self.echo_line = None
            return
        if asleep == 1:                    # woken by "/*": echoes only "/", like a real P-Mag
            self.s["asleep"] = 0
            self.echo_line = "/"
            self.log("RX    /*  (woke up)")
            return
        if len(body) == 1 and body.islower():
            self.request(body)
        else:
            self.command(body)

    def request(self, letter):
        f = REPLIES.get(letter)
        if f is None:
            self.log(f"RX    /{letter}  (reply format unknown, no answer)")
            return
        reply = f"{letter}{f(self.s) & 0xFF:02X}"
        self.log(f"RX    /{letter}  -> {reply}")
        self.pending.append((time.monotonic() + self.s["delay"] / 1000, (reply + EOL).encode()))

    def command(self, body):
        s, note = self.s, ""
        head, arg = body[:1], body[1:]
        if s["drop"] > 0 and head in "MNCDLT" and arg:   # a lost setting command
            s["drop"] -= 1
            self.echo_line = None          # lost on the line: the P-Mag never saw it, so no echo
            self.log(f"RX    /{body}  (dropped, {s['drop']} more to drop)")
            return

        def num():
            return int(arg)

        try:
            if body == "*":
                note = "leave setup"
            elif head == "I":
                s["stream"] = 1 if num() == 1 else 0
                note = "binary stream not simulated" if num() == 2 else f"stream {['off', 'hex'][s['stream']]}"
                self.next_frame = time.monotonic()
            elif head == "N":
                s["n"] = clamp("n", num())
            elif head == "M":
                s["m"] = clamp("m", num())
            elif head == "C":
                s["c"] = clamp("c", num())
                s["craw"] = -1
                note = f"shift {s['c']:+d}, replies 0x{shift_raw(s['c']):02X}"
            elif head == "D":
                s["d"] = clamp("d", num())
            elif head == "L":
                s["l"] = clamp("l", num())
            elif head == "T":
                s["t"] = clamp("t", num())
            elif head == "R":
                s["rot"] = num() & 1
            elif body == "PZ":
                s["p"] = 0
            elif body == "SM":
                self.manual = True
            elif body == "SA":
                self.manual = False
            elif body in ("S+", "S-"):
                s["tadv"] = clamp("tadv", s["tadv"] + (1 if body == "S+" else -1))
            elif body == "W":
                self.store()
                note = f"flash write: {self.settings(self.flash)}"
            elif body == "Z":
                note = "watchdog test: restart"
                self.restart()
            elif head in "JFGA":
                note = "accepted"
            else:
                note = "unknown"
        except ValueError:
            note = "bad parameter"
        self.log(f"RX    /{body}" + (f"  ({note})" if note else ""))

    # ---- output ------------------------------------------------------------
    def tick(self):
        now = time.monotonic()
        due = [p for p in self.pending if p[0] <= now]
        self.pending = [p for p in self.pending if p[0] > now]
        for _, data in due:
            self.send(data)

        if self.ramp:
            # 0 -> 2700 -> 0 rpm over 30 s: crosses the 1600/2000 bar thresholds.
            phase = ((now - self.ramp_t0) % 30) / 15
            self.s["rpm"] = int(2700 * (phase if phase < 1 else 2 - phase)) // 10 * 10

        s = self.s
        s["maxtemp"] = max(s["maxtemp"], s["temp"])
        if s["stream"] and self.alive and now >= self.next_frame:
            self.next_frame = now + 1 / s["rate"]
            self.send(self.frame())
            self.frames += 1
        self.port.flush()

    def frame(self):
        s = self.s
        rpm, c1, c2 = s["rpm"], s["coil1"], s["coil2"]
        if self.jitter:
            rpm = max(0, rpm + random.randint(-20, 20)) if rpm else 0
            c1 = max(0, min(255, c1 + random.randint(-2, 2)))
            c2 = max(0, min(255, c2 + random.randint(-2, 2)))
        stream_volt = s["volts"]                  # firmware shows raw / 10 + 0.5
        b = [rpm >> 8 & 0xFF, rpm & 0xFF, s["tadv"], s["cadv"], s["mode"],
             stream_volt, s["temp"], c1, c2][:s["frame"]]
        return ("=" + "".join(f"{x:02X}" for x in b) + EOL).encode()


# ---- TUI ---------------------------------------------------------------------
def run_tui(scr, ign, lines, poll_control):
    curses.curs_set(0)
    scr.timeout(10)
    curses.use_default_colors()
    sel = 0

    def prompt(text):
        h, _ = scr.getmaxyx()
        curses.echo()
        curses.curs_set(1)
        scr.timeout(-1)
        scr.addstr(h - 1, 0, text.ljust(60))
        try:
            return scr.getstr(h - 1, len(text), 10).decode()
        finally:
            curses.noecho()
            curses.curs_set(0)
            scr.timeout(10)

    while True:
        r, _, _ = select.select([ign.port.fd], [], [], 0)
        if r:
            ign.feed(ign.port.read())
        poll_control(0)
        ign.tick()

        scr.erase()
        h, w = scr.getmaxyx()
        stream = "sending" if ign.s["stream"] and ign.alive else "off"
        flags = (f"{'NO POWER' if not ign.power else 'ONLINE' if ign.online else 'OFFLINE'}  ramp:{'on' if ign.ramp else 'off'}"
                 f"  jitter:{'on' if ign.jitter else 'off'}  adv:{'manual' if ign.manual else 'auto'}"
                 f"  stream:{stream}  TX {ign.tx_lines} lines ({ign.frames} frames)  RX {ign.rx_lines} lines")
        put(scr, 0, 0, f"P-Mag simulator  {ign.port.name}", curses.A_BOLD)
        put(scr, 1, 0, flags)
        for i, (key, label, *_rest) in enumerate(FIELDS):
            fmt = SPEC[key][6]
            attr = curses.A_REVERSE if i == sel else 0
            text = fmt(ign.s[key])
            if key in ign.flash and ign.flash[key] != ign.s[key]:
                text = f"{text}  /W: {ign.flash[key]}"          # the permanent value differs
            put(scr, 3 + i, 0, f" {label:<22}{text:<22}", attr)
        log_x = 46
        if w > log_x + 10:
            put(scr, 2, log_x, "Log", curses.A_BOLD)
            for i, text in enumerate(list(lines)[-(h - 4):]):
                put(scr, 3 + i, log_x, text[:w - log_x - 1])
        put(scr, h - 1, 0, "Up/Dn select  Lt/Rt change  [ ] x10  Enter type  space online  p power  r ramp  j jitter  q quit")
        scr.refresh()

        ch = scr.getch()
        if ch == -1:
            continue
        key, _, lo, hi, step, *_ = FIELDS[sel]
        if ch in (ord("q"), ord("Q")):
            return
        elif ch == curses.KEY_UP:
            sel = (sel - 1) % len(FIELDS)
        elif ch == curses.KEY_DOWN:
            sel = (sel + 1) % len(FIELDS)
        elif ch in (curses.KEY_LEFT, curses.KEY_RIGHT, ord("["), ord("]")):
            d = step * (10 if ch in (ord("["), ord("]")) else 1)
            d = -d if ch in (curses.KEY_LEFT, ord("[")) else d
            if key == "rpm":
                ign.ramp = False
            ign.s[key] = clamp(key, ign.s[key] + d)
        elif ch in (10, 13, curses.KEY_ENTER):
            text = prompt(f"{FIELDS[sel][1]} ({lo}..{hi}): ")
            try:
                if key == "volts":
                    ign.s[key] = clamp(key, round((float(text) - 0.5) * 10))
                else:
                    ign.s[key] = clamp(key, int(text))
                if key == "rpm":
                    ign.ramp = False
            except ValueError:
                pass
        elif ch == ord(" "):
            ign.online = not ign.online
            ign.log(f"key   {'ONLINE' if ign.online else 'OFFLINE: ignores everything, stream stopped'}")
        elif ch == ord("p"):
            ign.power = not ign.power
            ign.log("key   power on: " + ign.settings(ign.s) if ign.power else "key   power OFF")
        elif ch == ord("r"):
            ign.ramp = not ign.ramp
            ign.ramp_t0 = time.monotonic()
            ign.log(f"key   rpm ramp {'on' if ign.ramp else 'off'}")
        elif ch == ord("j"):
            ign.jitter = not ign.jitter
            ign.log(f"key   jitter {'on' if ign.jitter else 'off'}")


def put(scr, y, x, text, attr=0):
    h, w = scr.getmaxyx()
    if 0 <= y < h and x < w - 1:
        scr.addnstr(y, x, text, w - x - 1, attr)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?", help="serial device, e.g. /dev/cu.usbserial-1410")
    ap.add_argument("--pty", action="store_true", help="create a virtual serial port instead")
    ap.add_argument("--headless", action="store_true", help="no TUI, log to stdout")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE",
                    help="initial value, keys: " + " ".join(list(SPEC) + list(FLAGS)))
    ap.add_argument("--log", metavar="FILE", help="timestamped line log of both directions")
    ap.add_argument("--side", choices=["L", "R"], default="L", help="log prefix: L (LS/LR) or R (RS/RR)")
    ap.add_argument("--no-echo", action="store_true", help="don't echo commands back")
    ap.add_argument("--eol", choices=list(EOLS), default="cr",
                    help="line ending sent (default cr)")
    ap.add_argument("--control", metavar="FIFO", help="named pipe for key=value changes at run time")
    a = ap.parse_args()
    if not a.port and not a.pty:
        ap.error("give a serial port or --pty")

    global EOL
    EOL = EOLS[a.eol]
    port = Port(None if a.pty else a.port)
    lines = collections.deque(maxlen=200)
    t0 = time.monotonic()

    def log(text):
        line = f"{time.monotonic() - t0:7.2f} {text}"
        lines.append(line)
        if a.headless:
            print(line, flush=True)

    wire = open(a.log, "a") if a.log else None
    if wire:
        wire.write(f"# pmag_sim {a.side} on {port.name}, started {time.strftime('%Y-%m-%d %H:%M:%S')}, "
                   f"eol {a.eol}, echo {'off' if a.no_echo else 'on'}\n")
        wire.flush()
    ign = Ignition(port, log, wire, a.side, not a.no_echo)

    def apply(kv):
        k, _, v = kv.strip().partition("=")
        try:
            if k in FLAGS:
                on = int(v, 0) != 0
                setattr(ign, k, on)
                if k == "ramp":
                    ign.ramp_t0 = time.monotonic()
                msg = f"set {k}={int(on)}"
                if k == "power" and on:
                    msg += f" (runs on {ign.settings(ign.s)})"
            elif k in SPEC:
                ign.s[k] = clamp(k, round((float(v) - 0.5) * 10) if k == "volts" else int(v, 0))
                msg = f"set {k}={ign.s[k]}"
            else:
                return f"unknown key {k}"
        except ValueError:
            return f"bad value {kv.strip()!r}"
        log(msg)
        if wire:
            wire.write(f"# {time.monotonic() - ign.t0:8.3f} {msg}\n")
            wire.flush()
        return None

    for kv in a.set:
        err = apply(kv)
        if err:
            ap.error(err)
    ign.store()                            # the starting values are the permanent ones

    ctl = None
    if a.control:
        if not os.path.exists(a.control):
            os.mkfifo(a.control)
        ctl = os.open(a.control, os.O_RDWR | os.O_NONBLOCK)   # RDWR: no EOF when writers close
    ctl_buf = b""

    def poll_control(timeout):
        """Apply any key=value lines waiting in the control pipe."""
        nonlocal ctl_buf
        if ctl is None or not select.select([ctl], [], [], timeout)[0]:
            return
        ctl_buf += os.read(ctl, 256)
        while b"\n" in ctl_buf:
            cmd, ctl_buf = ctl_buf.split(b"\n", 1)
            if cmd.strip():
                err = apply(cmd.decode(errors="replace"))
                if err:
                    log(err)

    if a.pty:
        print(f"Virtual port: {port.name}", flush=True)
    if a.headless:
        log(f"listening on {port.name}")
        try:
            while True:
                r, _, _ = select.select([port.fd], [], [], 0.01)
                if port.fd in r:
                    ign.feed(port.read())
                poll_control(0)
                ign.tick()
        except KeyboardInterrupt:
            pass
    else:
        if a.pty:
            time.sleep(1.5)
        curses.wrapper(run_tui, ign, lines, poll_control)


if __name__ == "__main__":
    main()
