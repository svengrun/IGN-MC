#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rigol MHO984 scope over LAN (raw SCPI socket, Python stdlib only). Manual: tools/scope.md.

  python3 tools/scope.py idn
  python3 tools/scope.py shot capture.png
  python3 tools/scope.py meas VTOP,VBAS,FREQ --ch 1,3
  python3 tools/scope.py meas RRDelay --ch 1 --ch2 2
  python3 tools/scope.py chan 1 --scale 2 --offset -5 --label TACH_L
  python3 tools/scope.py timebase 0.005 ; python3 tools/scope.py trig --src 3 --level 2.5 --slope NEG
  python3 tools/scope.py wave 1 ch1.csv [--raw]
  python3 tools/scope.py crossings --sig 1 --ref 3          # CH1 volts at each CH3 edge (switching levels)
  python3 tools/scope.py gen 1 --func SQU --freq 60 --high 5 --low 0 --on
  python3 tools/scope.py logic --thr 1.65 --on D0-D7 --label D0=TACH_L,D1=TACH_R     # PLA2216 logic probe
  python3 tools/scope.py trig --src D0 --pulse-below 0.002  # a pulse shorter than 2 ms on D0
  python3 tools/scope.py preset logic                       # rev B test pads on D0..D7
  python3 tools/scope.py logic-look --ch D0,D1              # quick look: about 100 points per division, slow signals only
  python3 tools/scope.py logic-save logic.csv --rs232 D4-D7 # every logic change as CSV, and the RS-232 text
  python3 tools/scope.py preset tach ; python3 tools/scope.py setup-save before.stp
  python3 tools/scope.py scpi ':ACQ:SRAT?' ':TRIG:STAT?'

Probes: 10x by default (--probe 1 for BNC cables straight in). `chan` and `preset` set the ratio on the scope
before scale / offset (both in volts at the probe tip); `meas`, `wave` and `crossings` warn if a channel's
ratio differs, since the scope scales its readings by it.

Behaviour of this scope:
- A query that fails gets no reply at all, only an error-queue entry: every query has a timeout, then the
  queue is read and reported.
- Short forms without a default node fail (:SOUR1:VOLT? -> use :SOUR1:VOLT:AMPL?).
- Out-of-range values are clamped without an error: settings are read back.
- Every :MEAS:ITEM? adds an item to the on-screen Result panel; `meas` clears it after (--keep leaves it).
- Commands come from the MHO900 programming guide or the firmware's own command table.
  Never sent: calibration, option, flash, model, NVCLear.
"""
import argparse
import re
import socket
import sys
import time

IP = "192.168.20.80"
PORT = 5555
NO_VALUE = 9.9e37           # what a measurement returns when it can't be made

# Starting points for the rev B bench checks; adjust on the bench.
PRESETS = {
    # ch: (label, V/div, offset); timebase s/div; trigger (source, level, slope)
    "power": dict(chans={1: ("DA15_IN", 5, -15), 2: ("C1_VIN", 5, -15), 3: ("TP1_5V", 1, -4), 4: ("TP2_3V3", 1, -2.5)},
                  timebase=0.01, trig=(3, 4.5, "NEG")),
    "tach": dict(chans={1: ("TACH_LINE", 2, -6), 2: ("TP8_NODE", 1, -2.5), 3: ("TP6_OUT", 1, -1.65)},
                 timebase=0.005, trig=(3, 1.65, "POS")),
    "rs232": dict(chans={1: ("TP12_RXL", 1, -1.65), 2: ("TP13_TXL", 1, -1.65), 3: ("TP14_RXR", 1, -1.65),
                         4: ("TP15_TXR", 1, -1.65)}, timebase=0.02, trig=(2, 1.65, "NEG")),
}

# Logic probe (PLA2216) on a rev B board, ground on TP3; 3.3 V pads only. RS-232 at 9600 8N1, TTL side (idle high).
LOGIC_PADS = {0: "TP6_TACHL", 1: "TP7_TACHR", 2: "TP10_STAT", 3: "TP11_STRAP",
              4: "TP12_RXL", 5: "TP13_TXL", 6: "TP14_RXR", 7: "TP15_TXR"}
LOGIC_THR = 1.65
SAVE_BUS = 4                            # decoder used by logic-save
UNITS = {"s": 1.0, "ms": 1e-3, "us": 1e-6, "ns": 1e-9, "ps": 1e-12}


class ScopeError(Exception):
    pass


class Scope:
    def __init__(self, ip=IP, port=PORT, timeout=5.0):
        self.s = socket.create_connection((ip, port), timeout=timeout)
        self.timeout = timeout
        self._buf = b""

    def _send(self, c):
        self.s.sendall((c + "\n").encode())

    def _line(self, timeout):
        self.s.settimeout(timeout)
        while b"\n" not in self._buf:
            d = self.s.recv(65536)
            if not d:
                raise ScopeError("connection closed")
            self._buf += d
        line, _, self._buf = self._buf.partition(b"\n")
        return line.decode(errors="replace").strip()

    def errors(self):
        out = []
        for _ in range(20):
            self._send(":SYST:ERR?")
            e = self._line(self.timeout)
            if e.startswith(("0", "+0")):
                break
            out.append(e)
        return out

    def query(self, q, timeout=None):
        self._send(q)
        try:
            return self._line(timeout or self.timeout)
        except socket.timeout:
            self._buf = b""
            raise ScopeError(f"{q}: no reply; error queue {self.errors()}") from None

    def cmd(self, c, check=True):
        self._send(c)
        if check:
            self.query("*OPC?")
            errs = self.errors()
            if errs:
                raise ScopeError(f"{c}: {errs}")

    def cmds(self, cs):
        """Several commands with one error check at the end (0.1 s instead of 0.1 s each)."""
        for c in cs:
            self.cmd(c, check=False)
        self.query("*OPC?")
        errs = self.errors()
        if errs:
            raise ScopeError(f"{cs}: {errs}")

    def number(self, q):
        v = float(self.query(q))
        return None if v >= NO_VALUE else v

    def block(self, q, timeout=30):
        """IEEE 488.2 definite-length block (#<n><len><data>)."""
        self._send(q)
        self.s.settimeout(timeout)
        def need(n):
            while len(self._buf) < n:
                d = self.s.recv(1 << 20)
                if not d:
                    raise ScopeError("connection closed")
                self._buf += d
        try:
            need(2)
            if self._buf[:1] != b"#":
                raise ScopeError(f"{q}: not a block: {self._buf[:40]!r}")
            n = int(self._buf[1:2])
            need(2 + n)
            size = int(self._buf[2:2 + n])
            need(2 + n + size)
        except socket.timeout:
            self._buf = b""
            raise ScopeError(f"{q}: no reply; error queue {self.errors()}") from None
        data = self._buf[2 + n:2 + n + size]
        self._buf = self._buf[2 + n + size:].lstrip(b"\n")
        return data

    # --- measurements -----------------------------------------------------------------------------------
    def meas(self, item, ch, ch2=None):
        src = source(ch) + (f",{source(ch2)}" if ch2 is not None else "")
        v = self.number(f":MEAS:ITEM? {item},{src}")
        if v is None:               # a newly added item sometimes has no value yet
            time.sleep(0.5)
            v = self.number(f":MEAS:ITEM? {item},{src}")
        return v

    def clear_meas(self):
        self.cmd(":MEASure:CLEar")

    # --- waveforms ----------------------------------------------------------------------------------------
    def wave(self, ch, raw=False, chunk=250_000):
        """(times s, volts) of a channel. Screen points (1000) or, with raw, the whole memory (stops the scope)."""
        if raw:
            self.cmd(":STOP")
        self.cmd(f":WAV:SOUR CHAN{ch}")
        self.cmd(f":WAV:MODE {'RAW' if raw else 'NORM'}")
        self.cmd(":WAV:FORM BYTE")
        if raw:                             # the preamble counts the range set last, so ask for the whole memory first
            self.cmd(":WAV:STAR 1")
            self.cmd(f":WAV:STOP {int(float(self.query(':ACQ:MDEP?')))}")
        pre = self.query(":WAV:PRE?").split(",")
        pts, xinc, xor, xref = int(pre[2]), float(pre[4]), float(pre[5]), float(pre[6])
        yinc, yor, yref = float(pre[7]), float(pre[8]), float(pre[9])
        data = bytearray()
        if raw:
            for start in range(1, pts + 1, chunk):
                self.cmd(f":WAV:STAR {start}")
                self.cmd(f":WAV:STOP {min(start + chunk - 1, pts)}")
                data += self.block(":WAV:DATA?")
        else:
            data = self.block(":WAV:DATA?")
        volts = [(b - yor - yref) * yinc for b in data]
        times = [(i - xref) * xinc + xor for i in range(len(volts))]
        return times, volts

    # --- generator (AFG, outputs G1 / G2) -------------------------------------------------------------------
    def gen(self, ch, func=None, freq=None, high=None, low=None, duty=None, symmetry=None, phase=None,
            imp=None, max_v=10.0, on=None):
        """Set the generator; output off while changing, read back, then on if asked.
        The impedance setting doesn't change the output (measured), only how levels are shown and limited:
        levels here are what a high-Z input sees only with OMEG, so FIFTy is refused together with levels."""
        p = f":SOUR{ch}"
        was_on = self.query(f"{p}:OUTP:STAT?") == "1"
        changing = any(v is not None for v in (func, freq, high, low, duty, symmetry, imp))
        if high is not None or low is not None:
            cur_imp = imp or self.query(f"{p}:IMP?")
            if cur_imp.upper().startswith("FIF"):
                raise ScopeError("levels with impedance FIFTy: read-back would be half the real output; use OMEG")
            for v in (high, low):
                if v is not None and abs(v) > max_v:
                    raise ScopeError(f"level {v} V beyond --max {max_v} V; nothing changed")
        if changing:
            self.cmd(f"{p}:OUTP:STAT 0")
        if imp:
            self.cmd(f"{p}:IMP {imp}")
        if func:
            self.cmd(f"{p}:FUNC {func}")
        if freq is not None:
            self.cmd(f"{p}:FREQ {freq}")
        if duty is not None:
            self.cmd(f"{p}:FUNC:SQU:DUTY {duty}")
        if symmetry is not None:
            self.cmd(f"{p}:FUNC:RAMP:SYMM {symmetry}")
        if high is not None and low is not None:
            # order so the pair never asks for high <= low on the way
            if high > float(self.query(f"{p}:VOLT:HIGH?")):
                self.cmd(f"{p}:VOLT:HIGH {high}"); self.cmd(f"{p}:VOLT:LOW {low}")
            else:
                self.cmd(f"{p}:VOLT:LOW {low}"); self.cmd(f"{p}:VOLT:HIGH {high}")
        elif high is not None:
            self.cmd(f"{p}:VOLT:HIGH {high}")
        elif low is not None:
            self.cmd(f"{p}:VOLT:LOW {low}")
        if phase is not None:
            self.cmd(f"{p}:PHAS {phase}")
        state = self.gen_state(ch)
        bad = [(k, want, state[k]) for k, want in (("freq", freq), ("high", high), ("low", low), ("phase", phase))
               if want is not None and abs(float(state[k]) - want) > max(1e-6, abs(want) * 1e-4)]
        if bad:
            raise ScopeError(f"G{ch} not as asked (clamped?): {bad}; output left off")
        if on is True or (on is None and was_on):
            self.cmd(f"{p}:OUTP:STAT 1")
        elif on is False:
            self.cmd(f"{p}:OUTP:STAT 0")
        return self.gen_state(ch)

    def gen_state(self, ch):
        p = f":SOUR{ch}"
        keys = {"out": ":OUTP:STAT?", "func": ":FUNC?", "freq": ":FREQ?", "high": ":VOLT:HIGH?",
                "low": ":VOLT:LOW?", "phase": ":PHAS?", "imp": ":IMP?"}
        return {k: self.query(p + q) for k, q in keys.items()}

    # --- set-ups ----------------------------------------------------------------------------------------------
    def chan(self, ch, on=None, scale=None, offset=None, coupling=None, bwl=None, imp=None, label=None, probe=None):
        """Probe ratio first: scale and offset are in volts at the probe tip, so they depend on it."""
        c = f":CHAN{ch}"
        if probe is not None:
            self.cmd(f"{c}:PROB {probe}")
            if abs(float(self.query(f"{c}:PROB?")) - probe) > 1e-6:
                raise ScopeError(f"CH{ch} probe ratio {probe} not taken: {self.query(f'{c}:PROB?')}")
        if imp:
            self.cmd(f"{c}:IMP {imp}")
        if on is not None:
            self.cmd(f"{c}:DISP {int(on)}")
        if coupling:
            self.cmd(f"{c}:COUP {coupling}")
        if bwl:
            self.cmd(f"{c}:BWL {bwl}")
        if scale is not None:
            self.cmd(f"{c}:SCAL {scale}")
        if offset is not None:
            self.cmd(f"{c}:OFFS {offset}")
        if label is not None:
            # sent bare: the scope keeps quotes as part of the label; no spaces
            self.cmd(f"{c}:LAB:CONT {label.replace(' ', '_')}")
            self.cmd(f"{c}:LAB:SHOW {int(bool(label))}")
        keys = ("DISP", "SCAL", "OFFS", "COUP", "BWL", "IMP", "PROB")
        return {k.lower(): self.query(f"{c}:{k}?") for k in keys}

    def logic(self, thr=None, on=None, off=None, labels=None):
        """Logic probe: thr for all 16 channels, on / off lists of channel numbers, labels {channel: text}."""
        if self.query(":LA:PROB:INS?") != "1":
            raise ScopeError("no logic probe connected")
        if self.query(":LA:ENAB?") != "1":      # sending it again switches all 16 channels on
            self.cmd(":LA:ENAB 1")
        if thr is not None:
            for pod in (1, 2):
                self.cmd(f":LA:POD{pod}:THR {thr}")
                got = float(self.query(f":LA:POD{pod}:THR?"))
                if abs(got - thr) > 0.02:
                    raise ScopeError(f"logic threshold {thr} V not taken: {got} V")
        for chs, state in ((on, 1), (off, 0)):
            for d in chs or ():
                self.cmd(f":LA:DIG:ENAB D{d},{state}")
        for d, text in (labels or {}).items():
            self.cmd(f":LA:DIG:LAB D{d},{text.replace(' ', '_')}")
        return {"thr": [float(self.query(f":LA:POD{p}:THR?")) for p in (1, 2)],
                "on": [f"D{d}" for d in range(16) if self.query(f":LA:DIG:ENAB? D{d}") == "1"]}

    def pulse_trig(self, src, below, polarity="POS", level=None, sweep=None):
        """Trigger on a pulse shorter than `below` seconds (e.g. a double edge)."""
        self.cmd(":TRIG:MODE PULS")
        self.cmd(f":TRIG:PULS:SOUR {source(src)}")
        self.cmd(f":TRIG:PULS:POL {polarity}")
        self.cmd(":TRIG:PULS:WHEN LESS")
        self.cmd(f":TRIG:PULS:UWID {below}")
        if level is not None:
            self.cmd(f":TRIG:PULS:LEV {level}")
        if sweep:
            self.cmd(f":TRIG:SWE {sweep}")
        return {k: self.query(q) for k, q in (("src", ":TRIG:PULS:SOUR?"), ("pol", ":TRIG:PULS:POL?"),
                                               ("when", ":TRIG:PULS:WHEN?"), ("below", ":TRIG:PULS:UWID?"),
                                               ("sweep", ":TRIG:SWE?"))}

    def trig(self, src=None, level=None, slope=None, sweep=None):
        if is_logic(src) and level is not None:
            raise ScopeError("a logic channel has no trigger level: set the threshold with `logic --thr`")
        self.cmd(":TRIG:MODE EDGE")
        if src is not None:
            self.cmd(f":TRIG:EDGE:SOUR {source(src)}")
        if slope:
            self.cmd(f":TRIG:EDGE:SLOP {slope}")
        if level is not None:
            self.cmd(f":TRIG:EDGE:LEV {level}")
        if sweep:
            self.cmd(f":TRIG:SWE {sweep}")
        return {k: self.query(q) for k, q in (("src", ":TRIG:EDGE:SOUR?"), ("level", ":TRIG:EDGE:LEV?"),
                                               ("slope", ":TRIG:EDGE:SLOP?"), ("sweep", ":TRIG:SWE?"))}

    def check_probe(self, chs, probe):
        """Warn (stderr) if a channel's probe ratio differs from the one expected: values would be off by that factor."""
        for ch in chs:
            if is_logic(ch):
                continue
            r = float(self.query(f":CHAN{ch}:PROB?"))
            if abs(r - probe) > 1e-6:
                print(f"WARNING: CH{ch} probe ratio on the scope is {r:g}x, expected {probe:g}x "
                      f"(--probe); readings are scaled for {r:g}x", file=sys.stderr)

    def logic_rows(self):
        """[(time s, 16-bit value)]: the start value and every change of D0..D15 in the acquisition on screen.

        :WAV:SOUR D0 is refused by this firmware, so this reads the event table of a parallel decoder. That table
        is empty while any of the 16 channels is hidden, so hidden ones are shown for the read."""
        if self.query(":LA:ENAB?") != "1":
            raise ScopeError("logic inputs are off: `logic --on D0-D7` first")
        running = self.query(":TRIG:STAT?") != "STOP"
        if running:                         # STOP sent to a stopped scope makes it refuse the table reads
            self.cmd(":STOP")
        b = f":BUS{SAVE_BUS}"
        shown = self.query(f"{b}:DISP?")
        hidden = [d for d in range(16) if self.query(f":LA:DIG:ENAB? D{d}") != "1"]
        for d in hidden:
            self.cmd(f":LA:DIG:ENAB D{d},1")
        for c in ("MODE PAR", "PAR:CLK OFF", "PAR:END LSB", "PAR:POL POS", "FORM HEX", "DISP 1", "EVEN 1"):
            self.cmd(f"{b}:{c}")
        try:
            # For seconds the table can still be the one of an older capture. So decode D7..D0 first (2 hex digits),
            # then all 16 (4 digits): the change of width shows that the table was made after this request.
            for bus, digits in (("D7D0", 2), ("D15D0", 4)):
                self.cmd(f"{b}:PAR:BUS {bus}")
                last, end = None, time.time() + 20
                while True:                 # it answers -200 while decoding
                    time.sleep(0.3)
                    try:
                        data = self.block(f"{b}:DATA?", timeout=1)
                    except ScopeError:
                        data = b""
                    if re.search(rb",[0-9A-Fa-f]{%d}," % digits, data):
                        if data == last or digits == 2:
                            break
                        last = data
                    if time.time() > end:
                        raise ScopeError(
                            "the decoder's table stays empty. " +
                            ("Channels were hidden during this capture: show all 16 (`logic --on D0-D15`) before "
                             "`single`" if hidden and not running else "Try again after `run`. An RS-232 decoder on "
                             "the screen can empty it until the scope is restarted"))
        finally:
            for d in hidden:
                self.cmd(f":LA:DIG:ENAB D{d},0")
            if shown != "1":
                self.cmd(f"{b}:DISP 0")
            if running:
                self.cmd(":RUN")
        return parse_logic(data.decode("latin-1"))

    def logic_look(self, chs):
        """(times s, {channel number: "0110..."}): screen trace of up to 4 logic channels, 1000 points, via MATH1..4.

        :WAV:SOUR takes math channels but no logic ones, and math can use logic channels. A math trace can be the old
        one, empty or garbled for up to 0.5 s after a change. So each channel is read as "D or D" and as "not D":
        only an exact opposite is accepted, which also shows that both are from the same capture."""
        if self.query(":LA:ENAB?") != "1":
            raise ScopeError("logic inputs are off: `logic --on D0-D7` first")
        maths = [f":MATH{n}" for n in range(1, len(chs) + 1)]
        keys = ("OPER", "LSO1", "LSO2", "DISP")
        old = {m: [self.query(f"{m}:{k}?") for k in keys] for m in maths}
        hidden = [d for d in chs if self.query(f":LA:DIG:ENAB? D{d}") != "1"]
        running = self.query(":TRIG:STAT?") != "STOP"

        points = 1000

        def traces(accept):
            """{channel: bits} once every channel has a complete trace that accept(channel, bits) takes."""
            out, end = {}, time.time() + 6
            while len(out) < len(chs):
                for m, d in zip(maths, chs):
                    if d in out:
                        continue
                    self.cmd(f":WAV:SOUR {m[1:]}", check=False)
                    text = self.query(":WAV:DATA?").rstrip(",")
                    try:
                        bits = "".join("1" if float(v) > 0 else "0" for v in text.split(","))
                    except ValueError:              # empty or garbled: not ready
                        continue
                    if len(bits) == points and accept(d, bits):
                        out[d] = bits
                if time.time() > end:
                    raise ScopeError(f"no steady math trace for {', '.join(f'D{d}' for d in chs if d not in out)}")
            return out

        try:
            if running:
                self.cmd(":STOP")
            # a hidden channel gives no trace
            self.cmds([f":LA:DIG:ENAB D{d},1" for d in hidden] +
                      [f"{m}:{c}" for m, d in zip(maths, chs)
                       for c in (f"LSO1 D{d}", f"LSO2 D{d}", "OPER OR", "DISP 1")] +
                      [f":WAV:SOUR {maths[0][1:]}", ":WAV:MODE NORM", ":WAV:FORM ASC"])
            time.sleep(0.6)
            direct = traces(lambda d, bits: True)
            self.cmds([f"{m}:OPER NOT" for m in maths])
            flip = str.maketrans("01", "10")
            traces(lambda d, bits: bits.translate(flip) == direct[d])
            step, start = float(self.query(":WAV:XINC?")), float(self.query(":WAV:XOR?"))
        finally:
            self.cmds([f"{m}:{k} {v}" for m in maths for k, v in zip(keys, old[m])] +
                      [f":LA:DIG:ENAB D{d},0" for d in hidden])
            if running:
                self.cmd(":RUN")
        return [start + i * step for i in range(points)], direct

    def preset_logic(self):
        """Rev B test pads on D0..D7; the analog channels stay as they are."""
        st = self.logic(LOGIC_THR, on=range(16), labels=LOGIC_PADS)    # all 16: see logic_rows
        self.cmd(":TIM:ROLL 0")             # from 50 ms/div it would roll: no trigger, half-filled captures
        self.cmd(":TIM:MAIN:SCAL 0.02")
        self.cmd(":ACQ:MDEP 10M")           # the default 10k gives 80 us steps: too coarse for 9600 baud
        self.trig("D0", None, "POS", "AUTO")
        self.cmd(":RUN")
        return st

    def preset(self, name, probe):
        p = PRESETS[name]
        for ch in range(1, 5):
            if ch in p["chans"]:
                label, scale, offset = p["chans"][ch]
                self.chan(ch, on=True, scale=scale, offset=offset, coupling="DC", imp="OMEG", label=label, probe=probe)
            else:
                self.chan(ch, on=False)
        self.cmd(f":TIM:MAIN:SCAL {p['timebase']}")
        src, level, slope = p["trig"]
        self.trig(src, level, slope, "AUTO")
        self.cmd(":RUN")


def crossings(t, ref, sig, level):
    """Value of sig at every crossing of ref through level: (time, 'rise'|'fall', sig volts), interpolated."""
    out = []
    for i in range(1, len(ref)):
        a, b = ref[i - 1], ref[i]
        if (a < level) != (b < level):
            f = (level - a) / (b - a)
            out.append((t[i - 1] + f * (t[i] - t[i - 1]), "rise" if b > a else "fall",
                        sig[i - 1] + f * (sig[i] - sig[i - 1])))
    return out


def parse_logic(text):
    """Event table of a parallel decoder ("-48.32ms,0001," per line) -> [(time s, value)]"""
    out = []
    for line in text.splitlines()[2:]:
        if not line.strip():
            continue
        m = re.match(r"(-?[\d.]+)([^\d,]+),([0-9A-Fa-f]+),", line)
        unit = m and m[2].strip().replace("\xc2\xb5", "u").replace("\xce\xbc", "u").replace("\xb5", "u")
        if unit not in UNITS:
            raise ScopeError(f"decoder table line not understood: {line!r}")
        out.append((float(m[1]) * UNITS[unit], int(m[3], 16)))
    return out


def decode_rs232(rows, d, baud, end):
    """[(time s of the start bit, byte, stop bit ok)] on channel Dd: 8N1, idle high (TTL side). end: capture end (s)."""
    bit = 1 / baud
    edges = [(rows[0][0], rows[0][1] >> d & 1)]
    for t, v in rows[1:]:
        if v >> d & 1 != edges[-1][1]:
            edges.append((t, v >> d & 1))
    out, free, k = [], rows[0][0], 0
    for i in range(1, len(edges)):
        start = edges[i][0]
        if edges[i][1] or start < free or start + 9.5 * bit > end:
            continue
        bits, k = [], i
        for n in range(1, 10):              # middle of the 8 data bits and the stop bit
            while k + 1 < len(edges) and edges[k + 1][0] <= start + (n + 0.5) * bit:
                k += 1
            bits.append(edges[k][1])
        out.append((start, sum(b << n for n, b in enumerate(bits[:8])), bool(bits[8])))
        free = start + 9.4 * bit
    return out


def rs232_lines(frames, baud, gap=0.005):
    """Bytes joined into (time, text): a new line after CR / LF or a pause; <0D> = not printable, <?> = no stop bit."""
    out, last = [], None
    for t, b, ok in frames:
        if last is None or t - last > 10 / baud + gap or (out[-1][1].endswith(("<0D>", "<0A>")) and b not in (10, 13)):
            out.append([t, ""])
        out[-1][1] += "<?>" if not ok else chr(b) if 32 <= b < 127 else f"<{b:02X}>"
        last = t
    return out


def strip(bits, width=100):
    """Trace as text: _ low, # high, | both within that character."""
    n = max(1, len(bits) // width)
    parts = [bits[i:i + n] for i in range(0, len(bits), n)]
    return "".join("|" if "0" in p and "1" in p else "#" if "1" in p else "_" for p in parts)


def describe(bits, step):
    """Edges, share of time high and, from three rising edges on, the mean frequency."""
    rises = [i for i in range(1, len(bits)) if bits[i - 1:i + 1] == "01"]
    edges = len(rises) + bits.count("10")
    if not edges:
        return "high" if bits[0] == "1" else "low"
    text = f"{edges} edges, high {100 * bits.count('1') / len(bits):.0f} %"
    if len(rises) > 2:
        text += f", ~{(len(rises) - 1) / ((rises[-1] - rises[0]) * step):.4g} Hz"
    return text


def is_logic(ch):
    return isinstance(ch, str) and ch.startswith("D")


def source(ch):
    """SCPI name of a channel: 1..4 -> CHAN1.., "D0".."D15" as it is."""
    return ch if is_logic(ch) else f"CHAN{ch}"


def channel(s):
    """Command line channel: 1..4 -> int, D0..D15 -> "D0".."""
    u = s.strip().upper()
    if u in ("1", "2", "3", "4"):
        return int(u)
    if u.startswith("D") and u[1:].isdigit() and int(u[1:]) < 16:
        return f"D{int(u[1:])}"
    raise argparse.ArgumentTypeError(f"{s!r}: 1..4 or D0..D15")


def chans(s):
    return [channel(c) for c in s.split(",")]


def logic_list(s):
    """D0-D7,D12 -> [0..7, 12]"""
    out = []
    for part in s.split(","):
        ends = [channel(x) for x in part.split("-")]
        if not all(is_logic(e) for e in ends) or len(ends) > 2:
            raise argparse.ArgumentTypeError(f"{part!r}: D0..D15 or a range like D0-D7")
        nums = [int(e[1:]) for e in ends]
        if nums[0] > nums[-1]:
            raise argparse.ArgumentTypeError(f"{part!r}: range runs backwards")
        out += range(nums[0], nums[-1] + 1)
    return out


def logic_labels(s):
    """D0=TACH_L,D1=TACH_R -> {0: "TACH_L", 1: "TACH_R"}"""
    out = {}
    for part in s.split(","):
        d, eq, text = part.partition("=")
        nums = logic_list(d)
        if not eq or not text or len(nums) != 1:
            raise argparse.ArgumentTypeError(f"{part!r}: expected D0=NAME")
        out[nums[0]] = text
    return out


def main():
    ap = argparse.ArgumentParser(description="Rigol MHO984 over LAN")
    ap.add_argument("--ip", default=IP)
    ap.add_argument("--port", type=int, default=PORT)
    ap.add_argument("--probe", type=float, default=10.0,
                    help="probe ratio: set by chan / preset, checked by meas / wave / crossings (default 10x)")
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("idn", help="identify; check the link")
    a = sub.add_parser("scpi", help="send commands; queries print their reply")
    a.add_argument("cmds", nargs="+")
    a = sub.add_parser("shot", help="screenshot as PNG")
    a.add_argument("file")
    a = sub.add_parser("meas", help="measurements, e.g. VTOP,VBAS,FREQ,PDUT,RTIM or RRDelay with --ch2")
    a.add_argument("items")
    a.add_argument("--ch", type=chans, default=[1], help="channels, e.g. 1,3 or D0,D1")
    a.add_argument("--ch2", type=channel, help="second source for delay / phase items")
    a.add_argument("--keep", action="store_true", help="leave the items in the on-screen Result panel")
    a.add_argument("--wait", type=float, default=1.0, help="seconds to let the scope update first")
    a = sub.add_parser("chan", help="set up a channel")
    a.add_argument("ch", type=int)
    a.add_argument("--on", action="store_true"); a.add_argument("--off", action="store_true")
    a.add_argument("--scale", type=float); a.add_argument("--offset", type=float)
    a.add_argument("--coupling", choices=("DC", "AC", "GND")); a.add_argument("--bwl", choices=("OFF", "20M", "250M"))
    a.add_argument("--imp", choices=("OMEG", "FIFTy"), help="FIFTy: 5 Vrms max on that input")
    a.add_argument("--label")
    a = sub.add_parser("timebase", help="s/div (and --offset s)")
    a.add_argument("scale", type=float); a.add_argument("--offset", type=float)
    a = sub.add_parser("logic", help="logic probe (PLA2216): threshold, channels, labels; prints the state")
    a.add_argument("--thr", type=float, help="threshold in V, all 16 channels (1.65 for 3.3 V logic)")
    a.add_argument("--on", type=logic_list, help="channels to show, e.g. D0-D7,D12")
    a.add_argument("--off", type=logic_list, help="channels to hide")
    a.add_argument("--label", type=logic_labels, help="e.g. D0=TACH_L,D1=TACH_R")
    a = sub.add_parser("logic-save", help="every change of the logic channels on the screen, as CSV")
    a.add_argument("file")
    a.add_argument("--ch", type=logic_list, help="channels, e.g. D0-D7 (default: the ones shown)")
    a.add_argument("--rs232", type=logic_list, default=[], help="also print the text on these, e.g. D4-D7 (8N1, idle high)")
    a.add_argument("--baud", type=int, default=9600)
    a = sub.add_parser("logic-look", help="quick look at up to 4 logic channels: the 1000 screen points (slow signals)")
    a.add_argument("file", nargs="?", help="also write the points as CSV")
    a.add_argument("--ch", type=logic_list, default=[0, 1, 2, 3], help="up to 4 channels (default D0-D3)")
    a = sub.add_parser("trig", help="edge trigger; with --pulse-below a pulse-width trigger")
    a.add_argument("--pulse-below", type=float, help="trigger on pulses shorter than this (s); needs --src; "
                   "--slope POS / NEG = high / low pulse")
    a.add_argument("--src", type=channel, help="1..4 or D0..D15"); a.add_argument("--level", type=float)
    a.add_argument("--slope", choices=("POS", "NEG", "RFAL")); a.add_argument("--sweep", choices=("AUTO", "NORM", "SING"))
    for name in ("run", "stop", "single"):
        sub.add_parser(name)
    a = sub.add_parser("wave", help="waveform to CSV (time s, volts)")
    a.add_argument("ch", type=int); a.add_argument("file")
    a.add_argument("--raw", action="store_true", help="whole memory (stops the scope); default the 1000 screen points")
    a = sub.add_parser("crossings", help="SIG volts at each REF edge: switching levels of a threshold circuit")
    a.add_argument("--sig", type=int, required=True, help="channel whose voltage is read (e.g. the tach line)")
    a.add_argument("--ref", type=int, required=True, help="channel whose edges are used (e.g. the Schmitt output)")
    a.add_argument("--level", type=float, help="REF crossing level (default: half way between its min and max)")
    a.add_argument("--raw", action="store_true", help="whole memory instead of the screen points")
    a = sub.add_parser("gen", help="built-in generator G1 / G2 (output off while changing; read back)")
    a.add_argument("ch", type=int, choices=(1, 2))
    a.add_argument("--func", choices=("SIN", "SQU", "RAMP", "NOIS", "DC", "ARB"))
    a.add_argument("--freq", type=float); a.add_argument("--high", type=float); a.add_argument("--low", type=float)
    a.add_argument("--duty", type=float); a.add_argument("--symmetry", type=float, help="ramp symmetry %%, 50 = triangle")
    a.add_argument("--phase", type=float); a.add_argument("--imp", choices=("OMEG", "FIFTy"))
    a.add_argument("--max", type=float, default=10.0, help="refuse levels beyond +-this (default 10 V)")
    a.add_argument("--on", action="store_true"); a.add_argument("--off", action="store_true")
    a.add_argument("--sync", action="store_true", help="align G1 / G2 phase after")
    a = sub.add_parser("preset", help="channel / timebase / trigger starting point: " + ", ".join([*PRESETS, "logic"]))
    a.add_argument("name", choices=sorted([*PRESETS, "logic"]))
    a = sub.add_parser("setup-save", help="save the scope's whole setup to a file")
    a.add_argument("file")
    a = sub.add_parser("setup-load", help="restore a setup saved by setup-save")
    a.add_argument("file")
    args = ap.parse_args()
    if args.what == "logic-look":
        args.ch = list(dict.fromkeys(args.ch))
        if len(args.ch) > 4:
            ap.error("logic-look takes up to 4 channels; logic-save takes all 16")

    s = Scope(args.ip, args.port)
    try:
        if args.what == "idn":
            print(s.query("*IDN?"))
        elif args.what == "scpi":
            for c in args.cmds:
                if "?" in c.split()[0]:
                    print(f"{c} -> {s.query(c)}")
                else:
                    s.cmd(c)
                    print(f"{c} ok")
        elif args.what == "shot":
            data = s.block(":DISP:DATA? PNG")
            open(args.file, "wb").write(data)
            print(f"{args.file}: {len(data)} bytes")
        elif args.what == "meas":
            s.check_probe(set(args.ch) | ({args.ch2} if args.ch2 else set()), args.probe)
            time.sleep(args.wait)
            for ch in args.ch:
                vals = {it: s.meas(it, ch, args.ch2) for it in args.items.split(",")}
                src = "-".join(c if is_logic(c) else f"CH{c}" for c in (ch, args.ch2) if c)
                print(src, "  ".join(f"{k} {'--' if v is None else f'{v:.6g}'}" for k, v in vals.items()))
            if not args.keep:
                s.clear_meas()
        elif args.what == "chan":
            print(s.chan(args.ch, on=True if args.on else False if args.off else None, scale=args.scale,
                         offset=args.offset, coupling=args.coupling, bwl=args.bwl, imp=args.imp, label=args.label,
                         probe=args.probe))
        elif args.what == "timebase":
            s.cmd(f":TIM:MAIN:SCAL {args.scale}")
            if args.offset is not None:
                s.cmd(f":TIM:MAIN:OFFS {args.offset}")
            print("s/div", s.query(":TIM:MAIN:SCAL?"), "offset", s.query(":TIM:MAIN:OFFS?"),
                  "rate", s.query(":ACQ:SRAT?"))
        elif args.what == "logic":
            print(s.logic(args.thr, args.on, args.off, args.label))
        elif args.what == "logic-save":
            chs = args.ch or [d for d in range(16) if s.query(f":LA:DIG:ENAB? D{d}") == "1"]
            rows = s.logic_rows()
            kept = [r for i, r in enumerate(rows)
                    if i == 0 or any((r[1] ^ rows[i - 1][1]) >> d & 1 for d in chs)]
            with open(args.file, "w") as f:
                f.write("time_s," + ",".join(f"D{d}" for d in chs) + "\n")
                f.writelines(f"{t:.9g}," + ",".join(str(v >> d & 1) for d in chs) + "\n" for t, v in kept)
            print(f"{args.file}: {len(kept)} rows from {rows[0][0]:.6g} s;",
                  "  ".join(f"D{d} {sum((a[1] ^ b[1]) >> d & 1 for a, b in zip(rows, rows[1:]))} edges" for d in chs))
            end = rows[0][0] + 10 * float(s.query(":TIM:MAIN:SCAL?"))
            lines = [(t, d, text) for d in args.rs232
                     for t, text in rs232_lines(decode_rs232(rows, d, args.baud, end), args.baud)]
            for t, d, text in sorted(lines):
                print(f"  {t * 1e3:10.2f} ms  D{d}  {text}")
        elif args.what == "logic-look":
            t, traces = s.logic_look(args.ch)
            step = t[1] - t[0]
            print(f"{t[0] * 1e3:.6g} .. {(t[-1] + step) * 1e3:.6g} ms, a point every {step * 1e3:.4g} ms "
                  "(shorter pulses can be missed)")
            for d in args.ch:
                print(f"  D{d:<2} {strip(traces[d])}  {describe(traces[d], step)}")
            if args.file:
                with open(args.file, "w") as f:
                    f.write("time_s," + ",".join(f"D{d}" for d in args.ch) + "\n")
                    f.writelines(f"{a:.9g}," + ",".join(v) + "\n" for a, v in zip(t, zip(*traces.values())))
                print(f"{args.file}: {len(t)} rows")
        elif args.what == "trig" and args.pulse_below is not None:
            if args.src is None or args.slope == "RFAL" or (is_logic(args.src) and args.level is not None):
                raise ScopeError("--pulse-below needs --src, --slope POS or NEG, and no --level on a logic channel")
            print(s.pulse_trig(args.src, args.pulse_below, args.slope or "POS", args.level, args.sweep))
        elif args.what == "trig":
            print(s.trig(args.src, args.level, args.slope, args.sweep))
        elif args.what in ("run", "stop", "single"):
            s.cmd(":" + args.what.upper())
            time.sleep(0.5)
            print("trigger", s.query(":TRIG:STAT?"))
        elif args.what == "wave":
            s.check_probe([args.ch], args.probe)
            t, v = s.wave(args.ch, args.raw)
            with open(args.file, "w") as f:
                f.write("time_s,volts\n")
                f.writelines(f"{a:.9g},{b:.5g}\n" for a, b in zip(t, v))
            print(f"{args.file}: {len(v)} points, {min(v):.3f}..{max(v):.3f} V, {t[1] - t[0]:.3g} s apart")
        elif args.what == "crossings":
            s.check_probe({args.sig, args.ref}, args.probe)
            running = s.query(":TRIG:STAT?") != "STOP"
            s.cmd(":STOP")              # both channels from the same acquisition
            t, ref = s.wave(args.ref, args.raw)
            _, sig = s.wave(args.sig, args.raw)
            if running:
                s.cmd(":RUN")
            level = args.level if args.level is not None else (min(ref) + max(ref)) / 2
            xs = crossings(t, ref, sig, level)
            print(f"CH{args.ref} crossing {level:.3f} V: {len(xs)} edges")
            for when, d, v in xs:
                print(f"  {when * 1e3:10.4f} ms  {d:4}  CH{args.sig} {v:.3f} V")
            for d in ("rise", "fall"):
                vs = [v for _, dd, v in xs if dd == d]
                if vs:
                    print(f"CH{args.sig} at CH{args.ref} {d}: {min(vs):.3f}..{max(vs):.3f} V "
                          f"(mean {sum(vs) / len(vs):.3f}, {len(vs)} edges)")
        elif args.what == "gen":
            st = s.gen(args.ch, args.func, args.freq, args.high, args.low, args.duty, args.symmetry, args.phase,
                       args.imp, args.max, True if args.on else False if args.off else None)
            if args.sync:
                s.cmd(":SOUR1:PHAS:SYNC")
            print(f"G{args.ch}", st)
        elif args.what == "preset" and args.name == "logic":
            print("preset logic set:", s.preset_logic(), s.trig())
        elif args.what == "preset":
            s.preset(args.name, args.probe)
            print(f"preset {args.name} set:", {ch: s.chan(ch)["disp"] for ch in range(1, 5)}, s.trig())
        elif args.what == "setup-save":
            data = s.block(":SYST:SET?")
            open(args.file, "wb").write(data)
            print(f"{args.file}: {len(data)} bytes")
        elif args.what == "setup-load":
            data = open(args.file, "rb").read()
            n = str(len(data))
            s.s.sendall(f":SYST:SET #{len(n)}{n}".encode() + data + b"\n")
            time.sleep(2)
            s.query("*OPC?", timeout=20)
            errs = s.errors()
            if errs:
                raise ScopeError(f"setup-load: {errs}")
            print(f"{args.file} loaded")
    except ScopeError as e:
        sys.exit(f"Scope: {e}")


if __name__ == "__main__":
    main()
