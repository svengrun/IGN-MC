#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""IGN-MC log analyzer: SD / web log files -> CSV, settings CSV, summary and an HTML chart page.

Python 3.8 or newer, standard library only.

    python3 log_analyzer.py                      # every LOG*.TXT and log zip in this folder
    python3 log_analyzer.py LOG0003.TXT          # one log
    python3 log_analyzer.py IGN-MC-logs-2026-11-27.zip
    python3 log_analyzer.py LOG0003.TXT --from 200 --to 400
    python3 log_analyzer.py --list               # what the columns mean

For each log it writes, next to the log (or in a folder named after the zip):
    LOGnnnn.csv           one row per logged value line, at its own time stamp
    LOGnnnn_settings.csv  every settings reply from the ignitions, decoded
    LOGnnnn.html          interactive chart page (open in any browser, works offline)
and prints a short summary (also shown on the chart page).

Times are seconds since the unit was switched on (the unit has no clock).
"""

import argparse
import bisect
import csv
import json
import os
import re
import statistics
import sys
import webbrowser
import zipfile
from html import escape

VERSION = "dev"             # build.py stamps the release version here

# ----------------------------------------------------------------------------------------------
# Decoding, as in the firmware (lib/Emag/src/EmagProtocol.h). Change here if the firmware does.
# ----------------------------------------------------------------------------------------------
DEG_PER_STEP = 1.4          # advance steps (stream byte 2, n, c)
PROP_DEG_PER_STEP = 1.406   # p reply, first byte
RPM_PER_STEP = 256          # m reply


def pmag_volts(raw):        # stream volt byte and w reply: the ignition's own supply
    return round(raw / 10.0 + 0.5, 1)


def shift_steps(raw):       # c reply: one's complement for negatives (FE = -1, FF = 0)
    return raw - 0xFF if raw > 0xF5 else raw


def signed8(raw):           # stream temperature byte crosses 0 (seen in flight logs)
    return raw - 256 if raw > 127 else raw


LED_MODES = {0: "Kill", 1: "Mode", 2: "Diag", 3: "Sens"}

# How long a value stays valid in the carried-forward CSV after its last line (s).
LOOP_STALL_MS = 500        # a longer pass of the unit's loop restarts the TD
STALE_S = {"L": 3.0, "R": 3.0, "TD": 3.0, "PW": 15.0, "VB": 15.0, "BL": 15.0}

# ----------------------------------------------------------------------------------------------
# Columns: name, unit, group, description. The order is the CSV order.
# ----------------------------------------------------------------------------------------------
SIDE_COLS = [
    ("rpm_stream", "rpm", "rpm reported by the ignition (serial data)"),
    ("adv_deg", "deg", "target advance (steps x 1.4)"),
    ("off", "0/1", "1 = ignition reports itself switched off (P-lead grounded, mag check)"),
    ("volts_V", "V", "ignition supply: its generator, or the bus while that is higher (raw/10 + 0.5)"),
    ("temp_C", "C", "P-Mag temperature, NOT CALIBRATED: the signed byte as reported, accuracy unknown"),
    ("coil12", "0-100", "coil bar cylinders 1/2, as on the screen (raw x 2)"),
    ("coil34", "0-100", "coil bar cylinders 3/4, as on the screen (raw x 2)"),
    ("byte3", "raw", "stream byte 3, meaning not known (looks like load / MAP)"),
]
COLUMNS = []
for _s, _side in (("L", "left"), ("R", "right")):
    for _n, _u, _d in SIDE_COLS:
        COLUMNS.append((f"{_s}_{_n}", _u, _s, f"{_side}: {_d}"))
COLUMNS += [
    ("L_rpm_tach", "rpm", "TD", "left: rpm measured from the tach pulses"),
    ("R_rpm_tach", "rpm", "TD", "right: rpm measured from the tach pulses"),
    ("td_deg", "deg", "TD", "timing divergence, + = left fires first (blank when not armed)"),
    ("td_state", "", "TD", "Ok, Alarm, Settling, Low, NoSignal, LeftLost, RightLost, RpmDiffer, PprMismatch"),
    ("td_off", "", "TD", "side(s) shown as OFF on the screen: L, R or LR"),
    ("glitches_L", "count", "TD", "left tach edges dropped as noise (< 2 ms) since power-on"),
    ("glitches_R", "count", "TD", "right tach edges dropped as noise since power-on"),
    ("supply_5V", "V", "PW", "unit's 5 V input from the adapter board, 10 s average"),
    ("supply_5V_min", "V", "PW", "lowest 5 V in those 10 s"),
    ("supply_5V_max", "V", "PW", "highest 5 V in those 10 s"),
    ("supply_A", "A", "PW", "current drawn from the 5 V input (Core2 v1.0 only)"),
    ("usb_V", "V", "PW", "USB-C voltage (Core2 v1.0 only)"),
    ("chip_C", "C", "PW", "power chip temperature"),
    ("bus_V", "V", "PW", "aircraft bus voltage"),
    ("bus_V_min", "V", "PW", "lowest bus voltage in those 10 s (since fw 2026-11-27)"),
    ("bus_V_max", "V", "PW", "highest bus voltage in those 10 s (since fw 2026-11-27)"),
    ("dim_V", "V", "PW", "lighting bus (panel dimmer) voltage, adapter rev B only"),
    ("loop_ms", "ms", "PW", "unit's main loop: average pass in those 10 s (since fw 2026-12-19)"),
    ("loop_max_ms", "ms", "PW", "unit's main loop: longest pass in those 10 s (since fw 2026-12-19)"),
    ("vib_rpm", "rpm", "VB", "rpm of the vibration window (CoreS3 only)"),
    ("vib_rms_g", "g", "VB", "vibration, total RMS over 1 s"),
    ("vib_1x_g", "g", "VB", "vibration at crank speed (1x)"),
    ("vib_2x_g", "g", "VB", "vibration at twice crank speed (2x)"),
    ("vib_lost", "count", "VB", "vibration windows lost since the last line"),
    ("screen_auto", "0/1", "BL", "1 = screen brightness on Auto, 0 = Manual or lighting bus (CoreS3 only)"),
    ("screen_lbus", "0/1", "BL", "1 = the lighting bus (panel dimmer) sets the brightness, adapter rev B only"),
    ("screen_pct", "%", "BL", "screen brightness"),
    ("screen_pct_min", "%", "BL", "lowest screen brightness in those 10 s"),
    ("screen_pct_max", "%", "BL", "highest screen brightness in those 10 s"),
    ("screen_offset", "points", "BL", "Auto or lighting bus offset (blank on Manual)"),
    ("light_lux", "lux", "BL", "light sensor: latest reading (blank = none usable)"),
    ("light_lux_min", "lux", "BL", "lowest reading in those 10 s"),
    ("light_lux_max", "lux", "BL", "highest reading in those 10 s"),
    ("light_ch0", "count", "BL", "light sensor: visible + infrared as counted"),
    ("light_ch1", "count", "BL", "light sensor: infrared as counted"),
    ("light_gain", "x", "BL", "light sensor: gain of that reading"),
    ("light_invalid", "count", "BL", "readings not valid in those 10 s: marked by the sensor, or overloaded"),
    ("prox", "count", "BL", "proximity sensor: latest reading, more = closer (blank on Manual or with the hand hold off)"),
    ("prox_min", "count", "BL", "lowest proximity reading in those 10 s"),
    ("prox_max", "count", "BL", "highest proximity reading in those 10 s"),
    ("prox_overload", "count", "BL", "proximity readings overloaded by strong light in those 10 s"),
    ("prox_bad", "count", "BL", "garbled proximity readings in those 10 s (left out)"),
    ("hand_hold", "0/1", "BL", "1 = brightness held because a hand was near"),
]
COL_NAMES = [c[0] for c in COLUMNS]

SETTING_NAMES = {
    "c": ("ADV shift", "deg"), "n": ("Max ADV", "deg"), "m": ("Max RPM", "rpm"),
    "d": ("Start delay", ""), "t": ("Tach ppr", ""), "l": ("LED mode", ""),
    "u": ("P-Mag firmware", ""), "w": ("Ignition volts", "V"), "p": ("Prop angle", "deg"),
    "z": ("Max temperature ever (not calibrated)", "C"), "e": ("Temperature (not calibrated)", "C"),
}

# ----------------------------------------------------------------------------------------------
# Parsing
# ----------------------------------------------------------------------------------------------
LINE_RE = re.compile(r"^([A-Z]{2,3}): (\d+\.\d+) ?(.*)$")
TD_RE = re.compile(r"^L(-?\d+) R(-?\d+) TDA? (\S+) (\w+)(?: G(\d+)/(\d+))?(?: off (LR|L|R))?\s*$")
PW_RE = re.compile(r"^5V ([\d.]+) \(([\d.]+)\.\.([\d.]+)\)(?: ([\d.]+) A)?(?: USB ([\d.]+) V)? "
                   r"chip (-?[\d.]+) C bus ([\d.]+) V(?: \(([\d.]+)\.\.([\d.]+)\))?(?: dim ([\d.]+) V)?"
                   r"(?: loop ([\d.]+) max ([\d.]+) ms)?\s*$")
VB_RE = re.compile(r"^rpm (\d+) rms ([\d.]+) 1x (\S+) 2x (\S+) g(?: lost (\d+))?\s*$")
BL_RE = re.compile(r"^(auto|manual|lighting-bus) (\d+) % \((\d+)\.\.(\d+)\)(?: offset ([+-]\d+))? "
                   r"light (?:--|([\d.]+) lux \(([\d.]+)\.\.([\d.]+)\)) "
                   r"counts (\d+)/(\d+) gain (\d+) invalid (\d+)"
                   r"(?: prox (?:--|(\d+) \((\d+)\.\.(\d+)\)) overload (\d+) bad (\d+))?( held)?\s*$")
REPLY_RE = re.compile(r"^([a-z])([0-9A-F]{2}|[0-9A-F]{4})/?$")
HEX_RE = re.compile(r"^[0-9A-F]+$")
WRITE_RE = re.compile(r"^/([CDLMNT]-?\d+|W)\s*$")
RUN_RE = re.compile(r"Running (\S+)(?: on (\S+))?")
ADAPTER_RE = re.compile(r"^Adapter: (?:rev ([AB])|unclear)")


class Log:
    def __init__(self, name):
        self.name = name
        self.events = []        # (t, group, {col: value} or None, event text or None)
        self.settings = []      # (t, side, letter, raw hex)
        self.damaged = 0        # stream / reply pieces that could not be decoded
        self.unknown = 0        # lines that are not IGN-MC log lines
        self.lines = 0
        self.firmware = ""
        self.board = ""
        self.adapter = ""       # "A" or "B" from the FW: Adapter: line (since the rev B firmware)
        self.status_on = {}     # discrete alert output switched on: reason -> count


def decode_frame(hexs):
    b = bytes.fromhex(hexs)
    n = len(b)
    v = {}
    if n >= 2:
        v["rpm_stream"] = (b[0] << 8) | b[1]
    if n >= 3:
        v["adv_deg"] = round(b[2] * DEG_PER_STEP, 1)
    if n >= 4:
        v["byte3"] = b[3]
    if n >= 5:
        v["off"] = 1 if b[4] == 1 else 0
    if n >= 6:
        v["volts_V"] = pmag_volts(b[5])
    if n >= 7:
        v["temp_C"] = signed8(b[6])
    if n >= 9:
        v["coil12"] = b[7] * 2      # the screen fills the bar at 100
        v["coil34"] = b[8] * 2
    return v


def clean_frame_text(s):
    """'<FE>=0714...' -> '0714...', '=00000E1F0186/I0' -> '00000E1F0186'."""
    i = s.find("=")
    s = s[i + 1:]
    j = s.find("/")
    if j >= 0:
        s = s[:j]
    return s.strip()


def parse(name, text, t_from=None, t_to=None):
    log = Log(name)
    raw = []    # (t, type, rest)
    for line in text.splitlines():
        line = line.rstrip("\r\n")
        if not line:
            continue
        m = LINE_RE.match(line)
        if not m:
            log.unknown += 1
            continue
        log.lines += 1
        raw.append((float(m.group(2)), m.group(1), m.group(3)))

    # Stream frames per side, joining pieces split by the 200 ms idle flush.
    pending = {"L": None, "R": None}    # (t, hex) of a short frame waiting for its rest

    def flush(side):
        p = pending[side]
        pending[side] = None
        if p is None:
            return
        t, hexs = p
        # An impossible rpm: characters lost at the start, everything shifted
        if len(hexs) % 2 or len(hexs) < 6 or len(hexs) > 18 or not HEX_RE.match(hexs) or int(hexs[:4], 16) > 6000:
            log.damaged += 1
            return
        vals = decode_frame(hexs)
        log.events.append((t, side, {f"{side}_{k}": x for k, x in vals.items()}, None))

    for t, typ, rest in raw:
        if typ in ("LR", "RR"):
            side = typ[0]
            if "=" in rest:
                flush(side)
                hexs = clean_frame_text(rest)
                if len(hexs) >= 18:
                    pending[side] = (t, hexs[:18])
                    flush(side)
                else:
                    pending[side] = (t, hexs)
                continue
            p = pending[side]
            if p and HEX_RE.match(rest) and t - p[0] < 0.5 and len(p[1]) + len(rest) <= 18:
                pending[side] = (p[0], p[1] + rest)
                if len(pending[side][1]) == 18:
                    flush(side)
                continue
            flush(side)
            m = REPLY_RE.match(rest)
            if m:
                log.settings.append((t, side, m.group(1), m.group(2)))
            elif rest.startswith("/") or rest.startswith("<"):
                pass                                    # command echo / stray byte
            elif rest.startswith("EMAG") or "Table" in rest or "FW:" in rest or "Series" in rest:
                log.events.append((t, "event", None, f"{'Left' if side == 'L' else 'Right'} ignition: {rest}"))
            else:
                log.damaged += 1
        elif typ in ("LS", "RS"):
            m = WRITE_RE.match(rest)
            if m:
                side = "Left" if typ == "LS" else "Right"
                log.events.append((t, "event", None, f"{side} write /{m.group(1)}"))
        elif typ == "TD":
            m = TD_RE.match(rest)
            if not m:
                log.events.append((t, "event", None, f"TD: {rest}"))
                continue
            l, r, deg, state, gl, gr, off = m.groups()
            v = {"L_rpm_tach": int(l), "R_rpm_tach": int(r), "td_state": state, "td_off": off or ""}
            v["td_deg"] = float(deg) if deg not in ("--",) else ""
            if gl is not None:
                v["glitches_L"] = int(gl)
                v["glitches_R"] = int(gr)
            log.events.append((t, "TD", v, None))
        elif typ == "PW":
            m = PW_RE.match(rest)
            if not m:
                log.events.append((t, "event", None, f"PW: {rest}"))
                continue
            g = m.groups()
            v = {"supply_5V": float(g[0]), "supply_5V_min": float(g[1]), "supply_5V_max": float(g[2]),
                 "chip_C": float(g[5]), "bus_V": float(g[6])}
            if g[3] is not None:
                v["supply_A"] = float(g[3])
            if g[4] is not None:
                v["usb_V"] = float(g[4])
            if g[7] is not None:
                v["bus_V_min"] = float(g[7])
                v["bus_V_max"] = float(g[8])
            if g[9] is not None:
                v["dim_V"] = float(g[9])
            if g[10] is not None:
                v["loop_ms"] = float(g[10])
                v["loop_max_ms"] = float(g[11])
            log.events.append((t, "PW", v, None))
        elif typ == "VB":
            m = VB_RE.match(rest)
            if not m:
                log.events.append((t, "event", None, f"VB: {rest}"))
                continue
            rpm, rms, x1, x2, lost = m.groups()
            v = {"vib_rpm": int(rpm), "vib_rms_g": float(rms),
                 "vib_1x_g": float(x1) if x1 != "--" else "", "vib_2x_g": float(x2) if x2 != "--" else "",
                 "vib_lost": int(lost) if lost else 0}
            log.events.append((t, "VB", v, None))
        elif typ == "BL":
            m = BL_RE.match(rest)
            if not m:
                log.events.append((t, "event", None, f"BL: {rest}"))
                continue
            g = m.groups()
            v = {"screen_auto": 1 if g[0] == "auto" else 0,
                 "screen_lbus": 1 if g[0] == "lighting-bus" else 0, "screen_pct": int(g[1]),
                 "screen_pct_min": int(g[2]), "screen_pct_max": int(g[3]),
                 "screen_offset": int(g[4]) if g[4] else "",
                 "light_lux": float(g[5]) if g[5] else "", "light_lux_min": float(g[6]) if g[6] else "",
                 "light_lux_max": float(g[7]) if g[7] else "",
                 "light_ch0": int(g[8]), "light_ch1": int(g[9]), "light_gain": int(g[10]),
                 "light_invalid": int(g[11]), "hand_hold": 1 if g[17] else 0}
            for i, k in enumerate(("prox", "prox_min", "prox_max", "prox_overload", "prox_bad")):
                v[k] = int(g[12 + i]) if g[12 + i] else ""
            log.events.append((t, "BL", v, None))
        else:   # FW, CF, SYS and anything new
            if typ == "FW":
                m = RUN_RE.search(rest)
                if m and rest.startswith("Running"):
                    log.firmware = m.group(1)
                    log.board = m.group(2) or ""
                m = ADAPTER_RE.match(rest)
                if m:
                    log.adapter = m.group(1) or "A"
            elif typ == "SO" and rest.startswith("Discrete alert output on: "):
                why = "TD alarm" if "TD alarm" in rest else "not on BASE" if "not on BASE" in rest else "test" if "test" in rest else "other"
                log.status_on[why] = log.status_on.get(why, 0) + 1
            log.events.append((t, "event", None, f"{typ}: {rest}"))
    flush("L")
    flush("R")

    log.events.sort(key=lambda e: e[0])
    log.settings.sort(key=lambda s: s[0])
    if t_from is not None or t_to is not None:
        lo = t_from if t_from is not None else -1e18
        hi = t_to if t_to is not None else 1e18
        log.events = [e for e in log.events if lo <= e[0] <= hi]
        log.settings = [s for s in log.settings if lo <= s[0] <= hi]
    return log


# ----------------------------------------------------------------------------------------------
# CSV output
# ----------------------------------------------------------------------------------------------
def fmt(v):
    if isinstance(v, float):
        return f"{v:.3f}".rstrip("0").rstrip(".") if v != int(v) else str(int(v))
    return "" if v is None else str(v)


def write_csv(log, path, carry=True):
    group_cols = {}
    for name, _u, grp, _d in COLUMNS:
        group_cols.setdefault(grp, []).append(name)
    state = {}          # col -> value
    seen = {}           # group -> time of its last line
    last_td_stopped = False
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["time_s", "source"] + COL_NAMES + ["event"])
        for t, grp, vals, text in log.events:
            if vals:
                if not carry:
                    state = {}
                for c in group_cols[grp]:
                    state.pop(c, None)
                state.update(vals)
                seen[grp] = t
                if grp == "TD":
                    last_td_stopped = vals.get("L_rpm_tach") == 0 and vals.get("R_rpm_tach") == 0
            row = [f"{t:.3f}", grp]
            for name, _u, g, _d in COLUMNS:
                ok = g in seen and (t - seen[g] <= STALE_S[g] or (g == "TD" and last_td_stopped))
                row.append(fmt(state.get(name, "")) if ok and (carry or g == grp) else "")
            row.append(text or "")
            w.writerow(row)


def setting_value(letter, hexs):
    raw = int(hexs[:2], 16)
    if letter == "c":
        s = shift_steps(raw)
        return f"{s * DEG_PER_STEP:+.1f}", f"{s:+d} steps"
    if letter == "n":
        return f"{raw * DEG_PER_STEP:.1f}", f"{raw} steps"
    if letter == "m":
        return str(raw * RPM_PER_STEP), f"index {raw}"
    if letter == "l":
        return LED_MODES.get(raw, str(raw)), ""
    if letter == "u":
        return str(raw), ""
    if letter == "w":
        return f"{pmag_volts(raw):.1f}", ""
    if letter == "p":
        return f"{raw * PROP_DEG_PER_STEP:.1f}", ""
    if letter in ("z", "e"):
        return str(signed8(raw)), ""
    return str(raw), ""


def write_settings_csv(log, path):
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["time_s", "side", "setting", "value", "unit", "detail", "reply"])
        for t, side, letter, hexs in log.settings:
            name, unit = SETTING_NAMES.get(letter, (letter, ""))
            val, detail = setting_value(letter, hexs)
            w.writerow([f"{t:.3f}", "left" if side == "L" else "right", name, val, unit, detail,
                        letter + hexs])


# ----------------------------------------------------------------------------------------------
# Series (each value at its own time stamps) for the summary and the chart page
# ----------------------------------------------------------------------------------------------
def series(log):
    s = {name: ([], []) for name in COL_NAMES}
    for t, grp, vals, _text in log.events:
        if not vals:
            continue
        for k, v in vals.items():
            if isinstance(v, (int, float)) and k in s:
                s[k][0].append(t)
                s[k][1].append(v)
    return s


def intervals(times, flags, gap=3.0):
    """Runs where flag is true: [(start, end)], a run ends at a false sample or a gap."""
    out = []
    start = prev = None
    for t, f in zip(times, flags):
        if f and start is None:
            start = t
        elif start is not None and (not f or t - prev > gap):
            out.append((start, prev if not f else prev))
            start = t if f else None
        prev = t
    if start is not None:
        out.append((start, prev))
    return out


def value_at(ser, t, window=1.5):
    ts, vs = ser
    i = bisect.bisect_left(ts, t)
    best = None
    for j in (i - 1, i):
        if 0 <= j < len(ts) and abs(ts[j] - t) <= window:
            if best is None or abs(ts[j] - t) < abs(ts[best] - t):
                best = j
    return None if best is None else vs[best]


def short_path(p):
    try:
        rel = os.path.relpath(p)
    except ValueError:          # Windows: the log is on another drive (the SD card)
        return p
    return rel if len(rel) < len(p) else p


def values_between(ser, a, b):
    ts, vs = ser
    i, j = bisect.bisect_left(ts, a), bisect.bisect_right(ts, b)
    return vs[i:j]


def summarize(log, s):
    out = []
    add = out.append
    if not log.events:
        return ["No data lines in this log."]
    t0, t1 = log.events[0][0], log.events[-1][0]
    head = f"{log.name}: {t1 - t0:.0f} s of data ({t0:.1f} .. {t1:.1f} s after power-on)"
    if log.firmware:
        head += f", firmware {log.firmware}" + (f" on {log.board}" if log.board else "")
    if log.adapter:
        head += f", adapter rev {log.adapter}"
    add(head)

    # Ignitions
    for side, word in (("L", "Left"), ("R", "Right")):
        ts = s[f"{side}_rpm_stream"][0]
        if not ts:
            add(f"{word} ignition: no data")
            continue
        gaps = [(a, b) for a, b in zip(ts, ts[1:]) if b - a > 3.0]
        line = f"{word} ignition: data from {ts[0]:.1f} s, {len(ts)} frames"
        if gaps:
            line += f", {len(gaps)} gap(s) over 3 s (longest {max(b - a for a, b in gaps):.0f} s at {max(gaps, key=lambda g: g[1] - g[0])[0]:.0f} s)"
        add(line)

    # Rpm
    tl, tr = s["L_rpm_tach"][1], s["R_rpm_tach"][1]
    if tl or tr:
        add(f"Tach rpm: left max {max(tl or [0])}, right max {max(tr or [0])}")

    # Mag checks (switched off while the engine turns)
    checks = []
    runs = {}
    for side in ("L", "R"):
        ts, offs = s[f"{side}_off"]
        rpms = dict(zip(*s[f"{side}_rpm_stream"]))
        runs[side] = intervals(ts, [o == 1 and rpms.get(t, 0) > 300 for t, o in zip(ts, offs)])
    all_off = sorted(runs["L"] + runs["R"])

    def both_on(t):     # not in or just after any off period (1 s frames, rpm settles)
        return not any(a - 1.0 <= t <= b + 3.0 for a, b in all_off)

    def rpms_between(a, b, need_on):
        # The ignitions' own rpm (also right while one is switched off, and without tach
        # wires); else the tach. One crankshaft: of two tachs the higher one, as lost
        # pulses only lower it. Callers use the median: single wrong values happen in both.
        out = [r for side in ("L", "R") for t, r in zip(*s[f"{side}_rpm_stream"])
               if a <= t <= b and r > 0 and (not need_on or both_on(t))]
        if out:
            return out
        for t, l in zip(*s["L_rpm_tach"]):
            if a <= t <= b and (not need_on or both_on(t)):
                out.append(max(l, value_at(s["R_rpm_tach"], t, 0.6) or 0))
        return out

    def td_swing(side, a, b):
        # TD before -> furthest from it while this side is off (and 2 s after, up to the next
        # off period). In a quick L / R check the start is the other side's swing. A frame
        # comes once a second: the TD can move up to 1 s before the off flag shows.
        other = runs["R" if side == "L" else "L"]
        end = min([b + 2] + [x + 0.3 for x, _y in runs[side] + other if x > a + 0.01])
        ts, vs = s["td_deg"]
        before = [v for t, v in zip(ts, vs) if a - 2.5 <= t < a - 0.01]
        rest = [v for t, v in zip(ts, vs) if a - 5 <= t < a - 1.1 and
                not any(x - 1.1 <= t <= y + 3 for x, y in all_off)]
        if rest and not any(a - 2.5 <= y and x < a for x, y in other):
            before = [statistics.median(rest)]
        # both reported off (change-over): the swing of the one that was off first
        busy = [(x, y + 0.3) for x, y in other if x < a and y >= a - 0.01]
        during = [v for t, v in zip(ts, vs) if a - 0.01 <= t <= end and not any(x <= t <= y for x, y in busy)]
        if not during:
            return ""
        start = before[-1] if before else during[0]
        far = max(during, key=lambda v: abs(v - start))
        return f", TD {start:+.1f} -> {far:+.1f}"

    for side, word in (("L", "left"), ("R", "right")):
        for a, b in runs[side]:
            # The last seconds count, as the rpm may have been set just before; right after
            # another check the ones before that. Steady = the same over the whole 6 s.
            recent = rpms_between(a - 6, a - 0.5, True)
            before = rpms_between(a - 4, a - 0.5, True)
            if len(before) < 3:
                before = recent[-4:]
            during = rpms_between(a + 0.5, b + 0.5, False) or rpms_between(a - 0.1, b + 1.0, False)
            drop = ""
            if b - a < 0.9:             # seen in one frame: the rpm hasn't settled
                drop = ", too short for an rpm drop"
            elif before and during:
                ref, off = statistics.median(before), statistics.median(during)
                steady = sum(abs(r - ref) > 25 for r in recent) <= len(recent) * 0.25
                drop = f", rpm {ref:.0f} -> {off:.0f} ({ref - off:.0f} drop" + (")" if steady else "; rpm not steady before)")
            checks.append((a, f"  {a:7.1f} s  {word} off {b - a + 1:.0f} s{drop}{td_swing(side, a, b)}"))
    if checks:
        add(f"Mag checks (ignition off with the engine turning): {len(checks)}")
        out.extend(c for _a, c in sorted(checks))

    # TD
    st_t, st = [], []
    for t, grp, vals, _x in log.events:
        if grp == "TD" and vals:
            st_t.append(t)
            st.append(vals["td_state"])
    if st_t:
        dur = {}
        for i, state in enumerate(st):
            nxt = st_t[i + 1] if i + 1 < len(st_t) else st_t[i] + 1.0
            dur[state] = dur.get(state, 0) + min(nxt - st_t[i], 2.0)
        add("TD states: " + ", ".join(f"{k} {v:.0f} s" if v >= 0.5 else f"{k} <1 s" for k, v in sorted(dur.items(), key=lambda kv: -kv[1])))
        offs = set()
        for t, grp, vals, _x in log.events:
            if grp == "TD" and vals and vals.get("td_off"):
                offs.add(round(t))
        normal = [v for t, v in zip(*s["td_deg"]) if round(t) not in offs and not
                  any(round(t) + d in offs for d in range(-6, 7))]
        if normal:
            add(f"TD outside mag checks: {min(normal):+.1f} .. {max(normal):+.1f} deg, "
                f"median {statistics.median(normal):+.1f}")
        alarms = [(t, a) for t, a, prev in zip(st_t, st, [None] + st) if a == "Alarm" and prev != "Alarm"]
        if alarms:
            add(f"TD alarms: {len(alarms)}")
            for t, _a in alarms:
                peak = values_between(s["td_deg"], t, t + 10)
                near_off = any(abs(t - o) <= 8 for o in offs)
                add(f"  {t:7.1f} s  peak {max(peak, key=abs) if peak else 0:+.1f} deg"
                    + ("  (during or right after a mag check)" if near_off else ""))
        else:
            add("TD alarms: none")
        gl, gr = s["glitches_L"][1], s["glitches_R"][1]
        if gl:
            line = f"Tach glitches (edges < 2 ms dropped): left {gl[-1]}, right {gr[-1]} since power-on"
            rises = [t for t, a, b in zip(s["glitches_L"][0][1:], zip(gl, gr), zip(gl[1:], gr[1:])) if a != b]
            if rises:
                line += f", between {rises[0]:.0f} and {rises[-1]:.0f} s"
                rpm_at = [value_at(s["L_rpm_tach"], t, 1.5) or 0 for t in rises]
                line += f" (tach {min(rpm_at)}..{max(rpm_at)} rpm)"
            add(line)

    # Tach against the ignitions' own rpm
    rows = []
    for side, word in (("L", "left"), ("R", "right")):
        bands = {}
        offser = s[f"{side}_off"]
        for t, tach in zip(*s[f"{side}_rpm_tach"]):
            ref = value_at(s[f"{side}_rpm_stream"], t, 1.0)
            off = value_at(offser, t, 1.0)
            if ref is None or ref < 600 or off == 1:
                continue
            band = int(ref // 200) * 200
            bands.setdefault(band, []).append(tach / ref)
        for band in sorted(bands):
            r = bands[band]
            low = sum(1 for x in r if x < 0.9)
            high = sum(1 for x in r if x > 1.1)
            rows.append((word, band, len(r), statistics.median(r), low, high))
    if rows:
        bad = [r for r in rows if r[4] > max(2, r[2] * 0.05)]
        over = [r for r in rows if r[5] > max(2, r[2] * 0.05)]
        if bad:
            add("Tach check: tach rpm reads LOW against the ignition's own rpm (missed pulses?):")
            for word, band, n, med, low, _high in bad:
                add(f"  {word} at {band}..{band + 199} rpm: {low} of {n} readings below 90 %, median {med:.2f}x")
        if over:
            add("Tach check: tach rpm reads HIGH against the ignition's own rpm (wrong tach pulses per revolution, or extra pulses?):")
            for word, band, n, med, _low, high in over:
                add(f"  {word} at {band}..{band + 199} rpm: {high} of {n} readings above 110 %, median {med:.2f}x")
        if not bad and not over:
            add(f"Tach check: tach rpm matches the ignitions' rpm in every band "
                f"({min(r[1] for r in rows)}..{max(r[1] for r in rows) + 199} rpm)")

    # Ignition supply by rpm
    for side, word in (("L", "Left"), ("R", "Right")):
        pairs = [(r, v) for (t, r), v in zip(zip(*s[f"{side}_rpm_stream"]), s[f"{side}_volts_V"][1])]
        if not pairs:
            continue
        bands = {}
        for r, v in pairs:
            if r < 400:
                continue
            bands.setdefault(int(r // 400) * 400, []).append(v)
        if bands:
            add(f"{word} ignition volts by rpm: " + ", ".join(
                f"{b}+ {statistics.median(v):.1f}" for b, v in sorted(bands.items())))
    if s["bus_V"][1]:
        lo = min(s["bus_V_min"][1] or s["bus_V"][1])
        add(f"Aircraft bus: {lo:.1f} .. {max(s['bus_V_max'][1] or s['bus_V'][1]):.1f} V"
            + (" (LOW: below 11 V)" if lo < 11 else ""))
    if s["supply_5V"][1]:
        add(f"Unit 5 V input: lowest {min(s['supply_5V_min'][1]):.2f} V")
    if s["loop_max_ms"][1]:
        t, worst = max(zip(*s["loop_max_ms"]), key=lambda x: x[1])
        add(f"Unit main loop: average {statistics.mean(s['loop_ms'][1]):.1f} ms, longest pass {worst:.0f} ms "
            f"(in the 10 s before {t:.0f} s)" + (" (STALL: over 500 ms, the TD starts over)" if worst > LOOP_STALL_MS else ""))
    if s["dim_V"][1]:
        add(f"Lighting bus: {min(s['dim_V'][1]):.1f} .. {max(s['dim_V'][1]):.1f} V")
    if log.adapter == "B":
        if log.status_on:
            add("Discrete alert output switched on: " + ", ".join(f"{n} x {why}" for why, n in sorted(log.status_on.items())))
        else:
            add("Discrete alert output: never on")
    if s["vib_rms_g"][1]:
        bands = {}
        for (t, r), v in zip(zip(*s["vib_rpm"]), s["vib_rms_g"][1]):
            if r >= 400:
                bands.setdefault(int(r // 400) * 400, []).append(v)
        lost = sum(s["vib_lost"][1])
        if bands:
            add("Vibration RMS by rpm: " + ", ".join(f"{b}+ {statistics.median(v):.2f} g"
                                                     for b, v in sorted(bands.items()))
                + (f", {lost} windows lost" if lost else ""))
    if s["screen_pct"][1]:
        line = f"Screen brightness: {min(s['screen_pct_min'][1])} .. {max(s['screen_pct_max'][1])} %"
        if s["light_lux"][1]:
            line += f", light {min(s['light_lux_min'][1]):.0f} .. {max(s['light_lux_max'][1]):.0f} lux"
        bad = [(t, n) for t, n in zip(*s["light_invalid"]) if n]
        if bad:
            line += f", {sum(n for _t, n in bad)} unusable light readings ({bad[0][0]:.0f} .. {bad[-1][0]:.0f} s)"
        over = [(t, n) for t, n in zip(*s["prox_overload"]) if n]
        if over:
            line += f", hand detection overloaded {over[0][0]:.0f} .. {over[-1][0]:.0f} s"
        garbled = sum(s["prox_bad"][1])
        if garbled:
            line += f", garbled proximity readings: {garbled}"
        add(line)
    if log.damaged:
        add(f"Damaged serial lines skipped: {log.damaged}")
    if log.unknown:
        add(f"Lines that are not IGN-MC log lines: {log.unknown}")
    return out


# ----------------------------------------------------------------------------------------------
# HTML chart page
# ----------------------------------------------------------------------------------------------
def chart_data(log, s, summary):
    ser = {}
    times, index = [], {}       # values from the same log lines share one time list
    for name, unit, grp, desc in COLUMNS:
        ts, vs = s[name]
        if not ts:
            continue
        key = (len(ts), ts[0], ts[-1], ts[len(ts) // 2])
        if key not in index:
            index[key] = len(times)
            times.append([round(t, 3) for t in ts])
        ser[name] = {"ti": index[key], "v": vs, "unit": unit, "desc": desc}
    offs = {}
    for side in ("L", "R"):
        ts, vs = s[f"{side}_off"]
        rp = dict(zip(*s[f"{side}_rpm_stream"]))
        offs[side] = [[a, b + 1.0] for a, b in intervals(ts, [v == 1 for v in vs])]
    alarms = []
    prev = None
    for t, grp, vals, _x in log.events:
        if grp == "TD" and vals:
            if vals["td_state"] == "Alarm" and prev != "Alarm":
                alarms.append(round(t, 3))
            prev = vals["td_state"]
    events = [[round(t, 3), x] for t, grp, _v, x in log.events if grp == "event"]
    return {"name": log.name, "firmware": log.firmware, "board": log.board, "series": ser, "times": times,
            "off": offs, "alarms": alarms, "events": events, "summary": summary, "tool": VERSION}


def write_html(log, s, summary, path):
    data = json.dumps(chart_data(log, s, summary), separators=(",", ":"))
    data = data.replace("</", "<\\/")
    html = HTML_TEMPLATE.replace("__TITLE__", escape(log.name)).replace("__DATA__", data)
    with open(path, "w", encoding="utf-8") as f:
        f.write(html)


# ----------------------------------------------------------------------------------------------
# Inputs
# ----------------------------------------------------------------------------------------------
LOG_NAME_RE = re.compile(r"(?i)^LOG\d{4}\.TXT$")


def find_inputs():
    here = os.getcwd()
    script = os.path.dirname(os.path.abspath(__file__))
    found = []
    for d in dict.fromkeys([here, script]):
        for n in sorted(os.listdir(d)):
            p = os.path.join(d, n)
            if LOG_NAME_RE.match(n) or (n.lower().endswith(".zip") and "log" in n.lower()
                                         and "analyzer" not in n.lower()):
                found.append(p)
    return found


def pick_files():
    try:
        import tkinter
        from tkinter import filedialog
        root = tkinter.Tk()
        root.withdraw()
        paths = filedialog.askopenfilenames(
            title="Choose IGN-MC log files",
            filetypes=[("IGN-MC logs", "*.TXT *.txt *.zip"), ("All files", "*")])
        root.destroy()
        return list(paths)
    except Exception:
        try:
            p = input("Path of a log file or zip (you can drag it here): ").strip().strip("'\"")
        except EOFError:
            return []
        return [p] if p else []


def read_inputs(paths):
    """Yields (name, text, output folder)."""
    for p in paths:
        if os.path.isdir(p):
            yield from read_inputs([os.path.join(p, n) for n in sorted(os.listdir(p))
                                    if LOG_NAME_RE.match(n) or n.lower().endswith(".zip")])
            continue
        if not os.path.exists(p):
            print(f"Not found: {p}")
            continue
        if p.lower().endswith(".zip"):
            out = os.path.splitext(p)[0]
            with zipfile.ZipFile(p) as z:
                names = [n for n in z.namelist() if LOG_NAME_RE.match(os.path.basename(n))]
                if not names:
                    print(f"No LOGnnnn.TXT files in {p}")
                for n in sorted(names):
                    yield os.path.basename(n), z.read(n).decode("utf-8", "replace"), out
        else:
            with open(p, "rb") as f:
                yield os.path.basename(p), f.read().decode("utf-8", "replace"), os.path.dirname(os.path.abspath(p))


def list_columns():
    print("CSV columns (L_ = left ignition, R_ = right):\n")
    print(f"  {'time_s':16} {'s':6} seconds since the unit was switched on")
    print(f"  {'source':16} {'':6} which log line the row comes from: L, R (ignition data), TD, PW, VB, BL, event")
    for name, unit, _g, desc in COLUMNS:
        print(f"  {name:16} {unit:6} {desc}")
    print(f"  {'event':16} {'':6} firmware, settings and other messages")
    print("\nValues stay in later rows until they are 3 s old (power and vibration: 15 s),")
    print("so every row shows the latest of everything. --sparse writes only the row's own values.")


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="IGN-MC log analyzer: log files -> CSV, settings CSV, summary and HTML chart page.")
    ap.add_argument("inputs", nargs="*", help="LOGnnnn.TXT files, log zips or folders (default: this folder)")
    ap.add_argument("--from", dest="t_from", type=float, help="start time (s since power-on)")
    ap.add_argument("--to", dest="t_to", type=float, help="end time (s since power-on)")
    ap.add_argument("--out", help="folder for the output files (default: next to the log)")
    ap.add_argument("--sparse", action="store_true", help="CSV rows hold only their own line's values")
    ap.add_argument("--no-html", action="store_true", help="skip the chart page")
    ap.add_argument("--open", action="store_true", help="open the chart page(s) in the browser")
    ap.add_argument("--list", action="store_true", help="explain the CSV columns and exit")
    ap.add_argument("--version", action="version", version=f"IGN-MC log analyzer {VERSION}")
    a = ap.parse_args(argv)
    if a.list:
        list_columns()
        return 0

    interactive = not a.inputs
    paths = a.inputs or find_inputs()
    if not paths:
        print("No LOGnnnn.TXT files or log zips found here. Choose some...")
        paths = pick_files()
    if not paths:
        print("Nothing to do.")
        return 1

    done = 0
    pages = []
    for name, text, outdir in read_inputs(paths):
        log = parse(name, text, a.t_from, a.t_to)
        base = os.path.splitext(name)[0]
        outdir = a.out or outdir
        os.makedirs(outdir, exist_ok=True)
        if log.lines == 0:
            print(f"\n{name}: this doesn't look like an IGN-MC log (no log lines). Skipped.")
            continue
        s = series(log)
        summary = summarize(log, s)
        files = []
        p = os.path.join(outdir, base + ".csv")
        write_csv(log, p, carry=not a.sparse)
        files.append(p)
        if log.settings:
            p = os.path.join(outdir, base + "_settings.csv")
            write_settings_csv(log, p)
            files.append(p)
        if not a.no_html:
            p = os.path.join(outdir, base + ".html")
            write_html(log, s, summary, p)
            files.append(p)
            pages.append(p)
        print()
        print("\n".join(summary))
        print("Wrote: " + ", ".join(short_path(f) for f in files))
        done += 1
    if not done:
        return 1
    if pages and (a.open or interactive):
        for p in pages[-5:]:
            webbrowser.open("file://" + os.path.abspath(p))
        if len(pages) > 5:
            print(f"Opened the last 5 chart pages of {len(pages)}.")
    return 0


HTML_TEMPLATE = r"""__HTML__"""

if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    tpl = os.path.join(here, "viewer.html")
    if HTML_TEMPLATE == "__HTML__" and os.path.exists(tpl):
        with open(tpl, encoding="utf-8") as f:
            HTML_TEMPLATE = f.read()
    sys.exit(main())
