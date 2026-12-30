#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""The whole unit, tested like a person uses it: taps and swipes on the screen, the web page's requests,
engine and ignitions from the simulator. Every group has its own simulator; all run at the same time (about a minute).

  python3 simulator/test/sim_test.py              all groups
  python3 simulator/test/sim_test.py Settings     one group
  --web                                           the browser version, in Node
  --sanitize                                      with the address and undefined behaviour checks
"""
import glob
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import build  # noqa: E402

BUILD = build.OUT
WEB = "--web" in sys.argv


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Sim:
    def __init__(self):
        self.dir = tempfile.mkdtemp(prefix="ignmc-sim-")
        self.port = free_port()
        self.log = open(os.path.join(self.dir, "out.txt"), "w")
        self.proc = subprocess.Popen((["node", os.path.join(HERE, "web_bridge.js"), os.path.join(BUILD, "core.js")] if WEB
                                      else [os.path.join(BUILD, build.EXE)]) + ["--data", self.dir, "--window", os.devnull,
                                      "--port", str(self.port)], stdout=self.log, stderr=self.log)
        self.until(lambda: self.pages(), "first page", 15)

    def end(self):
        self.proc.terminate()
        self.proc.wait(10)
        self.log.close()
        return open(os.path.join(self.dir, "out.txt")).read()

    # --- the simulator's own side
    def http(self, port, path, body=None, headers=None):
        r = urllib.request.Request("http://127.0.0.1:%d%s" % (port, path), body.encode() if isinstance(body, str) else body, headers or {})
        try:
            with urllib.request.urlopen(r, timeout=10) as f:
                return f.status, f.read()
        except urllib.error.HTTPError as e:
            return e.code, e.read()

    def web_http(self, path, body=None, headers=None):
        return self.http(self.port, path, body, headers)

    def state(self):
        for _ in range(100):                   # not there for a moment while the unit restarts
            try:
                return json.loads(self.http(self.port, "/state")[1])
            except (OSError, ValueError):
                time.sleep(0.05)
        raise AssertionError("simulator gone")

    def do(self, path, body):
        code, t = self.http(self.port, path, body, {"X-IGN-MC-SIM": "1"})
        assert code == 204, (path, body, code, t)

    def set(self, **kv):                       # L_ign=0 -> L.ign=0
        self.do("/set", "\n".join("%s=%s" % (k.replace("_", "."), v) for k, v in kv.items()))

    def until(self, f, what, t=10):
        end = time.time() + t
        while True:
            try:
                v = f()
            except (OSError, ValueError, struct.error):   # struct.error: a file caught half written
                v = None
            if v:
                return v
            if time.time() > end:
                raise AssertionError("not within %d s: %s" % (t, what))
            time.sleep(0.05)

    def stays(self, f, what, t):
        end = time.time() + t
        while time.time() < end:
            assert f(), what
            time.sleep(0.1)

    def wire(self):
        return self.http(self.port, "/wire")[1].decode().split("\n")

    # --- the screen
    def pages(self):
        """(number of the page shown, number of pages) from the dots at the bottom; None: no dots."""
        d = self.http(self.port, "/frame")[1]
        row = 233
        runs, inside = [], False
        for x in range(320):
            v = d[(row * 320 + x) * 2] << 8 | d[(row * 320 + x) * 2 + 1]
            if v and not inside:
                runs.append(0)
            inside = v != 0
            if inside:
                runs[-1] = max(runs[-1], v)
        white = [i for i, v in enumerate(runs) if v == 0xFFFF]
        return (white[0] + 1, len(runs)) if len(white) == 1 else None

    def tap(self, x, y):
        self.do("/touch", "%d %d 1\n%d %d 1\n%d %d 0" % (x, y, x, y, x, y))
        time.sleep(0.15)

    def swipe(self, left=True):
        xs = range(270, 40, -20) if left else range(50, 280, 20)
        self.do("/touch", "\n".join("%d 120 1" % x for x in xs) + "\n%d 120 0" % xs[-1])
        time.sleep(0.25)

    # --- the unit's web page
    def web(self):
        return json.loads(self.web_http("/api/state")[1])

    def post(self, path, **kv):
        code, t = self.web_http("/api/" + path, urllib.parse.urlencode(kv), {"X-IGN-MC": "1"})
        return code, t.decode()

    def weblog(self):
        return self.web_http("/api/log")[1].decode()

    def upload(self, data, name="x.m5fw"):
        b = "----simtest"
        body = ("--%s\r\nContent-Disposition: form-data; name=\"f\"; filename=\"%s\"\r\nContent-Type: application/octet-stream\r\n\r\n"
                % (b, name)).encode() + data + ("\r\n--%s--\r\n" % b).encode()
        try:
            code, t = self.web_http("/api/update", body, {"X-IGN-MC": "1", "X-Size": str(len(data)),
                                                                     "Content-Type": "multipart/form-data; boundary=" + b})
            return code, t.decode()
        except (urllib.error.URLError, OSError):
            return 0, ""                       # refused in the middle of the file

    def restarted(self, f, what, t=15):
        """f() makes the unit restart: wait until it is up again."""
        before = self.state()["up"]
        f()
        self.until(lambda: self.state()["up"] < before, what, t)
        self.until(self.pages, "page after the restart", 15)


class Settings(Sim):
    """BASE by touch and web, a differing ignition, a silent one, kept over restarts."""

    def flash(self, side):
        return self.state()["p"][side]["flash"]

    def run(self):
        assert self.pages() == (3, 5), self.pages()                 # engine stopped: Config
        self.until(lambda: self.web()["cfg"]["sides"][0]["fresh"] and self.web()["cfg"]["sides"][1]["fresh"], "both read", 15)
        assert self.web()["base"] is None
        code, page = self.web_http("/web")
        assert code == 200 and b"/api/state" in page and page.rstrip().endswith(b"</html>")
        assert self.web_http("/web", None, {"Host": "evil.example"})[0] == 403
        self.until(lambda: "No BASE" in self.weblog(), "log line")
        time.sleep(1)
        self.tap(250, 22), self.tap(250, 22)                        # Store as BASE, Sure?
        self.until(lambda: self.web()["base"], "BASE stored by touch")
        assert self.post("base", act="save", n=22, bn=999)[0] == 409   # an older BASE number
        assert self.web_http("/api/base", "act=save&n=22")[0] == 403   # not from the page
        code, t = self.post("base", act="save", n=22, c=-3)
        assert code == 200, t
        self.until(lambda: self.flash(0)[:2] == [-3, 22] and self.flash(1)[:2] == [-3, 22], "written to both", 20)
        self.until(lambda: self.web()["cfg"]["w"] == "done", "write done", 10)
        w = [x[2:] for x in self.wire()]
        assert "/N22" in w and "/C-3" in w and w.count("/W") == 2, w[-40:]
        assert max(i for i, x in enumerate(w) if x in ("/N22", "/C-3")) < len(w) - w[::-1].index("/W")

        assert self.post("display", vm=0, vr=2000, so=3)[0] == 400
        self.set(L_n=17)                                            # someone else changed the left
        self.until(lambda: "n" in self.web()["cfg"]["sides"][0]["x"], "left differs", 25)
        self.stays(lambda: not self.state()["so"], "discrete alert output: only the TD alarm", 3)
        assert self.post("display", vm=0, vr=2000, so=2)[0] == 204  # also when not on BASE
        self.until(lambda: self.state()["so"] and self.web()["so"]["why"] == 2, "discrete alert output on", 5)
        assert not self.web()["cfg"]["sides"][1]["x"]
        code, t = self.post("base", act="write", sides=1)
        assert code == 200, t
        self.until(lambda: self.flash(0)[1] == 22, "left written back", 15)
        self.until(lambda: not self.web()["cfg"]["sides"][0]["x"], "left fine again", 25)
        assert not self.state()["so"] and "Discrete alert output off: not on BASE cleared" in self.weblog()
        self.set(L_n=17)                                            # also with the engine turning
        self.until(lambda: self.state()["so"], "discrete alert output on again", 25)
        self.set(run=1, rpm=1800)
        self.until(lambda: self.web()["locked"], "locked", 5)
        self.stays(lambda: self.state()["so"], "discrete alert output stays on", 3)
        self.set(run=0)
        self.until(lambda: self.pages() == (2, 6), "all pages again, and Timing for the way back", 15)
        self.swipe()
        self.until(lambda: self.pages() == (3, 6), "Timing page")
        self.swipe()
        self.until(lambda: self.web()["cfg"]["on"] and self.web()["cfg"]["sides"][0]["fresh"], "Config again", 25)
        assert self.post("base", act="write", sides=1)[0] == 200
        self.until(lambda: not self.state()["so"] and self.flash(0)[1] == 22 and not self.web()["cfg"]["sides"][0]["x"], "fine again", 30)

        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        assert self.web()["base"]["n"] == 22
        self.set(R_loss=100)
        self.until(lambda: not self.web()["cfg"]["sides"][1]["live"], "right silent", 10)
        self.set(R_loss=0, R_power=0)
        self.set(R_late=1, R_power=1)
        self.until(lambda: self.web()["cfg"]["sides"][1]["live"], "late ignition answers", 25)


class Flight(Sim):
    """Engine start, lock, timing alarm, mag check, tach lost, presets."""

    def td(self):
        lines = [x for x in self.weblog().split("\n") if x.startswith("TD:")]
        return lines[-1] if lines else ""

    def run(self):
        self.until(lambda: all(s["fresh"] for s in self.web()["cfg"]["sides"]), "both read", 15)
        assert self.post("base", act="save", n=20)[0] == 200
        self.until(lambda: self.web()["cfg"]["w"] != "idle" and self.wire().count("R /W") == 1, "BASE written", 20)
        time.sleep(1.5)
        code, t = self.post("presets", on=1, n1="LOP", a1=22, s1=0)
        assert code == 204, t
        self.set(run=1, rpm=1800, td=3)
        self.until(lambda: self.web()["locked"], "locked", 5)
        self.until(lambda: self.pages() == (2, 3), "E-Mag, with Brightness and Timing left", 5)
        assert self.post("base", act="save", n=22)[0] == 423
        self.until(lambda: "TD +3.0 Ok" in self.td(), "reading 3 degrees", 12)
        assert self.post("status", test=1)[0] == 204                # the test, engine turning
        self.until(lambda: self.state()["so"], "discrete alert output test", 2)
        self.until(lambda: not self.state()["so"], "test over", 7)
        self.until(lambda: any("L%d R%d " % (n, n) in self.td() for n in (1799, 1800, 1801)), "1800 rpm")

        self.set(L_ign=0)                                           # mag check
        self.until(lambda: "off L" in self.td(), "left shown off", 5)
        self.stays(lambda: "Alarm" not in self.td(), "no alarm in a mag check", 5)
        self.set(L_ign=1)
        self.until(lambda: "off" not in self.td() and "+3.0 Ok" in self.td(), "both on", 12)

        self.set(td=9)
        self.until(lambda: "Alarm" in self.td(), "alarm", 8)
        self.until(lambda: self.state()["so"], "discrete alert output on", 2)
        self.set(td=0)
        self.until(lambda: "Alarm" not in self.td() and not self.state()["so"], "alarm over", 8)
        self.set(R_tach=0)
        self.until(lambda: "RightLost" in self.td(), "right tach lost", 5)
        self.set(R_tach=1)

        self.tap(160, 262)                                          # below the screen: no buttons on a CoreS3
        assert self.pages() == (2, 3)
        self.swipe()                                                # the Timing page while turning
        self.until(lambda: self.pages() == (3, 3), "Timing page")
        self.until(lambda: "TD -0.0 Ok" in self.td() or "TD +0.0 Ok" in self.td(), "settled", 12)
        time.sleep(3)
        self.tap(240, 190)
        time.sleep(0.5)
        if self.state()["p"][0]["ram"][1] != 22:
            self.tap(240, 190)
        self.until(lambda: [p["ram"][1] for p in self.state()["p"]] == [22, 22], "preset in both", 20)
        assert [p["flash"][1] for p in self.state()["p"]] == [20, 20]   # never stored
        w = self.web()                                              # what the web page's table shows meanwhile
        assert not w["cfg"]["on"] and [s["run"] for s in w["cfg"]["sides"]] == ["p1", "p1"] and w["tp"]["p"][0]["n"] == 22
        self.set(L_ign=0, R_ign=0)                                  # engine stops with both off
        self.until(lambda: not self.web()["locked"] and self.state()["rpm"] == 0, "unlocked", 15)
        self.until(lambda: "VB:" in self.weblog(), "vibration lines")


class Interrupted(Sim):
    """This unit restarts in the middle of a timing switch: it says so on the Timing page; the E-Mag page's red tag leads there."""

    def adv(self):
        return [p["ram"][1] for p in self.state()["p"]]

    def twice(self, x):                        # a set's button, then "Sure?"
        self.tap(x, 190)
        time.sleep(0.4)
        self.tap(x, 190)

    def cut(self):
        self.until(lambda: self.pages() == (3, 3), "Timing page")
        self.until(lambda: "Left runs BASE (" in self.weblog() and "Right runs BASE (" in self.weblog(), "timing read", 12)
        time.sleep(1)
        self.twice(240)
        self.until(lambda: self.adv() == [22, 20], "left on the preset", 8)
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")

    def run(self):
        self.until(lambda: all(s["fresh"] for s in self.web()["cfg"]["sides"]), "both read", 15)
        assert self.post("base", act="save", n=20)[0] == 200
        self.until(lambda: self.web()["cfg"]["w"] != "idle" and self.wire().count("R /W") == 1, "BASE written", 20)
        time.sleep(1.5)
        code, t = self.post("presets", on=1, n1="LOP", a1=22, s1=0)
        assert code == 204, t
        self.set(run=1, rpm=1800)
        self.until(lambda: self.pages() == (2, 3), "E-Mag", 8)
        self.tap(110, 40)                                           # no red tag: nothing to open
        assert self.pages() == (2, 3)
        self.swipe()
        self.cut()
        assert self.pages() == (3, 3), "starts on the Timing page"
        assert "cut off a timing switch" in self.weblog()
        self.until(lambda: "Right runs BASE" in self.weblog() and "Left runs LOP" in self.weblog(), "both read", 12)
        self.stays(lambda: self.adv() == [22, 20], "nothing sent by itself", 2)
        self.swipe(False)
        self.until(lambda: self.pages() == (2, 3), "E-Mag")
        time.sleep(1)
        self.tap(110, 10)                                           # the red tag
        self.until(lambda: self.pages() == (3, 3), "Timing page by the tag")
        time.sleep(0.5)
        self.twice(80)
        self.until(lambda: self.adv() == [20, 20] and "Timing now BASE" in self.weblog(), "both on BASE", 12)
        self.swipe(False)
        time.sleep(1)
        self.tap(110, 10)                                           # settled: the tag is gone
        assert self.pages() == (2, 3)
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        assert self.pages() == (2, 3), "E-Mag again"
        self.swipe()                                                # the same with the engine stopped at the restart
        self.until(lambda: self.pages() == (3, 3), "Timing page")
        self.until(lambda: "Right runs BASE (" in self.weblog() and "Left runs BASE (" in self.weblog(), "both read", 12)
        self.set(run=0)
        self.until(lambda: not self.web()["locked"], "unlocked", 15)
        self.twice(240)
        self.until(lambda: self.adv() == [22, 20], "left on the preset", 8)
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        self.until(lambda: self.web()["cfg"]["on"], "Config page")
        self.until(lambda: [s["run"] for s in self.web()["cfg"]["sides"]] == ["p1", "base"], "both compared", 15)


class Running(Sim):
    """Settings changed by someone else, and the unit switched on with the engine running: found without the Config page."""

    def run(self):
        self.until(lambda: all(s["fresh"] for s in self.web()["cfg"]["sides"]), "both read", 15)
        assert self.post("base", act="save", n=20)[0] == 200
        self.until(lambda: self.wire().count("R /W") == 1, "BASE written", 20)
        time.sleep(1.5)
        assert self.post("display", vm=0, vr=2000, so=2)[0] == 204  # the alert output also when not on BASE
        self.set(run=1, rpm=1800)
        self.until(lambda: self.pages() == (2, 2), "E-Mag, no Timing page", 8)
        self.until(lambda: self.weblog().count("max RPM and tach ppr as BASE") == 2, "both compared", 12)
        assert not self.state()["so"]
        self.set(R_m=5)                                             # max rpm: can't be put right in flight
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        self.until(lambda: "Right not on BASE: Max RPM 1280" in self.weblog(), "max rpm found", 12)
        self.until(lambda: self.state()["so"] and self.web()["so"]["why"] == 2, "discrete alert output on", 5)
        assert self.pages() == (2, 2)
        self.tap(110, 10)                                           # nothing to open
        assert self.pages() == (2, 2)
        self.set(L_n=17)                                            # max ADV: the Timing page can
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        self.until(lambda: "Left runs no known set" in self.weblog(), "max ADV found", 12)
        self.until(lambda: self.pages() == (2, 3), "Timing page there", 5)
        time.sleep(4)
        self.tap(110, 10)
        self.until(lambda: self.pages() == (3, 3), "Timing page by the tag")
        time.sleep(0.5)
        self.tap(80, 190)
        time.sleep(0.4)
        self.tap(80, 190)
        self.until(lambda: self.state()["p"][0]["ram"][1] == 20, "left back on BASE", 12)
        assert self.state()["p"][0]["flash"][1] == 17 and not any("/W" in x for x in self.wire()[-40:])


class Storage(Sim):
    """SD log, its download, firmware updates over the web and from the card, rollback."""

    def fw(self, name):
        return open(glob.glob(os.path.join(self.dir, "sd", name))[0], "rb").read()

    def otadata(self):
        """(slot to start, its state): 1 on trial, 2 good."""
        boot, *st = struct.unpack("<3i", open(self.dir + "/cores3/otadata.bin", "rb").read())
        return boot, st[boot]

    def run(self):
        assert self.pages() == (3, 5)
        self.swipe()
        assert self.pages() == (4, 5), self.pages()                 # Setup
        time.sleep(0.5)
        self.tap(60, 176)                                           # Log to SD card
        self.until(lambda: glob.glob(self.dir + "/sd/LOG0001.TXT"), "log file")
        self.swipe(False)
        time.sleep(3)
        code, t = self.web_http("/api/logs")
        logs = json.loads(t)
        assert code == 200 and logs["files"][0]["n"] == "LOG0001.TXT", logs
        code, got = self.web_http("/api/logfile?n=LOG0001.TXT")
        assert code == 200 and len(got) > 300
        self.until(lambda: open(self.dir + "/sd/LOG0001.TXT", "rb").read().startswith(got), "the same on the card", 3)
        assert self.web_http("/api/logfile?n=../world.bin")[0] == 400

        assert self.upload(b"no firmware at all" * 1000)[0] in (0, 400)
        assert self.upload(self.fw("ign-mc-2030*"))[0] in (0, 400)
        self.until(lambda: "another board" in self.web()["upd"]["msg"], "Core2 image refused")
        code, t = self.upload(self.fw("ign-mc-cores3-2030*"))
        assert code == 202, (code, t)
        assert self.web()["upd"]["wait"]
        self.tap(92, 160)                                           # Cancel
        self.until(lambda: not self.web()["upd"]["wait"], "cancelled")
        assert self.upload(self.fw("ign-mc-cores3-2030*"))[0] == 202
        time.sleep(0.5)
        self.restarted(lambda: self.tap(225, 160), "installed from the web")
        self.until(lambda: "slot app1" in self.weblog(), "runs from the other slot")
        # restarted too early: back to the slot before
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        self.until(lambda: "slot app0" in self.weblog(), "rolled back")

        self.until(lambda: self.pages() == (3, 5), "Config", 5)     # from the card, and confirmed this time
        self.swipe()
        time.sleep(1)
        self.tap(80, 103)                                           # the third file is the Core2's: refused
        self.tap(110, 138)
        self.until(lambda: "refused: Firmware for another board" in self.weblog(), "Core2 file refused")
        self.tap(92, 160)                                           # OK
        self.tap(80, 50)                                            # the first: this board's newest
        self.tap(110, 138)                                          # Install selected
        time.sleep(0.5)
        self.restarted(lambda: self.tap(225, 160), "installed from the card", 20)
        self.until(lambda: "slot app1" in self.weblog(), "other slot")
        self.until(lambda: self.otadata()[1] == 2, "confirmed", 20)
        self.restarted(lambda: self.do("/unit", "restart"), "restart button")
        self.until(lambda: "slot app1" in self.weblog(), "stays there")
        self.until(lambda: len(glob.glob(self.dir + "/sd/LOG*")) == 5, "one log per start", 5)
        self.set(card=0)
        self.until(lambda: json.loads(self.web_http("/api/logs")[1])["files"] == [], "card out")


class Unit(Sim):
    """Every page, sizes of the brightness, power, Wi-Fi off, factory reset."""

    def run(self):
        for n in (4, 5):
            self.swipe()
            assert self.pages() == (n, 5), (n, self.pages())
        self.swipe()
        assert self.pages() == (5, 5)                               # the last one
        assert self.state()["tones"][-1][1] == 600                  # the low tone
        for n in (4, 3, 2, 1):
            self.swipe(False)
            assert self.pages() == (n, 5), (n, self.pages())
        full = self.state()["dldo"]
        self.tap(240, 58)                                           # Auto
        self.set(lux=3)
        self.until(lambda: self.state()["dldo"] < full - 0.2, "darker", 25)
        dark = self.state()["dldo"]
        self.set(hand=1)
        time.sleep(0.6)
        self.set(lux=10000)
        self.stays(lambda: self.state()["dldo"] == dark, "held while a hand is near", 4)
        self.set(hand=0)
        self.until(lambda: self.state()["dldo"] > dark + 0.3, "brighter", 25)

        self.set(bus=11.0, dimmer=5)
        self.until(lambda: abs(self.web()["bus"] - 11.0) < 0.15 and abs(self.web()["dim"]["v"] - 5) < 0.1, "voltages")
        # main power off and on: the lighting bus goes, the screen never dims on the way
        self.set(dimmer=8.2)
        self.until(lambda: self.web()["dim"]["v"] > 8.1, "8.2 V")
        assert self.post("dimmer", act="save", pts="1.9:17,8.2:95", on=1)[0] == 204
        self.until(lambda: self.web()["dim"]["act"] and self.web()["dim"]["pct"] >= 94, "lighting bus in control", 5)
        for volts, act in ((0, 0), (8.2, 1), (0, 0)):
            self.set(dimmer=volts)
            seen, end = [], time.time() + 3
            while time.time() < end:
                seen.append(self.web()["dim"])
                time.sleep(0.1)
            assert seen[-1]["act"] == act and min(d["pct"] for d in seen) > 80, (volts, [d["pct"] for d in seen])
        assert self.weblog().count("Lighting bus drop, V every 50 ms: 8.2") == 2, self.weblog()
        assert self.post("dimmer", act="lb", on=0)[0] == 204
        self.set(dimmer=5)
        nvs, old = os.path.join(self.dir, "cores3", "nvs.bin"), b""
        for v in (30, 35, 40, 45, 25, 30, 35, 20):          # stored when the answer comes: the page may be closed then
            assert self.post("display", coil=1, vm=0, vr=2000, rs=2, rc=1500, bmin=v)[0] == 204
            with open(nvs, "rb") as f:
                new = f.read()
            assert new != old, "answered before it was stored"
            old = new
        assert self.post("display", coil=1, vm=0, vr=9999)[0] == 400
        assert self.post("status", test=1)[0] == 204
        self.until(lambda: self.state()["so"], "discrete alert output test")

        self.do("/unit", "off")
        self.until(lambda: not self.state()["on"], "off")
        self.set(revb=0)
        self.do("/unit", "on")
        self.until(lambda: self.state()["on"] and self.pages(), "on again", 15)
        assert self.web()["adapter"] == "A" and self.web()["disp"]["bmin"] == 20
        assert self.post("display", coil=1, vm=2, vr=2000)[0] == 204

        assert self.post("reset", wifi=1)[0] == 204
        time.sleep(0.5)
        self.tap(225, 160)
        time.sleep(0.2)
        self.restarted(lambda: self.tap(225, 160), "factory reset")
        assert self.state()["wifi"] == 0                            # Off, as on a new unit
        try:
            assert self.web_http("/api/state")[0] != 200
        except (urllib.error.URLError, OSError):
            pass
        self.swipe(), self.swipe()
        assert self.pages() == (5, 5)
        self.tap(120, 45)                                           # AP
        self.until(lambda: self.web()["disp"]["vm"] == 0, "web page back, settings as new")


GROUPS = {c.__name__: c for c in (Settings, Flight, Running, Interrupted, Storage, Unit)}


def main():
    global BUILD
    names = [a for a in sys.argv[1:] if not a.startswith("-")] or list(GROUPS)
    BUILD = build.build_web() if WEB else build.build("--sanitize" in sys.argv)
    results = {}

    def one(name):
        s, err = None, ""
        t = time.time()
        try:
            s = GROUPS[name]()
            s.run()
            assert s.proc.poll() is None, "the simulator ended"
        except Exception:
            err = traceback.format_exc()
        if s:
            try:
                out = s.end()
                if "runtime error" in out or "Sanitizer" in out:
                    err += "\n" + out
                if err:
                    err += "\nKept for a look: " + s.dir
                else:
                    shutil.rmtree(s.dir)
            except Exception:
                err += traceback.format_exc()
        results[name] = err
        print("%s %s (%.0f s)" % ("FAIL" if err else "ok  ", name, time.time() - t), flush=True)

    threads = [threading.Thread(target=one, args=(n,)) for n in names]
    [t.start() for t in threads]
    [t.join() for t in threads]
    for n, e in results.items():
        if e:
            print("\n=== %s\n%s" % (n, e))
    sys.exit(1 if any(results.values()) else 0)


if __name__ == "__main__":
    main()
