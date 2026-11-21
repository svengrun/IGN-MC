#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Automated TDA bench test: Rigol DG902 Pro -> Core2 tach inputs.

Sets rpm and phase on the generator and checks the Core2's "TD:" log lines,
read over USB serial ("Log to USB serial" must be on, Setup page).

  ~/.platformio/penv/bin/python tools/tda_bench.py --check     # links only
  ~/.platformio/penv/bin/python tools/tda_bench.py             # all tests, ~5 min
  ~/.platformio/penv/bin/python tools/tda_bench.py --drift     # plus the small rpm delta test
  ~/.platformio/penv/bin/python tools/tda_bench.py --outputs   # only the output on/off test
  ~/.platformio/penv/bin/python tools/tda_bench.py --waveform  # only skipped pulses and jitter
  ~/.platformio/penv/bin/python tools/tda_bench.py --soak 90   # fixed 1800 rpm, 3 deg, 90 minutes
  ~/.platformio/penv/bin/python tools/tda_bench.py --batch     # dropouts, sweeps, common rough idle (~10 min)

Rules (user's choice): frequency, phase, align phase, output on/off and, with
--waveform / --batch, burst, phase modulation, sweep and sequence are written, never
voltages, offset or load. Commands are from Rigol's DG800 Pro/DG900 Pro
Programming Guide.

Without Align Phase the channels' relative phase is unknown, so each block
first zeroes the TDA reading by moving the right channel's phase. That tests
how the reading responds to a known change, not the absolute zero. --aligned
and --waveform also read the absolute value after an Align Phase.

Opening the USB port restarts the Core2, so the script waits for it to boot.
Rpm to Hz at 2 ppr: rpm x 2 / 60. 1 crank degree = 2 generator degrees.
"""
import argparse
import glob
import re
import socket
import sys
import time

import serial

PPR = 2
DEG_TOL = 0.5       # crank degrees
RPM_TOL = 0.01      # fraction
AVG_WAIT_S = 8.0    # the TDA average has a 1 s time constant and a phase step can be 90 deg
ARMED = {"Ok", "Alarm"}
TD_RE = re.compile(r"^TD: ([\d.]+) L(-?\d+) R(-?\d+) TDA (\S+) (\w+)")


def fold(deg):
    """Crank degrees into -90..90, the range the TDA can show at 2 ppr."""
    return (deg + 90) % 180 - 90


class Generator:
    """Only frequency, phase and output on/off can be written, on purpose."""

    def __init__(self, ip, port):
        self.s = socket.create_connection((ip, port), timeout=3)
        self.s.settimeout(2)

    def query(self, q):
        self.s.sendall((q + "\n").encode())
        return self.s.recv(4096).decode(errors="replace").strip()

    def idn(self):
        return self.query("*IDN?")

    def errors(self):
        return self.query(":SYST:ERR?")

    def freq(self, ch):
        return float(self.query(f":SOUR{ch}:FREQ?"))

    def phase(self, ch):
        return float(self.query(f":SOUR{ch}:PHAS?"))

    def set_freq(self, ch, hz):
        self.s.sendall(f":SOUR{ch}:FREQ {hz:.6f}\n".encode())
        time.sleep(0.1)

    def cmd(self, c):
        self.s.sendall((c + "\n").encode())
        time.sleep(0.15)
        e = self.query(":SYST:ERR?")
        if not e.startswith(("0", "+0")):
            print(f"  SCPI  {c}: {e}", flush=True)

    def align(self):
        self.cmd(":SOUR1:PHAS:SYNC")

    def resync(self):
        """After a timeout a late reply would be taken for the next one: drop it."""
        self.s.settimeout(1)
        try:
            while self.s.recv(65536):
                pass
        except socket.timeout:
            pass
        self.s.settimeout(5)

    def output(self, ch):
        return self.query(f":OUTP{ch}?") == "1"

    def set_output(self, ch, on):
        self.s.sendall(f":OUTP{ch} {'ON' if on else 'OFF'}\n".encode())
        time.sleep(0.1)

    def set_phase(self, ch, deg):
        self.s.sendall(f":SOUR{ch}:PHAS {deg % 360:.3f}\n".encode())
        time.sleep(0.1)


class Core2Log:
    """The TD: lines arriving on USB serial."""

    def __init__(self, port):
        self.ser = serial.Serial()
        self.ser.port = port
        self.ser.baudrate = 115200
        self.ser.timeout = 0.1
        self.ser.dtr = False
        self.ser.rts = False
        self.ser.open()
        self.buf = b""
        self.other = []     # non-TD lines, for the startup check

    def collect(self, seconds):
        """All TD lines arriving in the next `seconds`."""
        out = []
        end = time.time() + seconds
        while time.time() < end:
            self.buf += self.ser.read(512)
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                m = TD_RE.match(line)
                if not m:
                    self.other.append(line)
                    continue
                deg = None if m[4] == "--" else float(m[4])
                out.append({"t": float(m[1]), "l": int(m[2]), "r": int(m[3]), "deg": deg, "state": m[5]})
        return out

    def wait_state(self, states, timeout):
        """Seconds until one of `states` shows up, or None."""
        start = time.time()
        while time.time() - start < timeout:
            for rec in self.collect(0.25):
                if rec["state"] in states:
                    return time.time() - start
        return None


class Bench:
    def __init__(self, gen, log, left, right):
        self.gen, self.log, self.left, self.right = gen, log, left, right
        self.sign = 1
        self.zero_phase = gen.phase(right)
        self.failed = 0

    def result(self, ok, text):
        print(f"  {'PASS' if ok else 'FAIL'}  {text}", flush=True)
        if not ok:
            self.failed += 1

    def rpm(self, left, right=None):
        self.gen.set_freq(self.left, left * PPR / 60)
        self.gen.set_freq(self.right, (right if right is not None else left) * PPR / 60)

    def set_offset(self, deg):
        self.gen.set_phase(self.right, self.zero_phase + self.sign * 2 * deg)

    def read(self):
        """Settled TDA reading in crank degrees: (deg or None, last record)."""
        recs = self.log.collect(AVG_WAIT_S)
        good = [r for r in recs if r["state"] in ARMED and r["deg"] is not None][-2:]
        last = recs[-1] if recs else None
        return (sum(r["deg"] for r in good) / len(good) if good else None), last

    def start_rpm(self, rpm):
        """Set rpm on both channels and wait until the TDA is armed."""
        self.rpm(rpm)
        self.log.collect(1.5)     # a quick change can stay armed: don't take the old state
        if self.log.wait_state(ARMED, 10) is None:
            self.result(False, f"{rpm} rpm: TDA never armed")
            return False
        return True

    def calibrate_sign(self):
        """Which way does a generator phase change move the reading?"""
        m0, _ = self.read()
        self.gen.set_phase(self.right, self.zero_phase + 20)      # 10 crank degrees
        m1, _ = self.read()
        if m0 is None or m1 is None:
            self.result(False, "phase direction: no TDA reading")
            return False
        d = fold(m1 - m0)
        self.sign = 1 if d > 0 else -1
        self.result(abs(abs(d) - 10) <= DEG_TOL, f"generator +20 deg moved the reading {d:+.2f} deg (want 10 either way)")
        print(f"  note  a positive phase on CH{self.right} reads as "
              f"{'LEFT' if self.sign > 0 else 'RIGHT'} leading. Check that against which side is wired to it.")
        self.gen.set_phase(self.right, self.zero_phase)
        return abs(abs(d) - 10) <= 2 * DEG_TOL

    def zero(self):
        """Move the right channel's phase until the reading is about 0."""
        for _ in range(2):
            m, _rec = self.read()
            if m is None:
                self.result(False, "zeroing: no TDA reading")
                return False
            self.zero_phase = (self.zero_phase - self.sign * 2 * m) % 360
            self.gen.set_phase(self.right, self.zero_phase)
        return True

    def accuracy(self, rpms, offsets):
        for rpm in rpms:
            print(f"Accuracy at {rpm} rpm", flush=True)
            if not self.start_rpm(rpm) or not self.zero():
                continue
            for off in offsets:
                self.set_offset(off)
                m, rec = self.read()
                if m is None or rec is None:
                    self.result(False, f"{off:+g} deg: no reading")
                    continue
                self.result(abs(m - off) <= DEG_TOL, f"{off:+g} deg: read {m:+.2f}")
            if rec:
                ok = all(abs(rec[k] - rpm) <= rpm * RPM_TOL for k in "lr")
                self.result(ok, f"rpm reads L{rec['l']} R{rec['r']}")

    def arming(self):
        print("Arming threshold (450 rpm)", flush=True)
        self.rpm(460)
        self.result(self.log.wait_state(ARMED, 10) is not None, "armed at 460 rpm")
        self.rpm(440)
        self.result(self.log.wait_state({"Low"}, 6) is not None, "off at 440 rpm")

    def alarm(self):
        print("Alarm at 1800 rpm (above 6 deg for 2 s, clears below 4 deg)", flush=True)
        if not self.start_rpm(1800) or not self.zero():
            return
        # The rpm change can shift the generator's channel phase and raise the alarm
        # before zero() corrects it; it has to clear (below 4 deg) before the test.
        if self.log.wait_state({"Ok"}, 10) is None:
            self.result(False, "alarm didn't clear at 0 deg before the test")
            return
        self.set_offset(4.5)
        self.log.collect(5)
        self.set_offset(5.5)
        self.result(self.log.wait_state({"Alarm"}, 6) is None, "no alarm at 5.5 deg")
        self.set_offset(7)
        t = self.log.wait_state({"Alarm"}, 10)
        self.result(t is not None, f"alarm at 7 deg after {t:.1f} s" if t is not None else "alarm at 7 deg: none")
        self.set_offset(5)
        recs = self.log.collect(6)
        self.result(bool(recs) and all(r["state"] == "Alarm" for r in recs), "alarm holds at 5 deg")
        self.set_offset(3)
        self.result(self.log.wait_state({"Ok"}, 10) is not None, "alarm clears at 3 deg")
        self.set_offset(0)

    def rpm_differ(self):
        print("Left / right rpm differ", flush=True)
        self.rpm(1800, 2100)
        self.result(self.log.wait_state({"RpmDiffer"}, 6) is not None, "1800 / 2100 rpm shows RpmDiffer")
        self.rpm(1800)

    def outputs(self):
        print("Output off / on at 1800 rpm (tach lost, no signal, recovery)", flush=True)
        if not self.start_rpm(1800):
            return
        for ch, name, want in ((self.right, "RIGHT", "RightLost"), (self.left, "LEFT", "LeftLost")):
            self.gen.set_output(ch, False)
            t = self.log.wait_state({want}, 4)
            self.result(t is not None, f"{name} output off: {want}" + (f" after {t:.1f} s" if t is not None else ""))
            recs = self.log.collect(2.5)
            key = "r" if ch == self.right else "l"
            self.result(bool(recs) and recs[-1][key] == 0, f"{name} rpm reads {recs[-1][key] if recs else '?'}")
            self.gen.set_output(ch, True)
            t = self.log.wait_state(ARMED, 8)
            self.result(t is not None, f"{name} output on: armed again" + (f" after {t:.1f} s" if t is not None else ""))
        self.gen.set_output(self.left, False)
        self.gen.set_output(self.right, False)
        t = self.log.wait_state({"NoSignal"}, 4)
        self.result(t is not None, "both outputs off: NoSignal" + (f" after {t:.1f} s" if t is not None else ""))
        self.gen.set_output(self.left, True)
        self.gen.set_output(self.right, True)
        t = self.log.wait_state(ARMED, 8)
        self.result(t is not None, "both outputs on: armed again" + (f" after {t:.1f} s" if t is not None else ""))

    def absolute(self):
        self.gen.set_phase(self.left, 0)
        self.gen.set_phase(self.right, 0)
        self.gen.align()
        m, _ = self.read()
        print(f"  note  reading after Align Phase with both phases 0: "
              f"{'none' if m is None else format(m, '+.2f')} deg", flush=True)

    def observe(self, seconds=10):
        """Let the change settle, then return the armed readings and the states seen."""
        self.log.collect(3)
        recs = self.log.collect(seconds)
        return [r["deg"] for r in recs if r["state"] in ARMED and r["deg"] is not None], [r["state"] for r in recs]

    def steer(self, ch, deg):
        """Move channel ch's phase so the reading changes by deg crank degrees."""
        direction = self.sign if ch == self.right else -self.sign
        self.phases[ch] = (self.phases[ch] + direction * 2 * deg) % 360
        self.gen.set_phase(ch, self.phases[ch])

    def zero_with(self, ch):
        """Zero the reading by moving channel ch, the one without burst or modulation."""
        for _ in range(2):
            m, _rec = self.read()
            if m is None:
                self.result(False, "zeroing: no TDA reading")
                return False
            self.steer(ch, -m)
        return True

    def burst(self, ch, name, cycles, gaps, period):
        """Missing pulses on ch. The other channel steers the reading to 0, then +-5 deg."""
        g = self.gen
        other = self.left if ch == self.right else self.right
        hz = g.freq(ch)
        g.cmd(f":SOUR{ch}:BURS:MODE TRIG")
        g.cmd(f":SOUR{ch}:BURS:NCYC {cycles}")
        g.cmd(f":SOUR{ch}:BURS:INT:PER {(cycles + gaps) * period:.9f}")
        g.cmd(f":SOUR{ch}:BURS:STAT ON")
        self.log.collect(3)
        print(f"  {name}: {gaps} of every {cycles + gaps} pulses missing", flush=True)
        if self.zero_with(ch=other):
            at = 0
            for off in (0, 5, -5, 0):
                self.steer(other, off - at)
                at = off
                m, rec = self.read()
                self.result(m is not None and abs(m - off) <= DEG_TOL,
                            f"{off:+g} deg: read {'none' if m is None else format(m, '+.2f')}"
                            f", state {rec['state'] if rec else '?'}")
        g.cmd(f":SOUR{ch}:BURS:STAT OFF")
        g.set_freq(ch, hz)      # after burst off the channel stays silent until its frequency is set again
        self.log.collect(3)

    def jitter(self, func, fm, devs):
        """Phase jitter on the right channel, the left one holds the reading near 0."""
        g, ch = self.gen, self.right
        g.cmd(f":SOUR{ch}:PM:SOUR INT")
        g.cmd(f":SOUR{ch}:PM:INT:FUNC {func}")
        g.cmd(f":SOUR{ch}:PM:INT:FREQ {fm}")
        g.cmd(f":SOUR{ch}:PM:DEV 0")
        g.cmd(f":SOUR{ch}:PM:STAT ON")
        self.log.collect(3)
        if not self.zero_with(self.left):
            g.cmd(f":SOUR{ch}:PM:STAT OFF")
            return
        base, _ = self.observe()
        print(f"  note  {func} at deviation 0 reads {sum(base) / len(base) if base else 0:+.2f}", flush=True)
        for deg in devs:
            g.cmd(f":SOUR{ch}:PM:DEV {deg}")
            degs, states = self.observe()
            armed = 100 * len(degs) // max(len(states), 1)
            if degs:
                print(f"  {func:4s} +-{deg / 2:g} crank deg: armed {armed:3d} %, mean {sum(degs) / len(degs):+.2f}, "
                      f"spread {max(degs) - min(degs):.1f}, states {sorted(set(states))}", flush=True)
            else:
                print(f"  {func:4s} +-{deg / 2:g} crank deg: armed   0 %, states {sorted(set(states))}", flush=True)
        g.cmd(f":SOUR{ch}:PM:STAT OFF")
        self.log.collect(3)

    def waveform(self):
        print("Skipped pulses and jitter at 1800 rpm", flush=True)
        if not self.start_rpm(1800):
            return
        self.absolute()
        if not self.calibrate_sign():
            return
        self.phases = {c: self.gen.phase(c) for c in (self.left, self.right)}
        period = 1 / (1800 * PPR / 60)
        for ch, name in ((self.left, "left"), (self.right, "right")):
            self.burst(ch, name, 31, 1, period)
            self.burst(ch, name, 3, 1, period)
        print("Jitter on the right channel only (for information)", flush=True)
        self.jitter("SIN", 13.7, (2, 10, 30, 60, 90))
        self.jitter("NOIS", 13.7, (2, 10, 20, 30))

    def dropouts(self):
        print("Short dropouts at 1800 rpm (restart after 0.5 s, tach lost after 1 s)", flush=True)
        if not self.start_rpm(1800):
            return
        self.gen.set_phase(self.left, 0)
        self.gen.set_phase(self.right, 0)
        self.gen.align()
        self.log.collect(8)
        for ch, name in ((self.right, "right"), (self.left, "left")):
            for dur in (0.2, 0.4, 0.6, 0.9, 1.2, 1.5):
                self.gen.set_output(ch, False)
                t0 = time.time()
                recs = self.log.collect(max(dur - 0.1, 0))
                self.gen.set_output(ch, True)
                recs += self.log.collect(max(0.0, 6 - (time.time() - t0)))
                seen = []
                for r in recs:
                    if not seen or seen[-1] != r["state"]:
                        seen.append(r["state"])
                ok = bool(recs) and "Alarm" not in seen and recs[-1]["state"] == "Ok"
                self.result(ok, f"{name} off {dur:.1f} s: {' > '.join(seen)}")

    def sweep(self):
        print("Acceleration: both channels sweeping together", flush=True)
        g = self.gen
        for label, up, hold in (("1000 rpm/s", 2.0, 2.0), ("4000 rpm/s", 0.5, 2.0)):
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:SWE:SPAC LIN")
                g.cmd(f":SOUR{ch}:FREQ:STAR {700 * PPR / 60:.6f}")
                g.cmd(f":SOUR{ch}:FREQ:STOP {2700 * PPR / 60:.6f}")
                g.cmd(f":SOUR{ch}:SWE:TIME {up}")
                g.cmd(f":SOUR{ch}:SWE:RTIM {up}")
                g.cmd(f":SOUR{ch}:SWE:HTIM:STAR {hold}")
                g.cmd(f":SOUR{ch}:SWE:HTIM {hold}")
                g.cmd(f":SOUR{ch}:SWE:STAT ON")
            g.set_phase(self.left, 0)
            g.set_phase(self.right, 0)
            g.align()
            self.log.collect(4)
            recs = self.log.collect(36)
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:SWE:STAT OFF")
            self.log.collect(3)
            degs = [r["deg"] for r in recs if r["deg"] is not None]
            states = sorted({r["state"] for r in recs})
            rpms = [r["l"] for r in recs]
            armed = 100 * len(degs) // max(len(recs), 1)
            text = f"{label}: rpm {min(rpms) if rpms else 0}..{max(rpms) if rpms else 0}, armed {armed} %, states {states}"
            if degs:
                text += f", reading {min(degs):+.1f}..{max(degs):+.1f}"
            self.result(bool(degs) and "Alarm" not in states and max(abs(d) for d in degs) <= 1.0, text)

    def rough_idle(self):
        """Same random pulse-to-pulse variation on both channels; right is 3 deg later.
        One 48 s table: each 8 s part has its own rpm, so the TD lines show which part it is."""
        print("Rough idle on both channels together (right set 3 deg later)", flush=True)
        import random
        g = self.gen
        rate, part_s = 10000, 8
        parts = [(1000, 0.0), (1040, 0.02), (1080, 0.05), (1120, 0.08), (1160, 0.12), (1200, 0.20)]

        def table(offset_deg):
            rnd = random.Random(1)      # the same variation on both channels
            n = rate * part_s * len(parts)
            out = bytearray(n)
            t = 0.0
            for i, (rpm, spread) in enumerate(parts):
                end = (i + 1) * part_s
                while t < end:
                    p = 60 / (rpm * PPR) * (1 + spread * rnd.uniform(-1, 1))
                    rise = t + offset_deg / 180 * p
                    a, b = int(rise * rate), min(int((rise + p / 2) * rate), n)
                    if a < n:
                        out[a:b] = b"\x01" * (b - a)
                    t += p
            return out

        def upload(ch, data):
            step = 3000
            chunks = [data[i:i + step] for i in range(0, len(data), step)]
            g.s.settimeout(120)
            for i, c in enumerate(chunks):
                flag = "HEAD" if i == 0 else "END" if i == len(chunks) - 1 else "CONT"
                body = ",".join("32767" if v else "-32767" for v in c)
                g.s.sendall(f":SOUR{ch}:TRAC:DATA:DAC16 CODE,{flag},{body}\n".encode())
                g.query("*OPC?")          # one at a time, the generator is slow to take them
                if i % 40 == 0:
                    print(f"  note  CH{ch}: chunk {i + 1} of {len(chunks)}", flush=True)
            g.s.settimeout(5)
            print(f"  note  CH{ch}: {len(data)} points sent, error queue {g.errors()}", flush=True)

        g.s.settimeout(60)              # switching sequence mode on takes the generator a while
        try:
            g.cmd(f":SOUR{self.left}:FUNC:SEQ:STAT ON")
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:CLE")
            upload(self.left, table(0))
            upload(self.right, table(3))
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:SRAT {rate}")
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:FILT STEP")
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:PER 1,1")
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:APPL")
                print(f"  note  CH{ch} step 1: length {g.query(f':SOUR{ch}:FUNC:SEQ:LIST:LENG? 1')}, "
                      f"wave {g.query(f':SOUR{ch}:FUNC:SEQ:LIST:WAVE? 1')}", flush=True)
            self.log.collect(4)
            recs = self.log.collect(120)
            rates = [g.query(f":SOUR{ch}:FUNC:SEQ:LIST:SRAT?") for ch in (1, 2)]
            print(f"  note  sample rates {rates}, {len(recs)} TD lines, "
                  f"L rpm {sorted({r['l'] for r in recs})[:12]}, states {sorted({r['state'] for r in recs})}", flush=True)
            self.result(any(abs(r["l"] - rpm) <= 15 for r in recs for rpm, _ in parts), "TD lines match the table's rpm")
            print(f"  {'part':>4} {'spread':>7} {'lines':>5} {'armed':>6} {'mean':>7} {'range':>14}  states", flush=True)
            for rpm, spread in parts:
                group = [r for r in recs if abs(r["l"] - rpm) <= 15]
                degs = [r["deg"] for r in group if r["deg"] is not None]
                armed = 100 * len(degs) // max(len(group), 1)
                mean = f"{sum(degs) / len(degs):+.2f}" if degs else "--"
                rng = f"{min(degs):+.1f}..{max(degs):+.1f}" if degs else "--"
                print(f"  {rpm:>4} {spread * 100:>6.0f}% {len(group):>5} {armed:>5}% {mean:>7} {rng:>14}  "
                      f"{sorted({r['state'] for r in group})}", flush=True)
        except Exception:
            g.resync()
            raise
        finally:
            g.s.settimeout(60)
            g.cmd(f":SOUR{self.left}:FUNC:SEQ:STAT OFF")
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:CLE")
            g.s.settimeout(5)
        self.log.collect(2)

    def soak(self, minutes):
        """Fixed rpm and offset; reports every state change, stall or reading out of range."""
        print(f"Soak: 1800 rpm, 3 deg, {minutes:g} minutes", flush=True)
        if not self.start_rpm(1800):
            return
        self.gen.set_phase(self.left, 0)
        self.gen.set_phase(self.right, 0)
        self.gen.align()
        self.zero_phase = 0
        if not self.calibrate_sign():
            return
        self.set_offset(3)
        self.log.collect(10)
        start = time.time()
        end = start + minutes * 60
        lines, events, bad_states, stalls = 0, 0, 0, 0
        deg_min, deg_max, rpm_min, rpm_max = 999.0, -999.0, 99999, 0
        last_t = last_state = None
        next_report = start + 600

        def event(text):
            nonlocal events
            events += 1
            if events <= 200:
                print(f"  {(time.time() - start) / 60:7.1f} min  {text}", flush=True)

        while time.time() < end:
            recs = self.log.collect(5)
            if not recs:
                event("no TD lines for 5 s")
                stalls += 1
            for r in recs:
                lines += 1
                if last_t is not None:
                    gap = r["t"] - last_t
                    if gap < 0:
                        event(f"Core2 restarted (time went from {last_t:.3f} to {r['t']:.3f})")
                        stalls += 1
                    elif gap > 1.5:
                        event(f"gap of {gap:.3f} s between TD lines")
                        stalls += 1
                last_t = r["t"]
                if r["state"] != last_state:
                    if last_state is not None or r["state"] != "Ok":
                        event(f"state {last_state} > {r['state']} ({r})")
                    last_state = r["state"]
                if r["state"] != "Ok":
                    bad_states += 1
                if r["deg"] is not None:
                    deg_min, deg_max = min(deg_min, r["deg"]), max(deg_max, r["deg"])
                    if abs(r["deg"] - 3) > DEG_TOL:
                        event(f"reading {r['deg']:+.1f}")
                rpm_min, rpm_max = min(rpm_min, r["l"], r["r"]), max(rpm_max, r["l"], r["r"])
            if time.time() >= next_report:
                next_report += 600
                print(f"  {(time.time() - start) / 60:7.1f} min  {lines} lines, reading {deg_min:+.1f}..{deg_max:+.1f}, "
                      f"rpm {rpm_min}..{rpm_max}, events {events}", flush=True)
        print(f"  {lines} TD lines in {(time.time() - start) / 60:.1f} min, reading {deg_min:+.1f}..{deg_max:+.1f}, "
              f"rpm {rpm_min}..{rpm_max}, {events} events", flush=True)
        self.result(bad_states == 0, f"state Ok throughout ({bad_states} lines not Ok)")
        self.result(stalls == 0, f"no stalls or restarts ({stalls})")
        self.result(deg_max - 3 <= DEG_TOL and 3 - deg_min <= DEG_TOL, "reading stayed within 0.5 deg of 3")

    def drift(self):
        print("Small rpm delta, 1800 / 1801 rpm (for information: 1 rpm slips 6 deg/s)", flush=True)
        self.rpm(1800, 1801)
        for r in self.log.collect(25):
            print(f"  {r['t']:9.3f}  L{r['l']} R{r['r']}  {r['deg'] if r['deg'] is not None else '--':>6}  {r['state']}")
        self.rpm(1800)


def find_port():
    ports = sorted(glob.glob("/dev/cu.usbserial-5C*"))
    if len(ports) != 1:
        sys.exit(f"Need exactly one Core2 port, found {ports}. Use --port.")
    return ports[0]


def main():
    ap = argparse.ArgumentParser(description="Automated TDA bench test")
    ap.add_argument("--ip", default="192.168.20.35")
    ap.add_argument("--scpi-port", type=int, default=5025)
    ap.add_argument("--port", help="Core2 USB serial port")
    ap.add_argument("--left-ch", type=int, choices=(1, 2), default=1, help="generator channel on the left tach")
    ap.add_argument("--check", action="store_true", help="only check both links; nothing is written")
    ap.add_argument("--aligned", action="store_true", help="read the absolute value after a panel Align Phase")
    ap.add_argument("--drift", action="store_true", help="also run the 1800 / 1801 rpm test")
    ap.add_argument("--outputs", action="store_true", help="only run the output on/off test")
    ap.add_argument("--waveform", action="store_true", help="only run skipped pulses and jitter")
    ap.add_argument("--batch", action="store_true", help="only run dropouts, sweeps and common rough idle")
    ap.add_argument("--soak", type=float, metavar="MIN", help="only run a soak test for MIN minutes")
    ap.add_argument("--rough", action="store_true", help="only run the common rough idle test")
    args = ap.parse_args()

    gen = Generator(args.ip, args.scpi_port)
    idn = gen.idn()
    print("Generator:", idn)
    if "DG902 Pro" not in idn:
        sys.exit("Not the expected generator; nothing was changed.")

    port = args.port or find_port()
    print("Core2:", port, "(restarting, waiting for TD: lines)", flush=True)
    log = Core2Log(port)
    first = log.collect(10)
    fw = [l for l in log.other if l.startswith("Firmware")]
    print("Core2 firmware:", fw[-1] if fw else "not seen")
    if not first:
        sys.exit('No TD: lines. Is "Log to USB serial" on (Setup page) and a tach signal connected?')
    print("Latest:", first[-1])
    if args.check:
        print("Links OK; nothing was written.")
        return

    right = 3 - args.left_ch
    start = {ch: (gen.freq(ch), gen.phase(ch), gen.output(ch)) for ch in (1, 2)}
    bench = Bench(gen, log, args.left_ch, right)
    wave_keys = [":BURS:STAT", ":BURS:NCYC", ":BURS:INT:PER", ":BURS:MODE",
                 ":PM:STAT", ":PM:DEV", ":PM:INT:FREQ", ":PM:INT:FUNC", ":PM:SOUR"]
    sweep_keys = [":SWE:SPAC", ":SWE:TIME", ":SWE:RTIM", ":SWE:HTIM:STAR", ":SWE:HTIM", ":FREQ:STAR", ":FREQ:STOP"]
    level_keys = [":FUNC", ":VOLT", ":VOLT:OFFS"]
    def snapshot():
        return {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in level_keys} for ch in (1, 2)}
    special = args.waveform or args.batch or args.rough
    levels = snapshot() if special else None
    wave = {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in wave_keys} for ch in (1, 2)} if special else None
    sweep = {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in sweep_keys} for ch in (1, 2)} if special else None
    try:
        if args.outputs:
            bench.outputs()
            return
        if args.waveform:
            bench.waveform()
            return
        if args.soak:
            bench.soak(args.soak)
            return
        if args.rough:
            try:
                bench.rough_idle()
            except Exception as e:
                bench.result(False, f"rough_idle stopped: {e!r}")
            return
        if args.batch:
            for test in (bench.dropouts, bench.sweep, bench.rough_idle):
                try:
                    test()
                except Exception as e:
                    bench.result(False, f"{test.__name__} stopped: {e!r}")
            return
        print("Phase direction at 1800 rpm", flush=True)
        if not bench.start_rpm(1800):
            sys.exit("TDA not armed: stopping")
        if args.aligned:
            bench.absolute()
        if not bench.calibrate_sign():
            sys.exit("The phase change didn't move the reading as expected: stopping")
        bench.accuracy([500, 900, 1800, 2400, 2800], [0, 2, -2, 5, -5])
        bench.arming()
        bench.alarm()
        bench.rpm_differ()
        bench.outputs()
        if args.drift:
            bench.drift()
    finally:
        if wave:
            for ch, vals in wave.items():
                gen.cmd(f":SOUR{ch}:BURS:STAT OFF")
                gen.cmd(f":SOUR{ch}:PM:STAT OFF")
                gen.cmd(f":SOUR{ch}:SWE:STAT OFF")
                for k, v in sweep[ch].items():
                    gen.cmd(f":SOUR{ch}{k} {v}")
                gen.cmd(f":SOUR{ch}:BURS:MODE {vals[':BURS:MODE']}")
                gen.cmd(f":SOUR{ch}:BURS:NCYC {int(float(vals[':BURS:NCYC']))}")
                gen.cmd(f":SOUR{ch}:BURS:INT:PER {vals[':BURS:INT:PER']}")
                gen.cmd(f":SOUR{ch}:PM:SOUR {vals[':PM:SOUR']}")
                gen.cmd(f":SOUR{ch}:PM:INT:FUNC {vals[':PM:INT:FUNC']}")
                gen.cmd(f":SOUR{ch}:PM:INT:FREQ {vals[':PM:INT:FREQ']}")
                gen.cmd(f":SOUR{ch}:PM:DEV {vals[':PM:DEV']}")
                if vals[":BURS:STAT"] == "1":
                    gen.cmd(f":SOUR{ch}:BURS:STAT ON")
                if vals[":PM:STAT"] == "1":
                    gen.cmd(f":SOUR{ch}:PM:STAT ON")
            print("Levels and waveform unchanged:", snapshot() == levels)
        for ch, (hz, deg, out) in start.items():
            gen.set_freq(ch, hz)
            gen.set_phase(ch, deg)
            gen.set_output(ch, out)
        print("Generator frequency, phase and outputs restored; error queue:", gen.errors())
        print("ALL PASSED" if not bench.failed else f"{bench.failed} FAILED")

    sys.exit(1 if bench.failed else 0)


if __name__ == "__main__":
    main()
