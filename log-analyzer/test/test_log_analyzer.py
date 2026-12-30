# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for log_analyzer.py:  python3 -m unittest discover -s test   (from the log-analyzer folder)"""

import csv
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
# IGN_MC_LA = path of the script to test (default: the one in the folder above, e.g. dist/ for the build)
SCRIPT = os.environ.get("IGN_MC_LA", os.path.join(os.path.dirname(HERE), "log_analyzer.py"))
sys.path.insert(0, os.path.dirname(SCRIPT))
import log_analyzer as la  # noqa: E402

LOG = os.path.join(HERE, "LOG9999.TXT")


def load():
    with open(LOG, encoding="utf-8") as f:
        return la.parse("LOG9999.TXT", f.read())


def rows(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


REVB = """FW: 0.900 Running 2026-12-13-1029 on CoreS3 (slot app0)
FW: 0.910 Adapter: rev B
PW: 10.000 5V 5.01 (5.00..5.02) chip 30.0 C bus 13.8 V (13.7..13.9) dim 6.0 V loop 3.0 max 51 ms
BR: 10.500 Lighting bus in control: 6.0 V, screen 53 %
BL: 11.000 lighting-bus 53 % (40..53) offset +5 light 20.1 lux (18.0..23.4) counts 1234/567 gain 48 invalid 0
SO: 12.000 Discrete alert output on: TD alarm
SO: 14.000 Discrete alert output off: TD alarm cleared
SO: 15.000 Discrete alert output on: test from the web page (5 s)
SO: 16.000 Discrete alert output on: not on BASE
SO: 18.000 Discrete alert output off: not on BASE cleared
PW: 20.000 5V 5.00 (4.99..5.02) chip 30.5 C bus 13.9 V (13.8..14.0) dim 0.4 V loop 2.8 max 44 ms
"""


class RevB(unittest.TestCase):
    def setUp(self):
        self.log = la.parse("LOG9998.TXT", REVB)

    def test_pw_dim(self):
        pw = [v for t, g, v, _x in self.log.events if g == "PW"]
        self.assertEqual([p["dim_V"] for p in pw], [6.0, 0.4])
        self.assertEqual(pw[0]["bus_V_max"], 13.9)
        self.assertEqual((pw[0]["loop_ms"], pw[0]["loop_max_ms"]), (3.0, 51.0))

    def test_summary(self):
        self.assertEqual(self.log.adapter, "B")
        out = la.summarize(self.log, la.series(self.log))
        self.assertIn("adapter rev B", out[0])
        self.assertIn("Lighting bus: 0.4 .. 6.0 V", out)
        self.assertIn("Discrete alert output switched on: 1 x TD alarm, 1 x not on BASE, 1 x test", out)
        self.assertTrue(any(x.startswith("Aircraft bus: 13.7") for x in out))

    def test_bl_lighting_bus(self):
        bl = [v for t, g, v, _x in self.log.events if g == "BL"]
        self.assertEqual((bl[0]["screen_auto"], bl[0]["screen_lbus"], bl[0]["screen_pct"], bl[0]["screen_offset"]),
                         (0, 1, 53, 5))
        self.assertTrue(all(v["screen_lbus"] == 0 for t, g, v, _x in load().events if g == "BL"))

    def test_rev_a_no_dim(self):
        log = load()
        self.assertEqual(log.adapter, "")
        self.assertFalse(any(v and "dim_V" in v for t, g, v, _x in log.events))


class Parse(unittest.TestCase):
    def setUp(self):
        self.log = load()
        self.frames = {s: [v for t, g, v, _x in self.log.events if g == s] for s in ("L", "R")}

    def test_header(self):
        self.assertEqual(self.log.firmware, "2026-12-01-1056")
        self.assertEqual(self.log.board, "Core2")
        self.assertEqual(self.log.unknown, 1)       # "this is not a log line"
        self.assertEqual(self.log.damaged, 1)       # "ZZZ"

    def test_full_frame(self):
        f = self.frames["L"][0]
        self.assertEqual(f["L_rpm_stream"], 1320)
        self.assertAlmostEqual(f["L_adv_deg"], 22.4)
        self.assertEqual(f["L_off"], 0)
        self.assertAlmostEqual(f["L_volts_V"], 13.9)
        self.assertEqual(f["L_temp_C"], 3)
        self.assertEqual((f["L_coil12"], f["L_coil34"]), (42, 56))

    def test_junk_prefix_signed_temp(self):
        f = self.frames["R"][0]
        self.assertEqual(f["R_rpm_stream"], 1322)
        self.assertEqual(f["R_temp_C"], -11)

    def test_split_frame_joined(self):
        f = self.frames["L"][1]
        self.assertEqual(f["L_rpm_stream"], 1323)
        self.assertEqual((f["L_coil12"], f["L_coil34"]), (44, 58))

    def test_echo_cut_frame(self):
        f = self.frames["R"][1]     # 8 bytes: no 3/4 coil byte
        self.assertEqual(f["R_rpm_stream"], 1324)
        self.assertNotIn("R_coil12", f)

    def test_short_frame(self):
        f = self.frames["L"][2]     # 7-byte short form
        self.assertEqual(f["L_temp_C"], 3)
        self.assertNotIn("L_coil12", f)

    def test_switched_off(self):
        self.assertEqual(self.frames["R"][2]["R_off"], 1)

    def test_td_formats(self):
        td = [v for t, g, v, _x in self.log.events if g == "TD"]
        self.assertEqual(td[0]["td_state"], "NoSignal")          # old "TDA", no glitches
        self.assertNotIn("glitches_L", td[0])
        self.assertEqual(td[2]["td_deg"], -0.4)
        self.assertEqual((td[3]["td_deg"], td[3]["td_state"], td[3]["td_off"]), (11.0, "Alarm", "R"))
        self.assertEqual((td[3]["glitches_L"], td[3]["glitches_R"]), (1, 2))

    def test_pw_formats(self):
        pw = [v for t, g, v, _x in self.log.events if g == "PW"]
        self.assertEqual((pw[0]["supply_A"], pw[0]["usb_V"]), (0.15, 0.01))
        self.assertNotIn("bus_V_min", pw[0])
        self.assertEqual((pw[1]["bus_V_min"], pw[1]["bus_V_max"]), (13.6, 13.9))
        self.assertNotIn("loop_ms", pw[0])
        self.assertEqual((pw[1]["loop_ms"], pw[1]["loop_max_ms"]), (3.0, 612.0))
        # firmware 2026-11-27 .. 2026-12-18: bus range, no loop time
        old = la.parse("x", "PW: 20.000 5V 4.92 (4.91..4.93) chip 25.5 C bus 13.8 V (13.6..13.9)\n")
        v = [v for t, g, v, _x in old.events if g == "PW"][0]
        self.assertEqual(v["bus_V_max"], 13.9)
        self.assertNotIn("loop_ms", v)

    def test_vb(self):
        vb = [v for t, g, v, _x in self.log.events if g == "VB"]
        self.assertEqual(vb[0]["vib_2x_g"], 0.032)
        self.assertEqual((vb[1]["vib_1x_g"], vb[1]["vib_lost"]), ("", 3))

    def test_bl(self):
        bl = [v for t, g, v, _x in self.log.events if g == "BL"]
        self.assertEqual((bl[0]["screen_auto"], bl[0]["screen_pct"], bl[0]["screen_pct_min"]), (1, 56, 15))
        self.assertEqual((bl[0]["light_lux"], bl[0]["light_invalid"], bl[0]["hand_hold"]), (20.1, 2, 1))
        self.assertEqual([bl[0][k] for k in ("prox", "prox_min", "prox_max", "prox_overload", "prox_bad")],
                         [31, 26, 2047, 3, 1])
        self.assertEqual((bl[1]["prox"], bl[1]["prox_bad"], bl[1]["hand_hold"]), ("", "", 0))
        self.assertEqual((bl[1]["screen_auto"], bl[1]["light_lux"], bl[1]["screen_offset"]), (0, "", ""))

    def test_events(self):
        ev = [x for t, g, v, x in self.log.events if g == "event"]
        self.assertIn("Left write /N21", ev)
        self.assertIn("Left write /W", ev)
        self.assertTrue(any(e.startswith("Right ignition: EMAG System") for e in ev))
        self.assertTrue(any(e.startswith("CF: Left settings") for e in ev))
        self.assertTrue(any(e.startswith("PW: Start:") for e in ev))

    def test_settings(self):
        got = {(s, l): la.setting_value(l, h)[0] for t, s, l, h in self.log.settings}
        self.assertEqual(got[("L", "c")], "-4.2")      # FC = -3 steps
        self.assertEqual(got[("R", "c")], "+0.0")      # FF = 0
        self.assertEqual(got[("L", "n")], "28.0")
        self.assertEqual(got[("L", "m")], "2816")
        self.assertEqual(got[("L", "l")], "Sens")
        self.assertEqual(got[("L", "p")], "265.7")

    def test_window(self):
        log = None
        with open(LOG, encoding="utf-8") as f:
            log = la.parse("x", f.read(), 6.0, 7.1)
        self.assertTrue(all(6.0 <= e[0] <= 7.1 for e in log.events))


class Output(unittest.TestCase):
    def test_cli(self):
        with tempfile.TemporaryDirectory() as d:
            r = subprocess.run([sys.executable, SCRIPT,
                                LOG, "--out", d], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("TD alarms: 1", r.stdout)
            self.assertIn("longest pass 612 ms", r.stdout)
            self.assertIn("STALL", r.stdout)
            for n in ("LOG9999.csv", "LOG9999_settings.csv", "LOG9999.html"):
                self.assertTrue(os.path.exists(os.path.join(d, n)), n)
            rs = rows(os.path.join(d, "LOG9999.csv"))
            self.assertEqual(rs[0]["time_s"], "0.900")
            self.assertEqual(list(rs[0].keys()), ["time_s", "source"] + la.COL_NAMES + ["event"])
            # carried forward: the VB row at 7.3 s still shows the right ignition's frame from 7.0 s
            vb = next(x for x in rs if x["source"] == "VB")
            self.assertEqual(vb["R_off"], "1")
            # stale: the PW row at 20 s has no ignition values any more
            pw = [x for x in rs if x["source"] == "PW"][-1]
            self.assertEqual(pw["L_rpm_stream"], "")
            # times never go backwards
            ts = [float(x["time_s"]) for x in rs]
            self.assertEqual(ts, sorted(ts))
            with open(os.path.join(d, "LOG9999.html"), encoding="utf-8") as f:
                html = f.read()
            self.assertNotIn("__DATA__", html)
            self.assertIn('"name":"LOG9999.TXT"', html)

    def test_sparse(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run([sys.executable, SCRIPT,
                            LOG, "--out", d, "--sparse", "--no-html"], capture_output=True, check=True)
            vb = next(x for x in rows(os.path.join(d, "LOG9999.csv")) if x["source"] == "VB")
            self.assertEqual(vb["R_off"], "")
            self.assertEqual(vb["vib_rpm"], "1325")

    def test_not_a_log(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "LOG0001.TXT")
            with open(p, "w") as f:
                f.write("hello\nworld\n")
            r = subprocess.run([sys.executable, SCRIPT, p,
                                "--out", d], capture_output=True, text=True)
            self.assertIn("doesn't look like an IGN-MC log", r.stdout)
            self.assertNotEqual(r.returncode, 0)


class Summary(unittest.TestCase):
    """Summary lines from small made-up logs."""

    @staticmethod
    def frame(side, t, rpm, off):
        return f"{side}R: {t:.3f} ={rpm:04X}1000{off:02X}8C0A1818"

    def summary(self, rows):
        """rows: (t, rpm L, rpm R, off L, off R, tach L, tach R, td)"""
        lines = []
        for t, rl, rr, ol, orr, tl, tr, td in rows:
            lines += [self.frame("L", t, rl, ol), self.frame("R", t + 0.05, rr, orr)]
            if tl is not None:
                off = " off " + ("L" if ol else "") + ("R" if orr else "") if ol or orr else ""
                lines.append(f"TD: {t + 0.1:.3f} L{tl} R{tr} TD {td:+.1f} Ok G0/0{off}")
        log = la.parse("LOG0001.TXT", "\n".join(lines) + "\n")
        return "\n".join(la.summarize(log, la.series(log)))

    def test_mag_check_tach_dropout(self):
        rows = [(float(t), 1000, 1000, 0, 0, 1000, 1000, 0.0) for t in range(1, 11)]
        rows += [(11.0 + i, 940, 940, 0, 1, 940, 470 if i == 2 else 940, 5.0 + i) for i in range(4)]
        rows += [(15.0 + i, 1000, 1000, 0, 0, 1000, 1000, 0.0) for i in range(8)]
        self.assertIn("right off 4 s, rpm 1000 -> 940 (60 drop), TD +0.0 -> +8.0", self.summary(rows))

    def test_mag_check_short_or_rpm_rising(self):
        rows = [(float(t), 1500 + 40 * t, 1500 + 40 * t, 0, 0, None, None, None) for t in range(1, 11)]
        rows += [(11.0 + i, 1800, 1800, 1, 0, None, None, None) for i in range(3)]
        rows += [(14.0 + i, 1900, 1900, 0, 0, None, None, None) for i in range(10)]
        rows += [(24.0, 1850, 1850, 0, 1, None, None, None)]
        rows += [(25.0 + i, 1900, 1900, 0, 0, None, None, None) for i in range(5)]
        out = self.summary(rows)
        self.assertRegex(out, r"left off 3 s.*not steady before")
        self.assertRegex(out, r"right off 1 s, too short for an rpm drop")

    def test_mag_check_without_tach(self):
        rows = [(float(t), 1800, 1800, 0, 0, None, None, None) for t in range(1, 11)]
        rows += [(11.0 + i, 1730, 1730, 1, 0, None, None, None) for i in range(4)]
        rows += [(15.0 + i, 1800, 1800, 0, 0, None, None, None) for i in range(5)]
        self.assertIn("left off 4 s, rpm 1800 -> 1730 (70 drop)", self.summary(rows))

    def test_quick_left_right(self):
        rows = [(float(t), 1800, 1800, 0, 0, 1800, 1800, 0.0) for t in range(1, 11)]
        rows += [(11.0, 1740, 1740, 1, 0, 1740, 1740, -6.0), (12.0, 1740, 1740, 1, 0, 1740, 1740, -11.0)]
        rows += [(13.0, 1740, 1740, 0, 1, 1740, 1740, -2.0), (14.0, 1740, 1740, 0, 1, 1740, 1740, 7.0)]
        rows += [(15.0 + i, 1800, 1800, 0, 0, 1800, 1800, 0.0) for i in range(5)]
        out = self.summary(rows)
        self.assertRegex(out, r"left off 2 s.*TD \+0\.0 -> -11\.0")
        self.assertRegex(out, r"right off 2 s.*TD -11\.0 -> \+7\.0")

    def test_tach_double(self):
        rows = [(float(t), 1000, 1000, 0, 0, 2000, 1000, 0.0) for t in range(1, 40)]
        out = self.summary(rows)
        self.assertIn("reads HIGH", out)
        self.assertIn("left at 1000..1199 rpm", out)
        self.assertNotIn("in every band", out)

    def test_other_drive(self):
        real = la.os.path.relpath
        def fail(_p):
            raise ValueError("path is on mount 'E:', start on mount 'C:'")
        la.os.path.relpath = fail
        try:
            self.assertEqual(la.short_path("E:/LOG0003.csv"), "E:/LOG0003.csv")
        finally:
            la.os.path.relpath = real


if __name__ == "__main__":
    unittest.main()
