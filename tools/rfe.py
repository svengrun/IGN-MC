#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""RF Explorer (6G Combo PLUS) over USB: record sweeps, compare two recordings.

  PY=~/.platformio/penv/bin/python                      (needs pyserial)
  $PY tools/rfe.py info                                 model, firmware, current range
  $PY tools/rfe.py sweep com logs/bench/reva/rf-com-buck-off.csv
  $PY tools/rfe.py sweep com logs/bench/reva/rf-com-buck-on.csv
  $PY tools/rfe.py compare logs/bench/reva/rf-com-buck-off.csv logs/bench/reva/rf-com-buck-on.csv

Bands: com, nav, gs (left connector), gps (right connector), or START-STOP in MHz, e.g. 88-108.
Sends only: ask for the settings (C0), set the range (C2-F), choose the connector (CM), trace mode Normal while
recording (C+, put back after it: Max Hold would spoil the average). The range stays changed. The input stage
(attenuator / LNA) stays as set on the analyzer: use the same one for all recordings.
Never connect the input to a wire of the unit; on an antenna cable nobody may transmit (30 dBm at most).
Protocol: github.com/RFExplorer/RFExplorer-for-.NET/wiki/RF-Explorer-UART-API-interface-specification
"""
import argparse, csv, glob, math, sys, time

BANDS = {"com": (118.0, 137.0), "nav": (108.0, 118.0), "gs": (328.0, 336.0), "gps": (1565.0, 1586.0)}
KNOWN = ("BG04SAQU", "BG04SIEP", "BG04SO8O")     # the RS-232 adapters on this bench
CONFIG = ("start_khz", "step_hz", "top", "bottom", "points", "exp", "mode", "min_khz", "max_khz", "span_khz",
          "rbw_khz", "offset_db", "calc")


class RfeError(Exception):
    pass


class Parser:
    """Splits the byte stream into text lines and sweeps (binary, framed by their point count)."""

    def __init__(self):
        self.b = bytearray()

    def feed(self, data):
        self.b += data
        out = []
        while self.b:
            if self.b[0] == 0x24 and len(self.b) > 1 and self.b[1] in b"Ssz":       # $S / $s / $z
                kind, head = self.b[1], 4 if self.b[1] == 0x7A else 3
                if len(self.b) < head:
                    break
                n = {0x53: self.b[2], 0x73: (self.b[2] + 1) * 16}.get(kind) if kind != 0x7A else self.b[2] << 8 | self.b[3]
                if len(self.b) < head + n + 2:
                    break
                if bytes(self.b[head + n:head + n + 2]) == b"\r\n":
                    out.append(("sweep", [-x / 2 for x in self.b[head:head + n]]))
                    del self.b[:head + n + 2]
                else:
                    del self.b[:1]                                                  # joined mid-sweep
                continue
            if self.b[0] == 0x24 and len(self.b) == 1:
                break
            i = self.b.find(b"\r\n")
            j = self.b.find(b"$", 1)
            if i >= 0 and (j < 0 or i < j):
                text = self.b[:i].decode("latin-1")         # a sweep broken off for a reply can stand before it
                out.append(("line", text[max(text.find("#C2-"), 0):]))
                del self.b[:i + 2]
            elif j > 0 and self.b[0] != 0x23:
                del self.b[:j]
            else:
                break
        return out


class Rfe:
    def __init__(self, port, baud):
        import serial
        self.s = serial.Serial(port, baud, timeout=0.05)
        self.p, self.model, self.cfg = Parser(), None, None
        self.ask()

    def send(self, body):
        self.s.write(bytes([0x23, len(body) + 2]) + body)

    def read(self):
        """Sweeps received since the last call; settings lines update self.cfg."""
        out = []
        for kind, v in self.p.feed(self.s.read(4096)):
            if kind == "sweep":
                out.append(v)
            elif v.startswith("#C2-M:"):
                self.model = v[6:]
            elif v.startswith("#C2-F:"):
                f = [x.strip() for x in v[6:].split(",")]
                try:
                    self.cfg = dict(zip(CONFIG, map(int, f)))
                except ValueError:
                    pass
        return out

    def ask(self, secs=6.0):
        """Ask for the settings (again every 2 s) and wait for them. Commands that change something get no reply of
        their own when nothing changes, so they are sent first and this follows."""
        self.cfg, end, again = None, time.monotonic() + secs, 0.0
        while time.monotonic() < end:
            if time.monotonic() >= again:
                self.send(b"C0")
                again = time.monotonic() + 2
            self.read()
            if self.cfg:
                return self.cfg
        raise RfeError("no answer from the analyzer (switched on? 500 kbps set in its menu?)")

    def set_range(self, lo, hi, top, bottom):
        for _ in range(2):
            c = self.cfg
            if c["min_khz"] <= lo * 1000 and hi * 1000 <= c["max_khz"]:
                break
            self.send(b"CM" + bytes([0 if c["exp"] else 1]))
            time.sleep(1.5)
            self.ask()
        else:
            raise RfeError(f"{lo}..{hi} MHz isn't in either connector's range")
        want = b"C2-F:%07d,%07d,%04d,%04d" % (round(lo * 1000), round(hi * 1000), top, bottom)
        self.send(want)
        time.sleep(0.5)
        c = self.ask()
        end = time.monotonic() + 6
        while abs(c["start_khz"] - lo * 1000) > 100 or abs(self.stop_khz(c) - hi * 1000) > 300:
            if time.monotonic() > end:
                raise RfeError(f"the analyzer kept {c['start_khz'] / 1000:.3f}..{self.stop_khz(c) / 1000:.3f} MHz")
            c = self.ask()
        return c

    @staticmethod
    def stop_khz(c):
        return c["start_khz"] + c["step_hz"] * (c["points"] - 1) / 1000


def find_port():
    ports = [p for p in glob.glob("/dev/cu.*") if any(k in p for k in ("SLAB", "usbserial", "wchusb"))
             and not any(k in p for k in KNOWN)]
    if len(ports) != 1:
        raise RfeError(f"analyzer's port not clear: {ports or 'none found'}; give --port")
    return ports[0]


def band(text):
    if text in BANDS:
        return BANDS[text]
    try:
        lo, hi = map(float, text.split("-"))
        if 0 < lo < hi:
            return lo, hi
    except ValueError:
        pass
    raise RfeError(f"band '{text}': use {', '.join(BANDS)} or START-STOP in MHz")


def db_mean(v):
    return 10 * math.log10(sum(10 ** (x / 10) for x in v) / len(v))


def sweep(rfe, a):
    lo, hi = band(a.band)
    before = rfe.cfg.get("calc", 0)
    try:
        if before:
            rfe.send(b"C+\0")                # no reply of its own
            time.sleep(0.5)
            if rfe.ask().get("calc", 0):
                raise RfeError("trace mode didn't go to Normal")
        record(rfe, a, rfe.set_range(lo, hi, a.top, a.bottom))
    finally:
        if before:
            rfe.send(b"C+" + bytes([before]))
            time.sleep(0.3)


def record(rfe, a, c):
    side = "right" if c["exp"] else "left"
    print(f"{side} connector (as the analyzer reports it), {c['points']} points, RBW {c.get('rbw_khz', '?')} kHz")
    end = time.monotonic() + 1
    while time.monotonic() < end:           # sweeps from before the change
        rfe.read()
    got, end = [], time.monotonic() + a.secs
    while time.monotonic() < end:
        got += [s for s in rfe.read() if len(s) == c["points"]]
    if len(got) < 3:
        raise RfeError(f"only {len(got)} sweeps in {a.secs:.0f} s")
    f = [(c["start_khz"] + i * c["step_hz"] / 1000) / 1000 for i in range(c["points"])]
    mean = [db_mean(col) for col in zip(*got)]
    peak = [max(col) for col in zip(*got)]
    with open(a.file, "w", newline="") as h:
        h.write(f"# {rfe.model} {side} RBW {c.get('rbw_khz')} kHz, {len(got)} sweeps, input stage as set on the analyzer\n")
        w = csv.writer(h)
        w.writerow(("mhz", "mean_dbm", "max_dbm"))
        w.writerows((f"{x:.4f}", f"{m:.2f}", f"{p:.1f}") for x, m, p in zip(f, mean, peak))
    i = max(range(len(mean)), key=mean.__getitem__)
    print(f"{len(got)} sweeps: median {sorted(mean)[len(mean) // 2]:.1f} dBm, strongest {mean[i]:.1f} dBm at {f[i]:.3f} MHz -> {a.file}")


def load(path):
    with open(path) as h:
        head = h.readline().strip("# \n")
        return head, [tuple(map(float, r.values())) for r in csv.DictReader(h)]


def compare(a):
    (h1, r1), (h2, r2) = load(a.first), load(a.second)
    if len(r1) != len(r2) or any(abs(x[0] - y[0]) > 0.02 for x, y in zip(r1, r2)):
        raise RfeError("the two recordings don't have the same range and points")
    if h1.split(" kHz")[0] != h2.split(" kHz")[0]:
        print(f"NOTE: different settings:\n  {h1}\n  {h2}")
    d = [(y[1] - x[1], x[0], x[1], y[1]) for x, y in zip(r1, r2)]
    s = sorted(x[0] for x in d)
    print(f"second minus first: median {s[len(s) // 2]:+.1f} dB, {sum(x >= a.db for x in s)} of {len(s)} points up by {a.db:g} dB or more")
    left, shown = sorted(d, reverse=True), []
    for x in left:
        if x[0] < a.db or len(shown) == 8:
            break
        if all(abs(x[1] - y[1]) > (r1[-1][0] - r1[0][0]) / 50 for y in shown):
            shown.append(x)
            print(f"  {x[1]:9.3f} MHz  {x[2]:7.1f} -> {x[3]:7.1f} dBm  ({x[0]:+.1f} dB)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port"); ap.add_argument("--baud", type=int, default=500000)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("info")
    p = sub.add_parser("sweep"); p.add_argument("band"); p.add_argument("file")
    p.add_argument("--secs", type=float, default=15); p.add_argument("--top", type=int, default=-40)
    p.add_argument("--bottom", type=int, default=-120)
    p = sub.add_parser("compare"); p.add_argument("first"); p.add_argument("second")
    p.add_argument("--db", type=float, default=6)
    a = ap.parse_args()
    try:
        if a.cmd == "compare":
            return compare(a)
        rfe = Rfe(a.port or find_port(), a.baud)
        if a.cmd == "sweep":
            return sweep(rfe, a)
        c = rfe.cfg
        print(f"model {rfe.model}; {c['start_khz'] / 1000:.3f}..{rfe.stop_khz(c) / 1000:.3f} MHz, {c['points']} points, "
              f"RBW {c.get('rbw_khz')} kHz; this connector {c['min_khz'] / 1000:g}..{c['max_khz'] / 1000:g} MHz, second module {'on' if c['exp'] else 'off'}, "
              f"trace mode {('Normal', 'Max', 'Average', 'Overwrite', 'Max Hold')[c.get('calc', 0)]}")
    except (RfeError, OSError) as e:
        sys.exit(f"rfe.py: {e}")


if __name__ == "__main__":
    main()
