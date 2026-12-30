#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Automated TD bench test: Rigol DG902 Pro -> the unit's tach inputs (Core2 or CoreS3).

Sets rpm and phase on the generator and checks the unit's "TD:" log lines,
read over USB serial ("Log to USB serial" must be on, Setup page).
Manual: tools/td_bench.md (every test, its pass criteria, generator notes).

  ~/.platformio/penv/bin/python tools/td_bench.py --check     # links only
  ~/.platformio/penv/bin/python tools/td_bench.py             # all tests, ~5 min
  ~/.platformio/penv/bin/python tools/td_bench.py --drift     # plus the small rpm delta test
  ~/.platformio/penv/bin/python tools/td_bench.py --outputs   # only the output on/off test
  ~/.platformio/penv/bin/python tools/td_bench.py --waveform  # only skipped pulses and jitter
  ~/.platformio/penv/bin/python tools/td_bench.py --soak 90   # fixed 1800 rpm, 3 deg, 90 minutes
  ~/.platformio/penv/bin/python tools/td_bench.py --batch     # dropouts, sweeps, common rough idle (~10 min)
  ~/.platformio/penv/bin/python tools/td_bench.py --dropouts  # only the dropouts (~4 min)
  ~/.platformio/penv/bin/python tools/td_bench.py --magcheck  # only the mag check (~1 min)

What the script changes on the generator: the tests write frequency, phase, align phase,
output on/off, frequency coupling and, with --waveform / --batch, burst, phase modulation, sweep and sequence. Levels, load and waveform are written only when asked:
--levels HIGH,LOW (square, both channels, checked against --max-high before any output goes on),
--load, and --scpi for any other command. Commands are from Rigol's DG800 Pro/DG900 Pro
Programming Guide; every write is followed by an error-queue check.

  ~/.platformio/penv/bin/python tools/td_bench.py --levels 10,0 --load INF --set-only
  ~/.platformio/penv/bin/python tools/td_bench.py --scpi ':SOUR1:VOLT:HIGH?' --set-only

The main tests couple CH2's frequency to CH1 (ratio 1), so an rpm change no longer shifts
the channels' phase; rpm_differ and drift switch the coupling off while they run.

Without Align Phase the channels' relative phase is unknown, so each block
first zeroes the TD reading by moving the right channel's phase. That tests
how the reading responds to a known change, not the absolute zero. --aligned
and --waveform also read the absolute value after an Align Phase.

Rough idle and the dropouts play one table per channel as a sequence. The sequence commands are
only taken once :FUNC:SEQ:STAT? reads 1 on that channel, and the two sequences
start at a random offset, so an Align Phase follows; the table holds the 3 deg.

Opening the USB port restarts the unit, so the script waits for it to boot.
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
AVG_WAIT_S = 8.0    # the TD average has a 1 s time constant and a phase step can be 90 deg
ARMED = {"Ok", "Alarm"}
TD_RE = re.compile(r"^TD: ([\d.]+) L(-?\d+) R(-?\d+) TDA? (\S+) (\w+)")   # "TDA" in older firmware


def fold(deg):
    """Crank degrees into -90..90, the range the TD can show at 2 ppr."""
    return (deg + 90) % 180 - 90


class Generator:
    """The Rigol generator over SCPI. Writes through cmd() are checked against the error queue."""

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

    def drain(self):
        """Every queued error. -350 "Queue overflow" is how this generator reports a command it
        refuses in the current mode (one per command, e.g. a phase set during a sweep)."""
        out = []
        for _ in range(16):
            e = self.query(":SYST:ERR?")
            if e.startswith(("0", "+0")):
                break
            out.append(e)
        return out

    def cmd(self, c):
        stale = self.drain()        # left by an unchecked write (set_phase, set_freq, ...)
        if stale:
            print(f"  SCPI  before {c}: {stale}, from an earlier unchecked command", flush=True)
        self.s.sendall((c + "\n").encode())
        time.sleep(0.15)
        errs = self.drain()
        if errs:
            print(f"  SCPI  {c}: {errs}", flush=True)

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

    def scpi(self, c):
        """Any command: a query ('?' in the header) returns its reply, a write is error-checked."""
        if "?" in c.split()[0]:
            return self.query(c)
        self.cmd(c)
        return None

    def levels(self, ch):
        return {k: self.query(f":SOUR{ch}{k}?") for k in (":FUNC", ":VOLT:HIGH", ":VOLT:LOW")} | \
               {":OUTP:LOAD": self.query(f":OUTP{ch}:LOAD?")}

    def set_square(self, ch, high, low):
        """Square wave between low and high volts (low first when going down, high first when going up,
        so the pair never asks for an amplitude the generator refuses midway)."""
        self.cmd(f":SOUR{ch}:FUNC SQU")
        if high > float(self.query(f":SOUR{ch}:VOLT:HIGH?")):
            self.cmd(f":SOUR{ch}:VOLT:HIGH {high:.4f}")
            self.cmd(f":SOUR{ch}:VOLT:LOW {low:.4f}")
        else:
            self.cmd(f":SOUR{ch}:VOLT:LOW {low:.4f}")
            self.cmd(f":SOUR{ch}:VOLT:HIGH {high:.4f}")

    def set_load(self, ch, load):
        self.cmd(f":OUTP{ch}:LOAD {load}")


class UnitLog:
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
    def __init__(self, gen, log, left, right, couple=False):
        self.gen, self.log, self.left, self.right = gen, log, left, right
        self.sign = 1
        self.zero_phase = gen.phase(right)
        self.failed = 0
        self.couple, self.coupled = couple, False
        if couple:
            gen.cmd(":SOUR1:FREQ:COUP:MODE RAT")
            gen.cmd(":SOUR1:FREQ:COUP:RAT 1")

    def result(self, ok, text):
        print(f"  {'PASS' if ok else 'FAIL'}  {text}", flush=True)
        if not ok:
            self.failed += 1

    def rpm(self, left, right=None):
        g = self.gen
        if self.couple and right in (None, left):
            # Frequency coupling (CH2 = CH1 x 1) changes both at the same moment, so their phase
            # holds. Set one after the other they ran 0.1 s apart in frequency: a random shift.
            if not self.coupled:
                g.cmd(":SOUR1:FREQ:COUP:STAT ON")       # this also lines the phases up again
                self.coupled = True
            g.set_freq(1, left * PPR / 60)
            return
        if self.coupled:            # the ratio has only 3 decimals: 1801/1800 can't be coupled
            g.cmd(":SOUR1:FREQ:COUP:STAT OFF")
            self.coupled = False
        g.set_freq(self.left, left * PPR / 60)
        g.set_freq(self.right, (right if right is not None else left) * PPR / 60)

    def set_offset(self, deg):
        self.gen.set_phase(self.right, self.zero_phase + self.sign * 2 * deg)

    def read(self):
        """Settled TD reading in crank degrees: (deg or None, last record)."""
        recs = self.log.collect(AVG_WAIT_S)
        good = [r for r in recs if r["state"] in ARMED and r["deg"] is not None][-2:]
        last = recs[-1] if recs else None
        return (sum(r["deg"] for r in good) / len(good) if good else None), last

    def start_rpm(self, rpm):
        """Set rpm on both channels and wait until the TD is armed."""
        self.rpm(rpm)
        self.log.collect(1.5)     # a quick change can stay armed: don't take the old state
        if self.log.wait_state(ARMED, 10) is None:
            self.result(False, f"{rpm} rpm: TD never armed")
            return False
        return True

    def calibrate_sign(self):
        """Which way does a generator phase change move the reading?"""
        m0, _ = self.read()
        self.gen.set_phase(self.right, self.zero_phase + 20)      # 10 crank degrees
        m1, _ = self.read()
        if m0 is None or m1 is None:
            self.result(False, "phase direction: no TD reading")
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
                self.result(False, "zeroing: no TD reading")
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
        # Without frequency coupling the rpm change shifted the channels' phase and raised
        # the alarm before zero() corrected it; it has to clear (below 4 deg) before the test.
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
                self.result(False, "zeroing: no TD reading")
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

    def sweep(self):
        print("Acceleration: both channels sweeping together", flush=True)
        g = self.gen
        for label, up, hold in (("1000 rpm/s", 2.0, 2.0), ("4000 rpm/s", 0.5, 2.0)):
            g.set_phase(self.left, 0)       # refused (-350) once a sweep runs
            g.set_phase(self.right, 0)
            for ch in (1, 2):
                g.cmd(f":SOUR{ch}:SWE:SPAC LIN")
                g.cmd(f":SOUR{ch}:FREQ:STAR {700 * PPR / 60:.6f}")
                g.cmd(f":SOUR{ch}:FREQ:STOP {2700 * PPR / 60:.6f}")
                g.cmd(f":SOUR{ch}:SWE:TIME {up}")
                g.cmd(f":SOUR{ch}:SWE:RTIM {up}")
                g.cmd(f":SOUR{ch}:SWE:HTIM:STAR {hold}")
                g.cmd(f":SOUR{ch}:SWE:HTIM {hold}")
                g.cmd(f":SOUR{ch}:SWE:STAT ON")
            g.align()                       # the two sweeps start apart; this lines them up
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

    # Sequence playback: each channel plays its own table of pulses (0 = low, 1 = high).

    @staticmethod
    def render(rate, n, pulses):
        """A table of n points, high for each (rise time, width) in seconds."""
        out = bytearray(n)
        for rise, width in pulses:
            a, b = int(rise * rate), min(int((rise + width) * rate), n)
            if a < n:
                out[a:b] = b"\x01" * (b - a)
        return out

    def seq_upload(self, ch, data):
        g = self.gen
        step = 3000
        chunks = [data[i:i + step] for i in range(0, len(data), step)]
        g.s.settimeout(120)
        for i, c in enumerate(chunks):
            flag = "HEAD" if i == 0 else "END" if i == len(chunks) - 1 else "CONT"
            body = ",".join("32767" if v else "-32767" for v in c)
            g.s.sendall(f":SOUR{ch}:TRAC:DATA:DAC16 CODE,{flag},{body}\n".encode())
            g.query("*OPC?")          # one at a time, the generator is slow to take them
            if i % 100 == 0:
                print(f"  note  CH{ch}: chunk {i + 1} of {len(chunks)}", flush=True)
        g.s.settimeout(5)
        print(f"  note  CH{ch}: {len(data)} points sent, error queue {g.errors()}", flush=True)

    def seq_start(self, rate, left_table, right_table):
        """Play one table per channel, lined up by Align Phase. False if the generator refused."""
        g = self.gen
        g.s.settimeout(60)
        for ch in (1, 2):
            g.set_output(ch, False)
            # Slow to take effect; until STAT? reads 1 every :FUNC:SEQ command is refused
            # (the generator reports that as -350 "Queue overflow").
            g.s.sendall(f":SOUR{ch}:FUNC:SEQ:STAT ON\n".encode())
            for _ in range(40):
                time.sleep(0.3)
                if g.query(f":SOUR{ch}:FUNC:SEQ:STAT?") == "1":
                    break
            else:
                self.result(False, f"CH{ch} sequence mode didn't switch on")
                return False
        # Upload and apply one channel before the next: uploading both first left both
        # channels playing the second table.
        for ch, data in ((self.left, left_table), (self.right, right_table)):
            g.cmd(f":SOUR{ch}:FUNC:SEQ:TYPE LIST")
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:CLEAR")
            self.seq_upload(ch, data)
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:SRAT {rate}")
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:FILT STEP")
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:PER 1,1")
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:APPL")
            print(f"  note  CH{ch} step 1: length {g.query(f':SOUR{ch}:FUNC:SEQ:LIST:LENG? 1')}, "
                  f"wave {g.query(f':SOUR{ch}:FUNC:SEQ:LIST:WAVE? 1')}, "
                  f"rate {g.query(f':SOUR{ch}:FUNC:SEQ:LIST:SRAT?')}", flush=True)
        for ch in (1, 2):
            g.set_output(ch, True)
        # The two sequences start at a random offset (new on every output on); Align Phase
        # lines them up, after which the reading is the offset built into the tables.
        self.log.collect(2)
        g.cmd(":SOUR1:PHAS:SYNC")
        self.log.collect(3)
        if self.log.wait_state({"Ok"}, 15) is None:
            print("  note  no Ok state within 15 s after Align Phase", flush=True)
        return True

    def seq_stop(self):
        g = self.gen
        g.s.settimeout(60)
        for ch in (1, 2):
            g.cmd(f":SOUR{ch}:FUNC:SEQ:LIST:CLEAR")
            g.s.sendall(f":SOUR{ch}:FUNC:SEQ:STAT OFF\n".encode())
            time.sleep(1.5)
            g.errors()
        # Switching sequence mode on or off, on either channel, turns both outputs off.
        for ch in (1, 2):
            g.set_output(ch, True)
        g.s.settimeout(5)

    def dropouts(self):
        """One side's pulses stop for 0.2..1.5 s. The gaps are in the tables, so both channels
        stay lined up through them (switching an output off restarted it at a random phase).
        Each dropout has its own rpm section, so the TD lines show which one it is."""
        print("Dropouts in the tables, right 3 deg later (restart after 0.5 s, tach lost after 1 s)",
              flush=True)
        rate, lead, before, after = 20000, 6.0, 2.0, 5.0
        gaps = [(side, dur) for side in ("right", "left") for dur in (0.2, 0.4, 0.6, 0.9, 1.2, 1.5)]
        sections = [(1650, None, 0.0, lead)] + [(1680 + 30 * i, side, dur, before + dur + after)
                                                for i, (side, dur) in enumerate(gaps)]
        n = int(rate * sum(s[3] for s in sections))

        def table(name, offset_deg):
            pulses, t, start = [], 0.0, 0.0
            for rpm, side, dur, length in sections:
                p = 60 / (rpm * PPR)
                while t < start + length:
                    if not (side == name and start + before <= t < start + before + dur):
                        pulses.append((t + offset_deg / 180 * p, p / 2))
                    t += p          # runs on across sections: no short period at a boundary
                start += length
            return self.render(rate, n, pulses)

        try:
            if not self.seq_start(rate, table("left", 0), table("right", 3)):
                return
            recs = self.log.collect(n / rate + 15)      # every section seen whole at least once
            runs, k = [], None
            for idx, r in enumerate(recs):
                top = max(r["l"], r["r"])               # the side still running
                k = next((i for i, s in enumerate(sections) if abs(top - s[0]) <= 10), k)
                if runs and runs[-1][0] == k:
                    runs[-1][1].append(idx)
                else:
                    runs.append((k, [idx]))
            for i, (rpm, side, dur, _) in enumerate(sections):
                if side is None:
                    continue
                whole = [idxs for kk, idxs in runs if kk == i and idxs[0] > 0 and idxs[-1] < len(recs) - 1]
                if not whole:
                    self.result(False, f"{side} off {dur:.1f} s: section not seen whole")
                    continue
                lines = [recs[j] for j in whole[0]]
                seen = []
                for r in lines:
                    if not seen or seen[-1] != r["state"]:
                        seen.append(r["state"])
                end = [r["deg"] for r in lines[-2:] if r["deg"] is not None]
                mean = sum(end) / len(end) if end else None
                ok = "Alarm" not in seen and lines[-1]["state"] == "Ok" and mean is not None and abs(mean - 3.0) <= 0.5
                self.result(ok, f"{side} off {dur:.1f} s: {' > '.join(seen)}, then "
                            + (f"{mean:+.1f} deg" if mean is not None else "no reading"))
        except Exception:
            self.gen.resync()
            raise
        finally:
            self.seq_stop()
        self.log.collect(2)

    def rough_idle(self):
        """Same random pulse-to-pulse variation on both channels; right is 3 deg later.
        One 48 s table: each 8 s part has its own rpm, so the TD lines show which part it is."""
        print("Rough idle on both channels together (right set 3 deg later)", flush=True)
        import random
        g = self.gen
        rate, part_s = 10000, 8
        parts = [(1000, 0.0), (1040, 0.02), (1080, 0.05), (1120, 0.08), (1160, 0.12), (1200, 0.20)]
        n = rate * part_s * len(parts)

        def table(offset_deg):
            rnd = random.Random(1)      # the same variation on both channels
            pulses, t = [], 0.0
            for i, (rpm, spread) in enumerate(parts):
                end = (i + 1) * part_s
                while t < end:
                    p = 60 / (rpm * PPR) * (1 + spread * rnd.uniform(-1, 1))
                    pulses.append((t + offset_deg / 180 * p, p / 2))
                    t += p
            return self.render(rate, n, pulses)

        try:
            if not self.seq_start(rate, table(0), table(3)):
                return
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
            steady = [r["deg"] for r in recs if abs(r["l"] - parts[0][0]) <= 15 and r["deg"] is not None]
            self.result(bool(steady) and abs(sum(steady) / len(steady) - 3.0) <= 0.5,
                        f"steady part ({parts[0][0]} rpm, no variation) reads 3 deg: "
                        + (f"mean {sum(steady) / len(steady):+.2f}" if steady else "no reading"))
        except Exception:
            g.resync()
            raise
        finally:
            self.seq_stop()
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
                        event(f"Unit restarted (time went from {last_t:.3f} to {r['t']:.3f})")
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

    def magcheck(self):
        """One mag check: from both at 1800 rpm to L for about 0.5 s, R for 2 s,
        L for 2 s, back to both. A side switched off keeps sending tach pulses, and the rpm is 70
        lower whenever the key isn't on both. On an engine those pulses come about 17 crank deg
        earlier; here they come later, so the reading has the opposite sign (same size).
        Only the relative phase matters to the TD, so the right channel's phase stands in for
        whichever side is off. Records the TD lines only, no pass / fail."""
        RUN, CHECK, SHIFT = 1800, 1730, 17
        print(f"Mag check at {RUN} rpm (side off: pulse {SHIFT} deg later, {CHECK} rpm)", flush=True)
        if not self.start_rpm(RUN):
            return
        if not self.calibrate_sign() or not self.zero():
            return
        if self.log.wait_state({"Ok"}, 10) is None:
            self.result(False, "not Ok at 0 deg before the check")
            return
        self.log.collect(3)
        # (key position, reading with that side off, seconds); + = LEFT leads = right later = right off
        steps = (("BOTH", 0, 3), ("L", SHIFT, 0.5), ("R", -SHIFT, 2), ("L", SHIFT, 2), ("BOTH", 0, 12))
        t0 = time.time()
        recs = []
        for i, (name, deg, secs) in enumerate(steps):
            if deg:
                self.rpm(CHECK)
                self.set_offset(deg)
            else:
                self.set_offset(0)
                self.rpm(RUN)
            print(f"  {time.time() - t0:5.1f} s  key {name}", flush=True)
            got = self.log.collect(secs)
            for r in got:
                r["at"] = i
                print(f"          {r['t']:9.3f}  L{r['l']} R{r['r']}  "
                      f"{r['deg'] if r['deg'] is not None else '--':>6}  {r['state']}", flush=True)
            recs += got
        if not recs:
            print("  note  no TD lines during the mag check", flush=True)
            return
        degs = [r["deg"] for r in recs if r["deg"] is not None]
        alarms = [r for r in recs if r["state"] == "Alarm"]
        when = ", ".join(dict.fromkeys(f"key {steps[r['at']][0]}" for r in alarms))
        rpms = [v for r in recs for v in (r["l"], r["r"])]
        print(f"  note  {len(recs)} TD lines, reading {min(degs, default=0):+.1f}..{max(degs, default=0):+.1f}, "
              f"rpm {min(rpms)}..{max(rpms)}, states {sorted({r['state'] for r in recs})}, "
              f"alarm {'at ' + when if alarms else 'none'}", flush=True)

    def drift(self):
        print("Small rpm delta, 1800 / 1801 rpm (for information: 1 rpm slips 6 deg/s)", flush=True)
        self.rpm(1800, 1801)
        for r in self.log.collect(25):
            print(f"  {r['t']:9.3f}  L{r['l']} R{r['r']}  {r['deg'] if r['deg'] is not None else '--':>6}  {r['state']}")
        self.rpm(1800)


def find_port():
    ports = sorted(glob.glob("/dev/cu.usbserial-5C*"))
    if len(ports) != 1:
        sys.exit(f"Need exactly one Core2 port (/dev/cu.usbserial-5C*), found {ports}. Use --port (always for a CoreS3).")
    return ports[0]


def main():
    ap = argparse.ArgumentParser(description="Automated TD bench test")
    ap.add_argument("--ip", default="192.168.20.37")
    ap.add_argument("--scpi-port", type=int, default=5025)
    ap.add_argument("--port", help="the unit's USB serial port (default: the one Core2 found; a CoreS3 needs it)")
    ap.add_argument("--left-ch", type=int, choices=(1, 2), default=1, help="generator channel on the left tach")
    ap.add_argument("--check", action="store_true", help="only check both links; nothing is written")
    ap.add_argument("--aligned", action="store_true", help="read the absolute value after a panel Align Phase")
    ap.add_argument("--drift", action="store_true", help="also run the 1800 / 1801 rpm test")
    ap.add_argument("--outputs", action="store_true", help="only run the output on/off test")
    ap.add_argument("--waveform", action="store_true", help="only run skipped pulses and jitter")
    ap.add_argument("--batch", action="store_true", help="only run dropouts, sweeps and common rough idle")
    ap.add_argument("--soak", type=float, metavar="MIN", help="only run a soak test for MIN minutes")
    ap.add_argument("--rough", action="store_true", help="only run the common rough idle test")
    ap.add_argument("--dropouts", action="store_true", help="only run the dropout test")
    ap.add_argument("--magcheck", action="store_true", help="only run the mag check (~1 min)")
    ap.add_argument("--levels", metavar="HIGH,LOW", help="set both channels to a square wave HIGH..LOW volts")
    ap.add_argument("--max-high", type=float, default=10.0, metavar="V",
                    help="refuse --levels putting more than this on a high-Z input (default 10 V)")
    ap.add_argument("--load", help="output load on both channels: INF (high-Z, the default for tach inputs) or ohms")
    ap.add_argument("--scpi", action="append", default=[], metavar="CMD",
                    help="send any generator command (repeatable; queries print their reply)")
    ap.add_argument("--set-only", action="store_true",
                    help="apply --load / --levels / --scpi and stop (no unit needed)")
    args = ap.parse_args()
    lv = None
    if args.levels:
        try:
            lv = tuple(float(v) for v in args.levels.split(","))
            assert len(lv) == 2 and lv[0] > lv[1]
        except (ValueError, AssertionError):
            sys.exit("--levels needs HIGH,LOW in volts with HIGH > LOW, e.g. 12,0")
        if lv[0] > 10 or lv[1] < -10:
            sys.exit("--levels: the DG902 goes to +-10 V at most (high-Z); it clamps above that without an error")

    gen = Generator(args.ip, args.scpi_port)
    idn = gen.idn()
    print("Generator:", idn)
    if "DG902 Pro" not in idn:
        sys.exit("Not the expected generator; nothing was changed.")
    for c in args.scpi:
        r = gen.scpi(c)
        print(f"SCPI  {c}" + (f" -> {r}" if r is not None else ""), flush=True)
    if lv:
        # The levels are what the generator expects across its load setting. Into a high-Z tach input
        # the voltage is (R + 50) / R times that: 50 ohm doubles it (measured: 3 V set -> 6 V).
        for ch in (1, 2):
            r = float(args.load) if args.load and args.load.upper() not in ("INF", "INFINITY") \
                else (None if args.load else float(gen.query(f":OUTP{ch}:LOAD?")))
            k = 1.0 if r is None or r > 1e6 else (r + 50) / r
            if lv[0] * k > args.max_high or lv[1] * k < -1.0:
                sys.exit(f"--levels {lv[0]},{lv[1]} with CH{ch} load {r or 'INF'} ohm puts {lv[0] * k:.2f} / "
                         f"{lv[1] * k:.2f} V on a high-Z input: outside {args.max_high} V high / -1 V low "
                         "(raise --max-high if meant); nothing was changed.")
    if lv or args.load:
        outs = {ch: gen.output(ch) for ch in (1, 2)}
        for ch in (1, 2):       # outputs off while the load and levels change
            gen.set_output(ch, False)
        for ch in (1, 2):
            if args.load:
                gen.set_load(ch, args.load)
            if lv:
                gen.set_square(ch, *lv)
            print(f"CH{ch} now:", gen.levels(ch), flush=True)
        if lv and any(abs(float(gen.query(f":SOUR{ch}:VOLT:HIGH?")) - lv[0]) > 0.01 or
                      abs(float(gen.query(f":SOUR{ch}:VOLT:LOW?")) - lv[1]) > 0.01 for ch in (1, 2)):
            sys.exit("Levels not as asked (see above): outputs left off.")
        for ch, on in outs.items():
            gen.set_output(ch, on)
    if args.set_only:
        print("Generator set; error queue:", gen.errors())
        return

    port = args.port or find_port()
    print("Unit:", port, "(restarting, waiting for TD: lines)", flush=True)
    log = UnitLog(port)
    first = log.collect(10)
    fw = [l for l in log.other if l.startswith("Firmware")]
    print("Unit firmware:", fw[-1] if fw else "not seen")
    if not first:
        sys.exit('No TD: lines. Is "Log to USB serial" on (Setup page) and a tach signal connected?')
    print("Latest:", first[-1])
    if args.check:
        print("Links OK; nothing was written.")
        return

    right = 3 - args.left_ch
    start = {ch: (gen.freq(ch), gen.phase(ch), gen.output(ch)) for ch in (1, 2)}
    special = args.waveform or args.batch or args.rough or args.dropouts
    coup_keys = [":FREQ:COUP:MODE", ":FREQ:COUP:RAT", ":FREQ:COUP:STAT"]
    coup = {k: gen.query(f":SOUR1{k}?") for k in coup_keys}
    # Coupling only in the main tests; burst, sweep and sequence set each channel on its own.
    bench = Bench(gen, log, args.left_ch, right, couple=not special)
    wave_keys = [":BURS:STAT", ":BURS:NCYC", ":BURS:INT:PER", ":BURS:MODE",
                 ":PM:STAT", ":PM:DEV", ":PM:INT:FREQ", ":PM:INT:FUNC", ":PM:SOUR"]
    sweep_keys = [":SWE:SPAC", ":SWE:TIME", ":SWE:RTIM", ":SWE:HTIM:STAR", ":SWE:HTIM", ":FREQ:STAR", ":FREQ:STOP"]
    level_keys = [":FUNC", ":VOLT", ":VOLT:OFFS"]
    def snapshot():
        return {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in level_keys} for ch in (1, 2)}
    levels = snapshot() if special else None
    wave = {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in wave_keys} for ch in (1, 2)} if special else None
    sweep = {ch: {k: gen.query(f":SOUR{ch}{k}?") for k in sweep_keys} for ch in (1, 2)} if special else None
    try:
        if args.outputs:
            bench.outputs()
            return
        if args.magcheck:
            bench.magcheck()
            return
        if args.waveform:
            bench.waveform()
            return
        if args.soak:
            bench.soak(args.soak)
            return
        if args.rough or args.dropouts:
            test = bench.rough_idle if args.rough else bench.dropouts
            try:
                test()
            except Exception as e:
                bench.result(False, f"{test.__name__} stopped: {e!r}")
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
            sys.exit("TD not armed: stopping")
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
        for ch in (1, 2):           # off first, or setting CH1 would set CH2 too
            gen.cmd(f":SOUR{ch}:FREQ:COUP:STAT OFF")
        gen.cmd(f":SOUR1:FREQ:COUP:MODE {coup[':FREQ:COUP:MODE']}")
        gen.cmd(f":SOUR1:FREQ:COUP:RAT {coup[':FREQ:COUP:RAT']}")
        for ch, (hz, deg, out) in start.items():
            gen.set_freq(ch, hz)
            gen.set_phase(ch, deg)
            gen.set_output(ch, out)
        if coup[":FREQ:COUP:STAT"] == "1":
            gen.cmd(":SOUR1:FREQ:COUP:STAT ON")
        print("Generator frequency, phase, outputs and coupling restored; error queue:", gen.errors())
        print("ALL PASSED" if not bench.failed else f"{bench.failed} FAILED")

    sys.exit(1 if bench.failed else 0)


if __name__ == "__main__":
    main()
