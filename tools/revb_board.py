#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Function test of a rev B adapter board: about 1.5 minutes per board, nothing to touch while it runs.
Wiring, bench set-up, limits and what to do after a FAIL: tools/revb_board.md

  PY=~/.platformio/penv/bin/python              (needs pyserial)
  $PY tools/revb_board.py --check               do the instruments answer? Switches nothing on
  $PY tools/revb_board.py                       asks for the board number, then for the next board
  $PY tools/revb_board.py 7                     one board
  $PY tools/revb_board.py --summary             table of the boards tested so far

Entering the number is the go: it switches the supplies and the generator on. All outputs go off after each
board, on an error and on Ctrl-C. Results: boards.csv and board-<n>-<time>.txt in logs/bench/revb (--out).
Exit code: 0 = every board passed, 1 = a FAIL or stopped.
"""
import argparse, csv, json, os, re, shutil, signal, subprocess, sys, tempfile, time
import urllib.error, urllib.parse, urllib.request as rq

VERSION = "1.0"                       # change it with any check or limit; it goes into every report

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import psu, scope

UNITS = ("192.168.20.47", "192.168.20.183", "192.168.20.163")     # bench units in Wi-Fi client mode
GEN_IP, GEN_PORT = "192.168.20.37", 5025
LEFT, RIGHT = "/dev/cu.usbserial-BG04SIEP", "/dev/cu.usbserial-BG04SO8O"      # RS-232 adapters
ADV = (20, 23)                        # max ADV of the left / right simulator: differs, so swapped sides show
OUT = os.path.normpath(os.path.join(HERE, "..", "logs", "bench", "revb"))
RUNNING_A = 0.03                      # supply current: above = unit running, off is a few mA


class Fatal(Exception):
    """No point in going on, or not safe."""


def rows_after(pos, end):
    """The unit's log starts over after a restart: read it from the start then."""
    return 0 if end < pos else pos


class Unit:
    def __init__(self, addresses=UNITS):
        self.addresses = addresses
        self.ip, self.pos, self.lines, self.starts = None, 0, [], 0

    def get(self, path, timeout=3.0, ip=None):
        with rq.urlopen(f"http://{ip or self.ip}{path}", timeout=timeout) as r:
            return r.read().decode(errors="replace"), r.headers

    def find(self, secs):
        """Address of the unit that answers, None if none does within secs."""
        end = time.monotonic() + secs
        while True:
            for ip in ([self.ip] if self.ip else self.addresses):
                try:
                    self.get("/api/state", 0.8, ip)
                    return ip
                except Exception:
                    pass
            if time.monotonic() > end:
                return None
            time.sleep(0.2)

    def state(self):
        for _ in range(8):
            try:
                return json.loads(self.get("/api/state")[0])
            except Exception:
                time.sleep(0.4)
        raise Fatal("the unit stopped answering")

    def log(self):
        """New log lines since the last call; counts the unit's starts."""
        for _ in range(8):
            try:
                text, h = self.get(f"/api/log?from={self.pos}")
                end = int(h.get("X-Next", self.pos))
                if rows_after(self.pos, end) != self.pos:
                    self.pos = 0
                    continue
                self.pos = end
                new = text.splitlines()
                self.starts += sum(1 for l in new if l.startswith("PW:") and "Start:" in l)
                self.lines += new
                return new
            except (OSError, ValueError):
                time.sleep(0.4)
        raise Fatal("the unit stopped answering")

    def post(self, path, **kw):
        r = rq.Request(f"http://{self.ip}{path}", urllib.parse.urlencode(kw).encode(), {"X-IGN-MC": "1"})
        try:
            with rq.urlopen(r, timeout=5) as a:
                return a.status
        except urllib.error.HTTPError as e:
            return e.code


class Instruments:
    def __init__(self, a):
        self.ports = (a.left, a.right)
        self.sims, self.dir = [], None

        def need(name, f, want):
            try:
                x = f()
                idn = x.query("*IDN?")
            except Exception as e:
                raise Fatal(f"{name} doesn't answer ({e}): switched on and connected?")
            if want not in idn:
                raise Fatal(f"{name}: found {idn}")
            return x
        self.p = need("DP932A", lambda: psu.DP932A(psu.Link(a.psu_ip, psu.DP932A_PORT)), "DP932A")
        self.g = need("DG902", lambda: psu.Supply(psu.Link(a.gen_ip, GEN_PORT)), "DG902")
        self.d = need("DP711", lambda: psu.DP711(psu.Link(serial_dev=a.dp711)), "DP711")
        self.s = need("Scope", lambda: scope.Scope(ip=a.scope_ip), "MHO9")
        self.p.safe_check()

    def start_sims(self):
        self.dir = tempfile.mkdtemp(prefix="revb-board-")
        for side, port, adv in zip("LR", self.ports, ADV):
            ctl = os.path.join(self.dir, side + ".ctl")
            out = open(os.path.join(self.dir, side + ".out"), "w")
            self.sims.append((subprocess.Popen(
                [sys.executable, os.path.join(HERE, "pmag_sim.py"), port, "--headless", "--side", side, "--log",
                 os.path.join(self.dir, side + ".log"), "--control", ctl, "--set", "rpm=0", "--set", f"n={adv}"],
                stdout=out, stderr=subprocess.STDOUT), ctl, port))
        time.sleep(2)
        for proc, _, port in self.sims:
            if proc.poll() is not None:
                raise Fatal(f"the P-Mag simulator on {port} didn't start: adapter plugged in, port not in use?")

    def sim_rpm(self, rpm):
        for _, ctl, _ in self.sims:
            fd = os.open(ctl, os.O_WRONLY | os.O_NONBLOCK)
            os.write(fd, b"rpm=%d\n" % rpm)
            os.close(fd)

    def dimmer(self, v):
        """The read-back decides: the DP711 reports errors for values it has taken. Its lowest setting is 0.01 V."""
        v = max(v, 0.01)
        for _ in range(3):
            self.d.link.send(":VOLT %.2f" % v); time.sleep(0.1)
            self.d.link.send(":CURR 0.1"); time.sleep(0.1)
            self.d.errors()
            if abs(float(self.d.query(":VOLT?")) - v) < 0.006 and abs(float(self.d.query(":CURR?")) - 0.1) < 0.006:
                break
        else:
            raise Fatal(f"DP711 did not take {v:.2f} V")
        if not self.d.is_on("OUT"):
            self.d.link.send(":OUTP ON")
            time.sleep(0.3)
            if not self.d.is_on("OUT"):
                raise Fatal("DP711 output did not come on")

    def generator(self, high=10.0, low=0.0):
        """Both tach channels at 60 Hz (1800 rpm at 2 pulses per revolution)."""
        self.g.errors()
        for c in (1, 2):
            for x in (":OUTP%d:LOAD INF", ":SOUR%d:FUNC SQU", ":SOUR%d:FREQ 60"):
                self.g.cmd(x % c)
            self.levels(c, high, low)

    def levels(self, c, high, low):
        now = float(self.g.query(f":SOUR{c}:VOLT:LOW?"))
        order = (("HIGH", high), ("LOW", low)) if high > now else (("LOW", low), ("HIGH", high))
        for k, v in order:
            self.g.cmd(f":SOUR{c}:VOLT:{k} {v:g}")
        for k, v in order:
            if abs(float(self.g.query(f":SOUR{c}:VOLT:{k}?")) - v) > 0.01:
                raise Fatal(f"generator channel {c} did not take {k} {v} V")

    def right_late(self, deg):
        self.g.cmd(":SOUR2:PHAS %g" % ((-2 * deg) % 360))      # crank degrees at 2 pulses per revolution

    def tachs(self, on):
        for c in (1, 2):
            self.g.cmd(f":OUTP{c} {'ON' if on else 'OFF'}")
        if on:
            self.g.cmd(":SOUR1:PHAS:SYNC")

    def pin1(self):
        return self.s.meas("VAVG", 1)

    def scope_setup(self):
        self.s.chan(1, on=True, scale=2, offset=-6, coupling="DC", probe=10)
        for c in (":ACQ:TYPE NORM", ":RUN", ":TIM:ROLL 0", ":TIM:OFFS 0", ":TIM:SCAL 0.01"):
            self.s.cmd(c, check=False)
        self.s.trig(src=1, sweep="AUTO")

    def all_off(self):
        """Every output off, whatever fails on the way; returns what isn't confirmed off."""
        left = []
        def step(name, off, is_on):
            for _ in range(3):
                try:
                    off()
                    time.sleep(0.2)
                    if not is_on():
                        return
                except Exception:
                    time.sleep(0.3)
            left.append(name)
        for c in ("CH1", "CH2"):
            step("DP932A " + c, lambda: self.p.link.send(f":OUTP {c},OFF"), lambda: self.p.is_on(c))
        step("DP711", lambda: self.d.link.send(":OUTP OFF"), lambda: self.d.is_on("OUT"))
        for c in (1, 2):
            step(f"generator {c}", lambda: self.g.link.send(f":OUTP{c} OFF"),
                 lambda: self.g.query(f":OUTP{c}?") not in ("0", "OFF"))
        return left

    def close(self):
        for proc, _, _ in self.sims:
            proc.terminate()
        for proc, _, _ in self.sims:
            try:
                proc.wait(3)
            except subprocess.TimeoutExpired:
                proc.kill()
        if self.dir:
            shutil.rmtree(self.dir, ignore_errors=True)


class BoardTest:
    def __init__(self, board, ins, unit):
        self.board, self.i, self.u = board, ins, unit
        self.t0, self.text, self.fails, self.values = time.monotonic(), [], [], {}

    def say(self, s):
        print(s, flush=True)
        self.text.append(s)

    def check(self, name, ok, info="", **values):
        self.values.update(values)
        self.say(f"{time.monotonic() - self.t0:5.0f} s  {'PASS' if ok else 'FAIL'}  {name:<34} {info}")
        if not ok:
            self.fails.append(name)
        return ok

    def until(self, cond, secs, every=0.3):
        end = time.monotonic() + secs
        while True:
            v = cond()
            if v or time.monotonic() > end:
                return v
            time.sleep(every)

    def restarted(self, before):
        self.u.log()
        return self.u.starts - before

    # --- parts --------------------------------------------------------------------------------------------
    def shorts(self):
        """5 V is below the switch-on point: the converter stays off and the unit gets nothing."""
        for ch, name in (("CH1", "main input, no short"), ("CH2", "backup input, no short")):
            self.i.p.set(ch, 5.0, 0.05)
            self.i.p.output(ch, True)
            time.sleep(1.5)
            v = [self.i.p.meas(ch)[0] for _ in range(3)]
            self.i.p.output(ch, False)
            if not self.check(name, min(v) > 4.9, f"{min(v):.2f} V at 5.0 V, limit 50 mA"):
                raise Fatal("short or heavy load on an input: not powered any further")

    def start(self):
        p = self.i.p
        p.set("CH1", 12.5, 0.5)
        p.set("CH2", 12.0, 0.5)
        p.output("CH1", True)
        end, high = time.monotonic() + 45, 0
        while time.monotonic() < end:
            time.sleep(0.3)
            v, a, _ = p.meas("CH1")
            high = high + 1 if v < 12.0 or a > 0.45 else 0
            if high >= 4:
                self.check("starts on the main input", False, f"{v:.2f} V {a:.3f} A")
                raise Fatal("the board draws too much current")
            if end - time.monotonic() > 43:            # the first 2 s only watch the supply
                continue
            self.u.ip = self.u.find(0)
            if self.u.ip:
                break
        if not self.check("starts on the main input", bool(self.u.ip), f"{v:.2f} V {a:.3f} A, unit {self.u.ip}"):
            raise Fatal("the unit isn't on the network after 45 s (Wi-Fi client mode?)")
        self.i.p.output("CH2", True)
        s = self.u.state()
        self.u.log()
        self.values["fw"] = s["fw"]
        if not self.check("unit sees a rev B board", s.get("adapter") == "B", f"adapter {s.get('adapter')}, firmware {s['fw']}"):
            raise Fatal("without the rev B strap the status and lighting bus tests don't work")
        d = s.get("disp", {})
        if d.get("so") != 1 or d.get("rs") != 0:
            raise Fatal("a setting of the unit, not the board: on its web page, Configuration, set the discrete alert output to TD alarm and "
                        "set the RPM source to Tach pulses")
        five = self.until(lambda: (lambda x: x if x["v"] > 4 else None)(self.u.state()["pw"]), 8) or {"v": 0, "vmin": 0}
        self.check("5 V at the unit", 4.75 <= five["v"] <= 5.20, f"{five['v']:.2f} V (4.75..5.20)", v5=five["v"])
        real = max(p.meas("CH1")[0], p.meas("CH2")[0])
        bus = self.u.state()["bus"]
        self.check("bus voltage reading", abs(bus - real) <= 0.35, f"{bus:.1f} V at {real:.2f} V (+-0.35)", bus=bus)

    def ignitions(self):
        """Config page: the values can only come back if the unit's requests get out and the replies in."""
        def read():
            n = [x["n"] for x in self.u.state()["cfg"]["sides"]]
            return n if None not in n else None
        got = self.until(read, 15) or [x["n"] for x in self.u.state()["cfg"]["sides"]]
        for i, side in enumerate(("left", "right")):
            adv, other = ADV[i], ADV[1 - i]
            why = "no answer" if got[i] is None else "left / right swapped" if got[i] == other else ""
            self.check(f"RS-232 {side}, both directions", got[i] == adv,
                       f"max ADV {got[i]}, simulator {adv}" + (f": {why}" if why else ""))

    def dimmer(self):
        out, ok = [], True
        for v in (0, 7, 14):
            self.i.dimmer(v)
            time.sleep(2.0)
            r = self.u.state()["dim"]["v"]
            ok = ok and abs(r - v) <= 0.35
            out.append(f"{v} V reads {r:.2f}")
            self.values[f"dim{v}"] = r
        self.i.dimmer(0)
        self.check("lighting bus input", ok, ", ".join(out) + " (+-0.35)")

    def status(self):
        before = self.i.pin1()
        code = self.u.post("/api/status", test=1)
        low = self.until(lambda: (lambda v: v is not None and v < 0.5 and (v,))(self.i.pin1()), 4)
        back = self.until(lambda: (lambda v: v is not None and v > 0.8 * (before or 10) and (v,))(self.i.pin1()), 8)
        self.check("discrete alert output", before is not None and before > 5 and code in (200, 204) and bool(low) and bool(back),
                   f"off {before if before is None else round(before, 1)} V, on {'%.2f V' % low[0] if low else 'NOT LOW'}, "
                   f"off again {'%.1f V' % back[0] if back else 'NO'}")

    def inputs(self):
        for ch, keep, name in (("CH1", "CH2", "backup takes over"), ("CH2", "CH1", "main takes over")):
            self.u.log()
            n = self.u.starts
            self.i.p.output(ch, False)
            time.sleep(3)
            v, a, _ = self.i.p.meas(keep)
            alive = self.u.find(3)
            k = self.restarted(n) if alive else None
            self.check(name, bool(alive) and k == 0 and a > 0.02, f"{v:.2f} V {a:.3f} A, restarts {k if alive else 'unit off'}")
            self.i.p.output(ch, True)
            if not alive and not self.u.find(45):
                raise Fatal("the unit didn't come back")
            time.sleep(1.5)

    def rpms(self, want, secs=6):
        def look():
            s = self.u.state()
            r = (s["rpmL"], s["rpmR"])
            return r if all(abs(x - want) <= 15 for x in r) else None
        r = self.until(look, secs)
        if r:
            return True, r
        s = self.u.state()
        return False, (s["rpmL"], s["rpmR"])

    def tach(self):
        i = self.i
        i.generator()
        i.right_late(3)
        i.sim_rpm(1800)
        i.tachs(True)
        ok, r = self.rpms(1800)
        self.check("tach inputs, 0 / 10 V", ok, f"{r[0]} / {r[1]} rpm at 1800")
        time.sleep(4)
        self.u.log()
        time.sleep(5)
        new = self.u.log()
        td = [l for l in new if l.startswith("TD:")]
        deg = [float(m.group(1)) for l in td if (m := re.search(r" TD ([+-][\d.]+) Ok", l))]
        self.check("timing difference, right 3 deg late", len(deg) >= 3 and len(deg) == len(td) and all(abs(d - 3) <= 0.5 for d in deg),
                   f"{min(deg):+.1f}..{max(deg):+.1f} deg in {len(td)} lines" if deg else f"no reading: {td[-1:]}",
                   td=deg[-1] if deg else None)
        frames = [sum(1 for l in new if re.match(t + r": +\S+ =[0-9A-Fa-f]+$", l)) for t in ("LR", "RR")]
        self.check("ignition data stream", min(frames) >= 15, f"left {frames[0]}, right {frames[1]} frames in 5 s")

        # The real alarm drives the output too: this is the way it works in the aircraft.
        i.right_late(7)
        low = self.until(lambda: (lambda v: v is not None and v < 0.5 and (v,))(i.pin1()), 10)
        i.right_late(3)
        back = self.until(lambda: (lambda v: v is not None and v > 5 and (v,))(i.pin1()), 10)
        self.check("CHECK IGNITION at 7 deg", bool(low) and bool(back), f"discrete alert output {'on' if low else 'NOT on'}, "
                   f"{'off again' if back else 'NOT off'}")

        # Switching levels inside the calculated limits: on 3.06..4.85 V, off 1.99..3.21 V.
        for c in (1, 2):
            i.levels(c, 4.9, 1.95)
        time.sleep(1)
        ok, r = self.rpms(1800)
        self.check("tach switches at 1.95 / 4.90 V", ok, f"{r[0]} / {r[1]} rpm at 1800")
        for c in (1, 2):
            i.levels(c, 3.0, 0)
        time.sleep(1.8)
        ok, r = self.rpms(0)
        self.check("tach ignores 3.0 V", ok, f"{r[0]} / {r[1]} rpm, should be 0")
        i.tachs(False)
        i.sim_rpm(0)

    def switch_points(self):
        p, u = self.i.p, self.u
        u.log()
        n = u.starts
        p.output("CH2", False)
        for v in (10, 8.5, 7.8, 7.5, 7.35):
            p.set_volts("CH1", v)
            time.sleep(0.5)

        def ramp(v, step, end, done):
            while (v < end) if step > 0 else (v > end):
                v = round(v + step, 3)
                p.set_volts("CH1", v)
                time.sleep(0.35)
                if done(p.meas("CH1")[1]):
                    time.sleep(0.3)
                    if done(p.meas("CH1")[1]):
                        return v
            return None
        off = ramp(7.35, -0.03, 5.5, lambda a: a < RUNNING_A)
        self.check("switches off cleanly", off is not None and 5.8 <= off <= 7.2, f"{off} V (5.8..7.2)", off=off)
        if off is None:
            raise Fatal("the unit still runs at 5.5 V")
        time.sleep(1)
        idle = p.meas("CH1")[1]
        on = ramp(off, 0.03, 8.5, lambda a: a > RUNNING_A)
        self.check("switches on again", on is not None and on <= 8.0 and on - off >= 0.4, f"{on} V (at most 8.0, 0.4 above off), "
                   f"{idle * 1000:.0f} mA while off", on=on)
        p.set_volts("CH1", 12.5)
        alive = u.find(45)
        k = self.restarted(n) if alive else None
        self.check("restarts by itself", bool(alive) and k == 1, f"restarts {k}" if alive else "unit stays off")

    def run(self):
        self.say(f"\nBoard {self.board}, {time.strftime('%Y-%m-%d %H:%M')}, test version {VERSION}")
        done = False
        try:
            left = self.i.all_off()
            if left:
                raise Fatal("can't switch off: " + ", ".join(left))
            self.i.scope_setup()
            time.sleep(1)
            if self.u.find(2):
                raise Fatal("a bench unit answers although everything is off: unplug its USB (and switch off other bench units)")
            for part in (self.shorts, self.start, self.ignitions, self.dimmer, self.status, self.inputs, self.tach,
                         self.switch_points):
                part()
            done = True
        except Fatal as e:
            self.say(f"        STOPPED: {e}")
            self.fails.append(str(e))
        except Exception as e:                      # an instrument or script problem, not the board's fault
            self.say(f"        STOPPED, test equipment: {type(e).__name__}: {e}")
            self.fails.append(f"test equipment: {e}")
        finally:
            left = self.i.all_off()
            if left:
                self.say("        NOT CONFIRMED OFF, check by hand: " + ", ".join(left))
        ok = done and not self.fails
        self.say(f"\n  BOARD {self.board}: " + ("PASS" if ok else "FAIL: " + "; ".join(self.fails)) +
                 f"   ({time.monotonic() - self.t0:.0f} s, " + ("outputs off)" if not left else "OUTPUTS NOT CONFIRMED OFF)"))
        self.save(ok)
        return ok

    def save(self, ok):
        os.makedirs(OUT, exist_ok=True)
        stamp = time.strftime("%Y%m%d-%H%M%S")
        with open(os.path.join(OUT, f"board-{self.board}-{stamp}.txt"), "w") as f:
            f.write("\n".join(self.text) + "\n\nUnit log\n" + "\n".join(self.u.lines) + "\n")
        path = os.path.join(OUT, "boards.csv")
        cols = ["time", "board", "result", "fw", "off", "on", "v5", "bus", "dim0", "dim7", "dim14", "td", "failed"]
        new = not os.path.exists(path)
        with open(path, "a", newline="") as f:
            w = csv.writer(f)
            if new:
                w.writerow(cols)
            row = dict(self.values, time=stamp, board=self.board, result="PASS" if ok else "FAIL", failed="; ".join(self.fails))
            w.writerow([row.get(c, "") for c in cols])


def bench_check(ins):
    """Only reads: instruments, simulators, outputs."""
    print("DP932A, DG902, DP711 and scope answer, both simulators start.")
    on = [c for c in ("CH1", "CH2") if ins.p.is_on(c)] + (["DP711"] if ins.d.is_on("OUT") else []) + \
         [f"generator {c}" for c in (1, 2) if ins.g.query(f":OUTP{c}?") not in ("0", "OFF")]
    print("Outputs:", "all off" if not on else "ON: " + ", ".join(on))


def summary():
    path = os.path.join(OUT, "boards.csv")
    if not os.path.exists(path):
        sys.exit(f"no results yet in {path}")
    with open(path, newline="") as f:
        rows = list(csv.DictReader(f))
    print(f"{'board':<8}{'time':<17}{'result':<8}{'off V':>7}{'on V':>7}{'5 V':>7}{'7 V':>7}{'14 V':>7}{'deg':>6}  failed")
    for r in rows:
        print(f"{r['board']:<8}{r['time']:<17}{r['result']:<8}{r['off']:>7}{r['on']:>7}{r['v5']:>7}{r['dim7']:>7}{r['dim14']:>7}"
              f"{r['td']:>6}  {r['failed']}")


def board_name(s):
    if not re.fullmatch(r"\w{1,12}", s):
        raise argparse.ArgumentTypeError("letters and digits, 12 at most")
    return s


def arguments(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("board", nargs="?", type=board_name, help="board number; without it the script asks, board after board")
    ap.add_argument("--check", action="store_true", help="only check the bench; no output is switched on")
    ap.add_argument("--summary", action="store_true", help="only list the results so far")
    ap.add_argument("--unit", action="append", metavar="IP", help=f"address of the Core2 / CoreS3 (default: tries {', '.join(UNITS)})")
    ap.add_argument("--psu-ip", default=psu.DP932A_IP, help="DP932A (default %(default)s)")
    ap.add_argument("--gen-ip", default=GEN_IP, help="DG902 Pro (default %(default)s)")
    ap.add_argument("--scope-ip", default=scope.IP, help="MHO900 series scope (default %(default)s)")
    ap.add_argument("--dp711", default=psu.DP711_PORT, metavar="PORT", help="DP711 serial port (default %(default)s)")
    ap.add_argument("--left", default=LEFT, metavar="PORT", help="RS-232 adapter on 15 / 8 (default %(default)s)")
    ap.add_argument("--right", default=RIGHT, metavar="PORT", help="RS-232 adapter on 6 / 14 (default %(default)s)")
    ap.add_argument("--out", default=OUT, metavar="DIR", help="folder for the results (default logs/bench/revb)")
    return ap.parse_args(argv)


def main():
    global OUT
    a = arguments()
    OUT = a.out
    if a.summary:
        return summary()
    units = tuple(a.unit or UNITS)
    signal.signal(signal.SIGTERM, lambda *x: sys.exit("stopped"))
    ins, results = None, []
    try:
        ins = Instruments(a)
        ins.start_sims()
        if a.check:
            bench_check(ins)
            return 0
        while True:
            b = a.board
            if b is None:
                print("\nBoard wired, unit on it, USB unplugged. The number starts the test, Enter alone ends.")
                b = input("Board number: ").strip()
                if not b:
                    break
                if not re.fullmatch(r"\w{1,12}", b):
                    print("letters and digits, 12 at most")
                    continue
            results.append(BoardTest(b, ins, Unit(units)).run())
            if a.board is not None:
                break
    except Fatal as e:
        print("STOPPED:", e)
        results.append(False)
    except (KeyboardInterrupt, EOFError):
        print("\nstopped")
        results.append(False)
    finally:
        if ins and not a.check:
            left = ins.all_off()
            print("Outputs:", "all off" if not left else "NOT CONFIRMED OFF, check by hand: " + ", ".join(left))
        if ins:
            ins.close()
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
