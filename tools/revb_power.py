#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rev B adapter power tests: DP932A on the two power inputs, the unit watched over Wi-Fi. Manual: tools/revb_power.md.

  python3 tools/revb_power.py --psu-ip 192.168.20.x --unit-ip 192.168.20.y onoff
  python3 tools/revb_power.py ... diode-or
  python3 tools/revb_power.py ... backup
  python3 tools/revb_power.py ... dips [--backup]
  python3 tools/revb_power.py ... crank crank.csv [--backup]
  python3 tools/revb_power.py ... calibrate --port /dev/cu.usbserial-... [--meter]
  python3 tools/revb_power.py ... all          # onoff, diode-or, backup, dips (not crank / calibrate)

Wiring: DP932A CH1 -> DA-15 pin 5 (primary), CH2 -> pin 11 (backup), negatives -> pin 13. The unit's USB
must be UNPLUGGED (USB power would keep it running), except for `calibrate`. Wi-Fi in client mode on the
LAN; --unit-ip is its address.

How the unit is watched:
- Powered: the DP932A's current (running ~0.07..0.2 A; off: microamps). --idle-a sets the line between.
- Running and restarts: /api/state answers; /api/log's byte position starts over at 0 after every restart and a
  "PW: ... Start: reset ..." line comes first. A restart is counted from either.
Pass criteria (figures with tolerances):
- onoff: off point at the DA-15 5.8..7.2 V, on point above it by >= 0.4 V and <= 8.0 V (estimate), no chatter
  hovering 50 mV above (stays on) and below (stays off) the off point.
- diode-or: the higher input carries >= 80 % of the current; pulling the carrying input: no restart.
- backup: runs on CH2 alone, bus reading within -1.0..+0.2 V of the input (input diode drop, wide tolerance).
- dips / crank: the unit runs 30 s after every dip (rode through, or one clean restart); none stuck off.
  With --backup (CH2 held at 12.5 V) no dip may restart it.
"""
import argparse
import json
import os
import re
import sys
import threading
import time
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import psu as P             # noqa: E402  (tools/psu.py)

OFF_WINDOW = (5.8, 7.2)
ON_MAX = 8.0
MIN_HYST = 0.4
DIP_DEPTHS = (7.0, 6.5, 6.0, 5.5, 5.0, 4.5, 4.0, 3.5, 3.0, 0.0)
DIP_HOLDS = (0.2, 0.5, 2.0)
BACKUP_V = 12.5


class Unit:
    """Polls the unit's web API in a thread: alive or not, restarts, new log lines."""

    def __init__(self, ip, poll=0.3, timeout=1.0):
        self.ip, self.poll, self.timeout = ip, poll, timeout
        self.lock = threading.Lock()
        self.alive = False
        self.state = {}
        self.pos = None             # /api/log byte position
        self.restarts = []          # times (monotonic)
        self.lines = []             # (time, line)
        self.last_ok = 0.0
        self.stop = False
        self.t = threading.Thread(target=self._run, daemon=True)
        self.t.start()

    def _get(self, path):
        req = urllib.request.Request(f"http://{self.ip}{path}")
        with urllib.request.urlopen(req, timeout=self.timeout) as r:
            return r.read(), r.headers

    def _run(self):
        while not self.stop:
            now = time.monotonic()
            try:
                body, _ = self._get("/api/state")
                st = json.loads(body)
                with self.lock:
                    self.alive, self.state, self.last_ok = True, st, now
                self._log(now)
            except Exception:
                with self.lock:
                    self.alive = False
            time.sleep(self.poll)

    def _log(self, now):
        start = self.pos or 0
        body, hdr = self._get(f"/api/log?from={start}")
        nxt = int(hdr.get("X-Next", start + len(body)))
        text = body.decode(errors="replace")
        restarted = self.pos is not None and nxt < self.pos
        new = [l for l in text.splitlines() if l.strip()]
        if any(re.match(r"PW: [\d.]+ Start: reset", l) for l in new) and self.pos is not None:
            restarted = True
        with self.lock:
            if restarted and (not self.restarts or now - self.restarts[-1] > 5):
                self.restarts.append(now)
            self.pos = nxt
            self.lines += [(now, l) for l in new]

    def restarts_since(self, t):
        with self.lock:
            return [r for r in self.restarts if r >= t]

    def wait_alive(self, secs, since=None):
        """True once /api/state answers; with `since` only an answer after that time counts (alive is the last
        poll's result, which can be from before a dip that switched the unit off)."""
        end = time.monotonic() + secs
        while time.monotonic() < end:
            with self.lock:
                ok = self.alive and (since is None or self.last_ok >= since)
            if ok:
                return True
            time.sleep(0.2)
        return False

    def bus(self, since, secs=25):
        """Bus voltage from the first PW: log line (one every 10 s) that arrived after `since`; None if there is none.
        /api/state doesn't have it."""
        end = time.monotonic() + secs
        while True:
            with self.lock:
                for t, line in self.lines:
                    m = re.match(r"PW: [\d.]+ .*\bbus ([\d.]+) V", line) if t >= since else None
                    if m:
                        return float(m.group(1))
            if time.monotonic() >= end:
                return None
            time.sleep(0.2)


class Bench:
    def __init__(self, args):
        self.args = args
        self.s = P.DP932A(P.Link(args.psu_ip, args.psu_port))
        idn = self.s.query("*IDN?")
        if "DP932A" not in idn:
            sys.exit(f"Not a DP932A: {idn!r}; nothing was changed")
        self.s.safe_check()
        self.unit = Unit(args.unit_ip) if args.unit_ip else None
        self.failed = 0
        self.results = []
        self.t0 = time.monotonic()
        os.makedirs(args.logdir, exist_ok=True)
        self.logf = open(os.path.join(args.logdir, time.strftime("revb-power-%Y%m%d-%H%M%S.log")), "w")
        self.say(f"PSU {idn}; unit {args.unit_ip or 'not watched (no --unit-ip)'}")
        P.Guard(self.s, ["CH1", "CH2"], args.leave_on)

    def say(self, msg):
        line = f"{time.monotonic() - self.t0:8.2f}  {msg}"
        print(line, flush=True)
        self.logf.write(line + "\n")
        self.logf.flush()

    def result(self, ok, name, detail):
        if ok is None:
            tag = "INFO"
        else:
            tag = "PASS" if ok else "FAIL"
            self.failed += 0 if ok else 1
        self.results.append((tag, name, detail))
        self.say(f"{tag}  {name}: {detail}")

    # --- supply helpers ---------------------------------------------------------------------------------------
    def setv(self, ch, v):
        P.vcheck(ch, v, self.args.vmax)
        self.s.set(ch, v, self.args.amps)

    def amps(self, *chs):
        return sum(self.s.meas(ch)[1] for ch in chs)

    def unstick(self, *chs, secs=40):
        """With a light load the DP932A can go on showing its current limit for up to ~20 s after switching on (seen
        with a rev B board: 50.3 mA shown, 1 mA real, voltage steady). Wait until it lets go."""
        end = time.monotonic() + secs
        while any(abs(self.s.meas(ch)[1] - self.args.amps) < 0.001 for ch in chs):
            if time.monotonic() > end:
                self.say("   current reading stuck at the limit: the shares below aren't usable")
                return
            time.sleep(0.5)

    def powered(self, *chs):
        return self.amps(*chs) > self.args.idle_a

    def start(self, ch1=None, ch2=None, wait=True):
        """Set inputs (None = off) and wait for the unit to run."""
        for ch, v in (("CH1", ch1), ("CH2", ch2)):
            if v is None:
                self.s.output(ch, False)
            else:
                self.setv(ch, v)
                self.s.output(ch, True)
        if wait and self.unit:
            if not self.unit.wait_alive(40):
                raise P.PsuError("unit not answering on Wi-Fi 40 s after power on")
            time.sleep(1)

    def all_off(self, settle=3):
        self.s.output("CH1", False)
        self.s.output("CH2", False)
        time.sleep(settle)

    # --- tests --------------------------------------------------------------------------------------------------
    def find_points(self, ch, other_off=True):
        """Ramp one input down until the unit is off, then up until it is on: (off V, on V) at the supply."""
        a = self.args
        other = "CH2" if ch == "CH1" else "CH1"
        if other_off:
            self.start(**{ch.lower(): 9.0, other.lower(): None})
            if not self.unit:                   # nothing to wait for: let the supply's reading catch up
                time.sleep(3)
                self.unstick(ch)
        if not self.powered(ch):
            raise P.PsuError(f"unit not drawing current at 9 V on {ch}")
        log = P.Logger(os.path.join(a.logdir, time.strftime(f"revb-onoff-{ch}-%H%M%S.csv")), [ch])
        off = on = None
        v = 9.0
        while v > 4.0:
            v = round(v - a.step, 3)
            self.s.set_volts(ch, v)
            time.sleep(a.dwell)
            vals = log.row(self.s, f"down {v:.3f}")
            if vals[1] < a.idle_a:
                off = vals[0]
                break
        if off is None:
            raise P.PsuError(f"{ch}: still drawing current at 4 V")
        time.sleep(2)
        while v < 9.0:
            v = round(v + a.step, 3)
            self.s.set_volts(ch, v)
            time.sleep(a.dwell)
            vals = log.row(self.s, f"up {v:.3f}")
            if vals[1] > a.idle_a:
                on = vals[0]
                break
        log.summary()
        if on is None:
            raise P.PsuError(f"{ch}: no current up to 9 V")
        return off, on, log

    def hover(self, ch, v, secs, expect_on):
        """Hold v: count current switches (chatter) and restarts."""
        self.s.set_volts(ch, v)
        time.sleep(1)
        t1, changes, last = time.monotonic(), 0, None
        while time.monotonic() - t1 < secs:
            p = self.powered(ch)
            if last is not None and p != last:
                changes += 1
            last = p
            time.sleep(0.2)
        rs = len(self.unit.restarts_since(t1)) if self.unit else None
        ok = changes == 0 and last == expect_on and (rs in (None, 0) or not expect_on)
        return ok, f"{v:.2f} V {secs:.0f} s: {'on' if last else 'off'}, {changes} switches" + \
            (f", {rs} restarts" if rs is not None else "")

    def test_onoff(self):
        self.say("== on / off points, primary (CH1) then backup (CH2)")
        for ch in ("CH1", "CH2"):
            off, on, _ = self.find_points(ch)
            self.result(OFF_WINDOW[0] <= off <= OFF_WINDOW[1], f"{ch} off point", f"{off:.3f} V (window {OFF_WINDOW})")
            self.result(on - off >= MIN_HYST and on <= ON_MAX, f"{ch} on point",
                        f"{on:.3f} V, hysteresis {on - off:.3f} V (>= {MIN_HYST}, on <= {ON_MAX})")
            # Hover just above the off point, coming down from above: stays on. Then just below: stays off.
            self.s.set_volts(ch, 9.0)
            if self.unit and not self.unit.wait_alive(40):
                raise P.PsuError(f"{ch}: unit not back on Wi-Fi at 9 V")
            time.sleep(4)                       # its start-up seen before the hover counts restarts
            # Approach in small steps: one step 9 -> off + 0.05 V switched the board off (3 of 3), a
            # slow approach never did (supply undershoot, presumably).
            for k in range(10, 0, -1):
                self.s.set_volts(ch, off + 0.05 + 0.02 * k)
                time.sleep(0.8 if k == 10 else 0.3)
            ok, d = self.hover(ch, off + 0.05, self.args.hover, True)
            self.result(ok, f"{ch} hover above off", d)
            ok, d = self.hover(ch, off - 0.05, self.args.hover, False)
            self.result(ok, f"{ch} hover below off", d)
            self.all_off()

    def test_diode_or(self):
        self.say("== diode-OR: the higher input carries the current; pulling the carrying input")
        self.start(ch1=12.0, ch2=13.0)
        time.sleep(2)
        for hi, lo, vh, vl in (("CH2", "CH1", 13.0, 12.0), ("CH1", "CH2", 13.0, 12.0)):
            self.setv(hi, vh); self.setv(lo, vl); time.sleep(2)
            self.unstick(hi, lo)
            ah, al = self.s.meas(hi)[1], self.s.meas(lo)[1]
            share = ah / (ah + al) if ah + al > 0 else 0
            self.result(share >= 0.8, f"{hi} {vh} V vs {lo} {vl} V", f"{hi} carries {share * 100:.0f} % "
                        f"({ah:.3f} / {al:.3f} A)")
        self.say("   set the screen to full brightness and Wi-Fi on for full load (no API for it)")
        for pulled, keep in (("CH1", "CH2"), ("CH2", "CH1")):
            self.setv(pulled, 12.5); self.setv(keep, 12.0); time.sleep(2)
            log = P.Logger(None, ["CH1", "CH2"])
            t1 = time.monotonic()
            log.sample_for(self.s, 1, 0.2, "before")
            self.s.output(pulled, False)
            log.sample_for(self.s, 3, 0.2, f"{pulled} pulled")
            self.s.output(pulled, True)
            log.sample_for(self.s, 3, 0.2, "back")
            time.sleep(3)
            rs = len(self.unit.restarts_since(t1)) if self.unit else None
            ki = 1 if keep == "CH2" else 0           # CH1, CH2 columns
            during = [r[2][3 * ki + 1] for r in log.rows if r[1] == f"{pulled} pulled"]
            took = min(during) if during else 0.0
            self.result(rs == 0 if rs is not None else None, f"pull {pulled} (carrying) at full load",
                        f"restarts {rs if rs is not None else 'not watched'}; {keep} carried >= {took:.3f} A while pulled")
        self.all_off()

    def test_backup(self):
        self.say("== backup only, then both inputs off")
        self.start(ch1=None, ch2=BACKUP_V)
        t0 = time.monotonic()        # only bus readings from here on (the unit is up on CH2)
        time.sleep(12)
        bus = self.unit.bus(t0) if self.unit else None
        a = self.amps("CH2")
        if bus is None:
            self.result(None, "backup only", f"CH2 {a:.3f} A; bus not read ("
                        + ("no PW: line from the unit" if self.unit else "no --unit-ip") + ")")
        else:
            self.result(BACKUP_V - 1.0 <= bus <= BACKUP_V + 0.2 and a > self.args.idle_a, "backup only",
                        f"runs on CH2 ({a:.3f} A), bus {bus:.1f} V for {BACKUP_V} V in")
        self.all_off(5)
        on = self.powered("CH1", "CH2") or (self.unit.alive if self.unit else False)
        self.result(not on, "both off", "unit off" if not on else "still powered / answering")

    def dip(self, base, low, hold, backup):
        """One dip on CH1 from base; returns (lowest V seen, restarts, alive after)."""
        self.setv("CH1", base)
        time.sleep(1)
        t1 = time.monotonic()
        self.s.set_volts("CH1", low)
        lows = []
        end = time.monotonic() + hold
        while time.monotonic() < end:
            lows.append(self.s.meas("CH1")[0])
            time.sleep(0.05)
        self.s.set_volts("CH1", base)
        lowest = min(lows) if lows else None
        fresh = time.monotonic() + 1.5          # past one poll timeout: an answer after this saw the dip
        time.sleep(1.5)
        alive = self.unit.wait_alive(30, since=fresh) if self.unit else self.powered("CH1", "CH2")
        time.sleep(2)
        rs = len(self.unit.restarts_since(t1)) if self.unit else None
        return lowest, rs, alive

    def test_dips(self, backup):
        name = "dips with the backup held at 12.5 V" if backup else "dips on the primary, no backup"
        depths, holds = self.args.depths, self.args.holds
        self.say(f"== {name}: depths {depths} x holds {holds} s from 12 V")
        self.start(ch1=12.0, ch2=BACKUP_V if backup else None)
        table = []
        for hold in holds:
            for depth in depths:
                lowest, rs, alive = self.dip(12.0, depth, hold, backup)
                kind = "stuck OFF" if not alive else ("rode through" if rs == 0 else
                                                     f"{rs} restart{'s' if rs != 1 else ''}" if rs else "running")
                ok = alive and (rs == 0 if backup and rs is not None else (rs is None or rs <= 1))
                table.append((depth, hold, lowest, kind, ok))
                self.result(ok, f"dip to {depth:.1f} V for {hold} s",
                            f"lowest read {lowest:.2f} V, {kind}" if lowest is not None else kind)
                if not alive:                       # bring it back for the rest: inputs off 5 s, on again
                    self.say("   stuck off: inputs off 5 s and on again")
                    self.all_off(5)
                    self.start(ch1=12.0, ch2=BACKUP_V if backup else None)
                time.sleep(self.args.gap)
        self.say("   depth \\ hold  " + "".join(f"{h:>14} s" for h in holds))
        for depth in depths:
            cells = [next(f"{k:>16}" for d, h, _, k, _ in table if d == depth and h == hold) for hold in holds]
            self.say(f"   {depth:5.1f} V       " + "".join(cells))
        self.all_off()

    def test_crank(self, path, backup):
        self.say(f"== crank profile {path} on CH1" + (", backup held at 12.5 V" if backup else ""))
        steps = []
        with open(path) as f:
            for row in f:
                row = row.split("#")[0].strip()
                if row and row[0].isdigit():
                    v, a, t = (float(x) for x in row.split(",")[:3])
                    P.vcheck("CH1", v, self.args.vmax)
                    steps.append((v, min(a, self.args.amps), t))
        # The timer only loads a program after *RST (psu.py), so everything goes off for the upload, and its
        # start switches CH1 off first: the profile begins with --lead s at the first step's voltage, for the
        # unit to start on CH1 (without backup) before the crank part.
        lead = self.args.lead
        self.all_off()
        self.s.arb("CH1", [(steps[0][0], steps[0][1], lead)] + steps, 1, "LAST")
        if backup:
            self.start(ch1=None, ch2=BACKUP_V)
        log = P.Logger(None, ["CH1", "CH2"])
        self.s.arb_run("CH1", True)
        log.sample_for(self.s, lead, 0.5, "lead")
        booted = self.unit.wait_alive(2, since=time.monotonic() - 1.5) if self.unit else None
        t1 = time.monotonic()
        log.sample_for(self.s, sum(t for *_, t in steps) + 1, 0.1, "crank")
        self.s.arb_run("CH1", False)
        alive = self.unit.wait_alive(30, since=time.monotonic() + 1.5) if self.unit else None
        rs = len(self.unit.restarts_since(t1)) if self.unit else None
        ok = booted and alive and (rs == 0 if backup else rs is not None and rs <= 1) if self.unit else None
        # The timer can stay at the first step without an error: a pass needs the dip to have happened.
        lowest = min((r[2][0] for r in log.rows if r[1] == "crank"), default=99.0)
        want = min(v for v, *_ in steps)
        if lowest > want + 0.5:
            ok = False
            self.say(f"   profile not played: lowest {lowest:.2f} V, the file goes to {want:.2f} V")
        self.result(ok, "crank", f"running before the crank: {booted}, restarts {rs}, running after: {alive}")
        self.all_off()

    def test_calibrate(self):
        """Bus voltage constants: supply at 11 / 12.5 / 14 V, the unit's USB `bus` (pin mV), a straight-line fit."""
        import serial
        a = self.args
        if not a.port:
            sys.exit("calibrate needs --port (the unit's USB serial port; USB may stay plugged in for this one)")
        self.say("== bus voltage calibration (USB plugged in is fine here)")
        self.start(ch1=12.5, ch2=None, wait=False)
        ser = serial.Serial(a.port, 115200, timeout=1)
        time.sleep(6)                   # opening the port restarts a Core2
        pts = []
        for v in (11.0, 12.5, 14.0):
            self.setv("CH1", v)
            time.sleep(3)
            ref = self.s.meas("CH1")[0]
            if a.meter:
                got = input(f"  CH1 at {v} V: meter reading at the DA-15 (Enter = supply's {ref:.4f}): ").strip()
                ref = float(got) if got else ref
            pins = []
            for _ in range(3):
                ser.reset_input_buffer()
                ser.write(b"bus\n")
                end = time.monotonic() + 5
                while time.monotonic() < end:
                    line = ser.readline().decode(errors="replace")
                    m = re.match(r"BUS: pin ([\d.]+) mV, bus ([\d.]+) V", line)
                    if m:
                        pins.append(float(m.group(1)))
                        cur = float(m.group(2))
                        break
            if not pins:
                raise P.PsuError("no BUS: reply over USB (is it a rev B firmware on that port?)")
            pin = sum(pins) / len(pins)
            pts.append((pin, ref, cur))
            self.say(f"   {ref:.4f} V in: pin {pin:.1f} mV (spread {max(pins) - min(pins):.1f}), unit says {cur:.3f} V")
        n = len(pts)
        mx = sum(p for p, _, _ in pts) / n; my = sum(r for _, r, _ in pts) / n
        k = sum((p - mx) * (r - my) for p, r, _ in pts) / sum((p - mx) ** 2 for p, _, _ in pts) / 1000
        b = my - k * mx
        worst = max(abs(p * k + b - r) for p, r, _ in pts)
        self.say(f"   fit: bus = pin_mV / 1000 x {k * 1000:.4f} + {b:.4f} V (worst residual {worst * 1000:.1f} mV)")
        self.result(worst < 0.02, "calibration fit", f"k {k * 1000:.4f}, offset {b:.4f} V, residual {worst * 1000:.1f} mV "
                    f"(put into lib/Power BusVoltage.cpp for this board type)")
        self.all_off()


def main():
    ap = argparse.ArgumentParser(description="Rev B power tests (DP932A + unit over Wi-Fi)")
    ap.add_argument("--psu-ip", required=True); ap.add_argument("--psu-port", type=int, default=P.DP932A_PORT)
    ap.add_argument("--unit-ip", help="the unit's address (Wi-Fi client mode); without it restarts aren't seen")
    ap.add_argument("--port", help="the unit's USB serial port (calibrate only)")
    ap.add_argument("--meter", action="store_true", help="calibrate: type in a meter reading at each point")
    ap.add_argument("--vmax", type=float, default=15.0); ap.add_argument("--amps", type=float, default=1.0)
    ap.add_argument("--idle-a", type=float, default=0.03, help="current above this = unit powered (default 0.03 A)")
    ap.add_argument("--step", type=float, default=0.02, help="on / off ramp step (V)")
    ap.add_argument("--dwell", type=float, default=0.5, help="on / off ramp time per step (s)")
    ap.add_argument("--gap", type=float, default=5.0, help="time between dips (s)")
    ap.add_argument("--hover", type=float, default=20.0, help="hover time at the off point (s)")
    ap.add_argument("--depths", type=lambda x: [float(v) for v in x.split(",")], default=list(DIP_DEPTHS),
                    help="dip depths in V, e.g. 6,5,4.5,4")
    ap.add_argument("--holds", type=lambda x: [float(v) for v in x.split(",")], default=list(DIP_HOLDS),
                    help="dip hold times in s, e.g. 0.2,2")
    ap.add_argument("--logdir", default="logs/bench/revb")
    ap.add_argument("--leave-on", action="store_true", help="leave CH1 / CH2 as they are at the end")
    sub = ap.add_subparsers(dest="test", required=True)
    for name in ("onoff", "diode-or", "backup", "all", "calibrate"):
        sub.add_parser(name)
    a = sub.add_parser("dips"); a.add_argument("--backup", action="store_true")
    a = sub.add_parser("crank"); a.add_argument("file"); a.add_argument("--backup", action="store_true")
    a.add_argument("--lead", type=float, default=40.0, help="s at the first step's voltage before the profile")
    args = ap.parse_args()
    if args.test != "calibrate" and not args.unit_ip:
        print("Note: no --unit-ip: restarts and the bus reading can't be seen, those checks are INFO only.")

    b = Bench(args)
    try:
        if args.test in ("onoff", "all"):
            b.test_onoff()
        if args.test in ("diode-or", "all"):
            b.test_diode_or()
        if args.test in ("backup", "all"):
            b.test_backup()
        if args.test == "dips":
            b.test_dips(args.backup)
        if args.test == "all":
            b.test_dips(False)
        if args.test == "crank":
            b.test_crank(args.file, args.backup)
        if args.test == "calibrate":
            b.test_calibrate()
    except P.PsuError as e:
        b.result(False, "stopped", str(e))
    except KeyboardInterrupt:
        b.result(False, "stopped", "Ctrl-C")
    finally:
        if b.unit:
            b.unit.stop = True
        n = sum(1 for t, *_ in b.results if t != "INFO")
        b.say("ALL PASSED" if not b.failed else f"{b.failed} of {n} FAILED")
    sys.exit(1 if b.failed else 0)


if __name__ == "__main__":
    main()
