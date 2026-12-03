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

    def test_vb(self):
        vb = [v for t, g, v, _x in self.log.events if g == "VB"]
        self.assertEqual(vb[0]["vib_2x_g"], 0.032)
        self.assertEqual((vb[1]["vib_1x_g"], vb[1]["vib_lost"]), ("", 3))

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


if __name__ == "__main__":
    unittest.main()
