# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests of tools/revb_board.py against a simulated bench: one good board and one board per fault.
No instruments needed, simulated clock:  python3 -m unittest discover -s tools/test -p "*_test.py"
"""
import contextlib, io, json, os, re, sys, tempfile, types, unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import revb_board as R


class World:
    """Supplies, generator, board and unit in one model. `fault` names what is wrong with it."""

    def __init__(self, fault):
        self.fault, self.t = fault, 1000.0
        self.volts, self.limit, self.on = {"CH1": 0, "CH2": 0}, {"CH1": 1, "CH2": 1}, {"CH1": False, "CH2": False}
        self.dim, self.dim_on = 0.0, False
        self.high, self.low, self.gen, self.phase = [10, 10], [0, 0], [False, False], 0.0
        self.running, self.ready, self.text, self.starts = False, 0.0, "", 0
        self.test_until, self.alarm, self.line = 0.0, None, 0.0
        self.peak = {"CH1": 0, "CH2": 0, "dim": 0, "gen": 0}      # highest voltage each output was switched on with
        self.off_at = 7.6 if fault == "off point too high" else 6.44

    # clock
    def sleep(self, s):
        end = self.t + s
        while self.t < end:
            self.t = min(end, self.t + 0.05)
            self.step()

    # board and unit
    def feed(self, ch):
        return self.volts[ch] if self.on[ch] and not (ch == "CH2" and self.fault == "backup dead") else 0

    def step(self):
        v = max(self.feed("CH1"), self.feed("CH2"))
        for c in ("CH1", "CH2"):
            if self.on[c]:
                self.peak[c] = max(self.peak[c], self.volts[c])
        if self.dim_on:
            self.peak["dim"] = max(self.peak["dim"], self.dim)
        for i in (0, 1):
            if self.gen[i]:
                self.peak["gen"] = max(self.peak["gen"], self.high[i])
        if self.running and v < self.off_at:
            self.running = False
        if not self.running and v >= self.off_at + 0.68 and not (self.fault == "stays off" and self.starts):
            self.running, self.ready, self.starts = True, self.t + 6, self.starts + 1
            self.text, self.test_until, self.alarm, self.line = "PW: 1.950 Start: reset power-on\n", 0, None, self.ready
        if self.up():
            late = self.late()
            turning = min(self.rpm()) > 0
            self.alarm = (self.alarm or self.t) if turning and abs(late) > 6 else None
            while self.line < self.t - 1:
                self.line += 1
                if max(self.rpm()):
                    self.text += "TD: %.3f L%d R%d TD %+.1f %s G0/0\n" % (self.line, *self.rpm(), late, "Alarm" if abs(late) > 6 else "Ok")
                    self.text += "LR: 1.000 =07080E00008023\n" * 5
                    self.text += "RR: 1.000 =07080E00008023\n" * (0 if self.fault == "right stream dead" else 5)

    def up(self):
        return self.fault == "USB plugged in" or (self.running and self.t > self.ready and self.fault != "not on the network")

    def rpm(self):
        def one(i):
            on = 2.5 if self.fault == "tach switches too low" else 4.15
            off = 1.5 if self.fault == "left tach low level" and i == 0 else min(2.98, on - 0.3)
            return 1800 if self.gen[i] and self.high[i] >= on and self.low[i] <= off else 0
        return one(0), 0 if self.fault == "right tach dead" else one(1)

    def late(self):
        d = ((-self.phase) % 360) / 2
        d = d if d < 90 else d - 180
        return -d if self.fault == "tachs swapped" else d

    def status_on(self):
        if self.fault == "status dead":
            return False
        if self.fault == "status stuck on":
            return True
        return self.up() and (self.test_until > self.t or (self.alarm is not None and self.t - self.alarm > 2))


class Link:
    def __init__(self, send):
        self.send = send


class FakeP:
    def __init__(self, w):
        self.w, self.link = w, Link(lambda c: self.output(*c[6:].replace(",OFF", ",").split(",")))

    def set(self, ch, v, a): self.w.volts[ch], self.w.limit[ch] = v, a; self.w.step()
    def set_volts(self, ch, v): self.w.volts[ch] = v; self.w.step()
    def output(self, ch, on): self.w.on[ch] = bool(on); self.w.step()
    def is_on(self, ch): return self.w.on[ch]

    def meas(self, ch):
        w = self.w
        w.sleep(0.01)
        if not w.on[ch]:
            return 0, 0, 0
        if (w.fault == "backup shorted" and ch == "CH2") or (w.fault == "draws too much" and w.volts[ch] > 6):
            return 0.4, w.limit[ch], 0
        carries = w.volts[ch] == max(w.feed("CH1"), w.feed("CH2"))
        return w.volts[ch], (0.7 / w.volts[ch] if w.running else 0.002) if carries else 0, 0


class FakeD:
    def __init__(self, w): self.w, self.link = w, Link(self.send)

    def send(self, c):
        if c.startswith(":VOLT "): self.w.dim = float(c[6:])
        if c.startswith(":OUTP "): self.w.dim_on = c.endswith("ON")

    def errors(self): return ['-222,"Data out of range"']            # as the real one: it takes the value anyway
    def query(self, q): return {":VOLT?": str(self.w.dim), ":CURR?": "0.1"}[q]
    def is_on(self, ch): return self.w.dim_on


class FakeG:
    def __init__(self, w): self.w, self.link = w, Link(self.cmd)

    def cmd(self, c):
        w = self.w
        if m := re.match(r":OUTP(\d) (ON|OFF)", c): w.gen[int(m[1]) - 1] = m[2] == "ON"
        if m := re.match(r":SOUR(\d):VOLT:(HIGH|LOW) (\S+)", c):
            (w.high if m[2] == "HIGH" else w.low)[int(m[1]) - 1] = float(m[3])
            assert w.high[int(m[1]) - 1] > w.low[int(m[1]) - 1], "the generator refuses high <= low"
        if c.startswith(":SOUR2:PHAS "): w.phase = float(c.split()[1])
        w.step()

    def errors(self): return []

    def query(self, q):
        i = int(re.search(r"\d", q)[0]) - 1
        return str(int(self.w.gen[i])) if "OUTP" in q else str((self.w.high if "HIGH" in q else self.w.low)[i])


class FakeS:
    def __init__(self, w): self.w = w
    def chan(self, *a, **k): pass
    def cmd(self, *a, **k): pass
    def trig(self, **k): pass

    def meas(self, *a):
        self.w.sleep(0.02)
        if self.w.fault == "scope fails" and self.w.gen[0]:
            raise OSError("connection lost")
        return 0.01 if self.w.status_on() else (self.w.feed("CH1") * 0.87)


class FakeUnit(R.Unit):
    def __init__(self, w): super().__init__(("unit",)); self.w = w

    def get(self, path, timeout=3.0, ip=None):
        w = self.w
        w.sleep(0.02)
        if not w.up():
            w.sleep(min(timeout, 0.8))
            raise OSError("no answer")
        if path != "/api/state":
            return w.text[int(path.split("=")[1]):], {"X-Next": str(len(w.text))}
        n = {"ports swapped": [23, 20], "left port dead": [None, 23]}.get(w.fault, [20, 23])
        return json.dumps({
            "fw": "test", "adapter": "A" if w.fault == "no strap" else "B",
            "bus": round(max(w.feed("CH1"), w.feed("CH2")) + (0.8 if w.fault == "bus reads high" else 0), 1),
            "rpmL": w.rpm()[0], "rpmR": w.rpm()[1], "pw": {"v": 4.6 if w.fault == "5 V low" else 4.97, "vmin": 4.5},
            "dim": {"v": 0 if w.fault == "dimmer dead" else w.dim},
            "disp": {"so": 0 if w.fault == "status switched off" else 1, "rs": 0},
            "cfg": {"sides": [{"n": n[0]}, {"n": n[1]}]}}), {}

    def post(self, path, **kw):
        self.w.test_until = self.w.t + 5
        return 204


class BoardTestCase(unittest.TestCase):
    def run_board(self, fault=None):
        w = World(fault)
        ins = R.Instruments.__new__(R.Instruments)
        ins.p, ins.d, ins.g, ins.s = FakeP(w), FakeD(w), FakeG(w), FakeS(w)
        ins.sims, ins.dir, ins.sim_rpm = [], None, lambda rpm: None
        real_time, real_out = R.time, R.OUT
        R.time = types.SimpleNamespace(sleep=w.sleep, monotonic=lambda: w.t, strftime=real_time.strftime)
        try:
            with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
                R.OUT = d
                b = R.BoardTest("9", ins, FakeUnit(w))
                ok = b.run()
                files = sorted(os.listdir(d))
        finally:
            R.time, R.OUT = real_time, real_out
        self.assertFalse(any(w.on.values()) or w.dim_on or any(w.gen), f"{fault}: an output stayed on")
        self.assertEqual(len(files), 2, "report and boards.csv")
        self.assertLessEqual(max(w.peak["CH1"], w.peak["CH2"]), 12.5)
        self.assertLessEqual(w.peak["dim"], 14)
        self.assertLessEqual(w.peak["gen"], 10)
        return ok, b, w

    def test_good_board(self):
        ok, b, _ = self.run_board()
        self.assertTrue(ok, b.fails)
        self.assertEqual(sum(" s  PASS  " in l for l in b.text), 21)

    def test_faults(self):
        """Every fault fails, and the first FAIL names the right part."""
        for fault, first in {
            "backup shorted": "backup input, no short", "draws too much": "starts on the main input",
            "not on the network": "starts on the main input", "no strap": "unit sees a rev B board",
            "5 V low": "5 V at the unit", "bus reads high": "bus voltage reading",
            "ports swapped": "RS-232 left, both directions", "left port dead": "RS-232 left, both directions",
            "dimmer dead": "lighting bus input", "status dead": "discrete alert output", "status stuck on": "discrete alert output",
            "backup dead": "backup takes over", "right tach dead": "tach inputs, 0 / 10 V",
            "tachs swapped": "timing difference, right 3 deg late", "right stream dead": "ignition data stream",
            "left tach low level": "tach switches at 1.95 / 4.90 V", "tach switches too low": "tach ignores 3.0 V",
            "off point too high": "switches off cleanly", "stays off": "switches on again",
        }.items():
            with self.subTest(fault):
                ok, b, _ = self.run_board(fault)
                self.assertFalse(ok)
                self.assertEqual(b.fails[0], first)

    def test_not_the_board(self):
        """Set-up and equipment problems stop the test with their own message."""
        for fault, text in {"USB plugged in": "unplug its USB", "status switched off": "a setting of the unit",
                            "scope fails": "test equipment"}.items():
            with self.subTest(fault):
                ok, b, _ = self.run_board(fault)
                self.assertFalse(ok)
                self.assertIn(text, b.fails[-1])

    def test_short_gets_no_more_power(self):
        _, _, w = self.run_board("backup shorted")
        self.assertLessEqual(max(w.peak["CH1"], w.peak["CH2"]), 5.0)


if __name__ == "__main__":
    unittest.main()
