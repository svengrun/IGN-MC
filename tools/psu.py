#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bench power supplies for the rev B adapter: Rigol DP932A (LAN) and DP711 (RS-232). Manual: tools/psu.md.

Wiring: DP932A CH1 = primary power (DA-15 pin 5), CH2 = backup
(pin 11), CH3 0..6 V spare; DP711 = lighting bus (pin 2). All negatives to pin 13.

  python3 tools/psu.py status
  python3 tools/psu.py set CH1 12.5            # limits and protection set too, output unchanged
  python3 tools/psu.py on CH1 ; python3 tools/psu.py off ALL
  python3 tools/psu.py meas CH1,CH2 --every 0.2 --for 30 --csv run.csv
  python3 tools/psu.py ramp CH1 8 5 --step 0.02 --dwell 0.5 --csv ramp.csv
  python3 tools/psu.py dip CH1 --base 12 --low 5 --hold 0.5 --repeat 3 --gap 5
  python3 tools/psu.py pull CH2 --hold 2       # output off and on again (faster than setting 0 V)
  python3 tools/psu.py arb CH1 crank.csv --cycles 1 --start   # DP932A built-in arb, 100 ms steps or longer
  python3 tools/psu.py analyzer CH1 --up 1.0 --secs 30 --shot start.bmp   # count current pulses above 1 A
  python3 tools/psu.py rof /Volumes/STICK/RUN1.ROF --items CH1_V,CH1_C --period 1 --csv run1.csv   # offline
  python3 tools/psu.py --psu dp711 set OUT 14 ; python3 tools/psu.py --psu dp711 on OUT

Safety (every command):
- Refuses to run if the DP932A has CH1 / CH2 paired (series / parallel) or tracking on: primary and backup
  must stay independent.
- Voltages above --vmax (default 15 V; CH3 6 V) are refused before anything is sent. Every setting is read back.
- `set` also sets the current limit (default 1.0 A) and, on the DP932A, OVP 18.5 V (CH3 6.2 V) and OCP
  1.2 A after 50 ms (the cold start charges the input caps), all on.
- Every logged run ends with a summary (V / A / W min / mean / max, energy, ranges per step), also after
  Ctrl-C or an error; with --csv it is also written to <name>_summary.csv.
- Sequences (ramp, dip, pull, meas logging, arb) switch the outputs they use off at the end, on Ctrl-C and on
  any error, unless --leave-on. One-shot commands (set, on, off) do only what they say.
Commands: Rigol's DP900 Programming Guide; DP711: only :VOLT, :CURR, :OUTP and
:MEAS:VOLT? / CURR?. Checked with a DP932A (fw 00.01.02, also against a scope) and a DP711 (fw 00.01.05), which
reports errors for values it has taken, so go by the read-back.

DP932A timer (arb): it loads its program on the first start after power-up or *RST and plays that copy
on every later start, whatever was uploaded since. So `arb` sends *RST before each upload: every output goes
off and every channel's limits and protection go back to defaults (`arb` sets them again on its own channel;
it refuses while any output is on). Start: output off, :TIME ON, output on (:TIME ON with the output on
switches it off).
"""
import argparse
import atexit
import csv
import signal
import socket
import sys
import time

DP932A_IP = "192.168.20.35"  # this bench's; --ip for another
DP932A_PORT = 5555
DP711_PORT = "/dev/cu.usbserial-BG04SAQU"  # this bench's RS-232 adapter; --serial for another

OVP = {"CH1": 18.5, "CH2": 18.5, "CH3": 6.2}
VMAX_CH3 = 6.0
OCP_A, OCP_DELAY_MS, CURR_A = 1.2, 50, 1.0


class PsuError(Exception):
    pass


class Link:
    """Line-based SCPI over a TCP socket or a serial port."""

    def __init__(self, ip=None, port=None, serial_dev=None, baud=9600, timeout=3.0):
        self.timeout = timeout
        if serial_dev:
            import serial          # pyserial (PlatformIO's Python has it)
            self.ser = serial.Serial(serial_dev, baud, timeout=timeout)
            self.sock = None
        else:
            self.sock = socket.create_connection((ip, port), timeout=timeout)
            self.ser = None
        self._buf = b""

    def send(self, c):
        data = (c + "\n").encode()
        if self.ser:
            self.ser.write(data)
        else:
            self.sock.sendall(data)

    def line(self):
        end = time.monotonic() + self.timeout
        while b"\n" not in self._buf:
            if time.monotonic() > end:
                raise socket.timeout()
            if self.ser:
                d = self.ser.read(self.ser.in_waiting or 1)
            else:
                self.sock.settimeout(max(0.05, end - time.monotonic()))
                d = self.sock.recv(4096)
                if not d:
                    raise PsuError("connection closed")
            self._buf += d
        line, _, self._buf = self._buf.partition(b"\n")
        return line.decode(errors="replace").strip()


class Supply:
    model = "?"
    channels = ()

    def __init__(self, link):
        self.link = link

    def query(self, q):
        self.link.send(q)
        try:
            return self.link.line()
        except socket.timeout:
            self.link._buf = b""
            raise PsuError(f"{q}: no reply; error queue {self.errors()}") from None

    def errors(self):
        out = []
        for _ in range(20):
            self.link.send(":SYST:ERR?")
            try:
                e = self.link.line()
            except socket.timeout:
                break
            if e.startswith(("0", "+0")):
                break
            out.append(e)
        return out

    def cmd(self, c):
        self.link.send(c)
        time.sleep(0.03)
        errs = self.errors()
        if errs:
            raise PsuError(f"{c}: {errs}")

    def check_channel(self, ch):
        if ch not in self.channels:
            raise PsuError(f"{self.model} has {', '.join(self.channels)}, not {ch}")


class DP932A(Supply):
    model = "DP932A"
    channels = ("CH1", "CH2", "CH3")

    def safe_check(self):
        pair = self.query(":OUTP:PAIR?").upper()
        track = self.query(":OUTP:TRAC?")
        if not pair.startswith("OFF") or track not in ("0", "OFF"):
            raise PsuError(f"CH1 / CH2 tied (pair {pair}, tracking {track}): primary and backup must be independent")

    def set(self, ch, volts, amps):
        self.cmd(f":APPL {ch},{volts:.4f},{amps:.4f}")
        self.cmd(f":OUTP:OVP:VAL {ch},{OVP[ch]}")
        self.cmd(f":OUTP:OVP {ch},ON")
        self.cmd(f":OUTP:OCP:VAL {ch},{OCP_A}")
        self.cmd(f":OUTP:OCP:DELay {ch},{OCP_DELAY_MS}")
        self.cmd(f":OUTP:OCP {ch},ON")
        v, a = (float(x) for x in self.query(f":APPL? {ch}").split(",")[-2:])
        if abs(v - volts) > 0.002 or abs(a - amps) > 0.002:
            raise PsuError(f"{ch} reads back {v} V / {a} A, asked {volts} / {amps}")

    def set_volts(self, ch, volts):
        """Fast path for ramps / dips: voltage only (limits and protection were set by set())."""
        self.link.send(f":APPL {ch},{volts:.4f}")

    def output(self, ch, on):
        self.cmd(f":OUTP {ch},{'ON' if on else 'OFF'}")

    def is_on(self, ch):
        return self.query(f":OUTP? {ch}") in ("1", "ON")

    def meas(self, ch):
        v, a, w = (float(x) for x in self.query(f":MEAS:ALL? {ch}").split(","))
        return v, a, w

    def status(self, ch):
        st = {"out": self.query(f":OUTP? {ch}"), "set": self.query(f":APPL? {ch}"),
              "meas": self.query(f":MEAS:ALL? {ch}"), "mode": self.query(f":OUTP:CVCC? {ch}"),
              "ovp": f"{self.query(f':OUTP:OVP:VAL? {ch}')} {self.query(f':OUTP:OVP? {ch}')}",
              "ocp": f"{self.query(f':OUTP:OCP:VAL? {ch}')} {self.query(f':OUTP:OCP? {ch}')}",
              "tripped": f"OVP {self.query(f':OUTP:OVP:QUES? {ch}')} OCP {self.query(f':OUTP:OCP:QUES? {ch}')}"}
        return st

    def arb(self, ch, steps, cycles, end):
        """Upload (volts, amps, seconds) steps to the built-in timer of one channel.

        *RST first (the timer only loads a program on its first start after power-up or *RST, see the top of
        this file): every output must be off; afterwards only this channel has its limits and protection set."""
        if not 1 <= len(steps) <= 512:
            raise PsuError("arb takes 1..512 steps")
        for v, a, t in steps:
            if t < 0.1:
                raise PsuError(f"arb step {t} s: the DP932A needs 0.1 s or more")
            if a > OCP_A:
                raise PsuError(f"arb current {a} A above the OCP {OCP_A} A")
        on = [c for c in self.channels if self.is_on(c)]
        if on:
            raise PsuError(f"arb resets the supply (*RST) for the upload: switch {', '.join(on)} off first")
        self.link.send("*RST")
        time.sleep(2.0)                 # queries time out for ~1 s after *RST
        self.errors()
        self.safe_check()
        self.set(ch, steps[0][0], max(a for _, a, _ in steps))
        self.cmd(f":TIME:CHANnel {ch}")
        n = int(self.query(":TIME:GROUP:NUM?") or 0)
        if n:
            self.cmd(":TIME:GROUP:INDE 1")
            self.cmd(f":TIME:GROUP:DEL {n}")
        for i, (v, a, t) in enumerate(steps, 1):
            self.cmd(f":TIME:GROUP:INDE {i}")
            self.cmd(f":TIME:GROUP:PARA {v:.4f},{a:.4f},{t:.3f}")
        self.cmd(f":TIME:CYCLE {'I' if cycles == 0 else f'N,{cycles}'}")
        self.cmd(f":TIME:ENDS {end}")
        got = int(self.query(":TIME:GROUP:NUM?"))
        if got != len(steps):
            raise PsuError(f"arb: {got} groups stored, {len(steps)} sent")

    def screenshot(self, path, timeout=10.0):
        """Screen as BMP. The guide only says "hexadecimal string": accept an IEEE block, hex text or raw bytes."""
        self.link.send(":SYST:PRIN?")
        data, end = self.link._buf, time.monotonic() + timeout
        self.link._buf = b""
        quiet = None
        while time.monotonic() < end:
            try:
                if self.link.sock:
                    self.link.sock.settimeout(0.5)
                    d = self.link.sock.recv(65536)
                else:
                    d = self.link.ser.read(65536)
            except socket.timeout:
                d = b""
            if d:
                data += d
                quiet = None
            elif data:
                quiet = quiet or time.monotonic()
                if time.monotonic() - quiet > 1.0:
                    break
            if data[:1] == b"#" and len(data) > 2:
                n = int(data[1:2])
                if len(data) >= 2 + n and len(data) >= 2 + n + int(data[2:2 + n] or 0):
                    break
        if data[:1] == b"#":
            n = int(data[1:2]); size = int(data[2:2 + n]); img = data[2 + n:2 + n + size]
        elif data[:2] == b"BM":
            img = data
        else:
            txt = data.decode(errors="replace").strip().replace(" ", "").replace(",", "")
            img = bytes.fromhex(txt[2:] if txt[:2].lower() == "0x" else txt)
        if img[:2] != b"BM":
            raise PsuError(f"screenshot: not a BMP ({len(data)} bytes, starts {data[:16]!r})")
        img = img.rstrip(b"\n") if len(img) > int.from_bytes(img[2:6], "little") else img
        open(path, "wb").write(img)
        return len(img)

    def analyzer(self, chans, up=None, low=None, common=None, log_path=None):
        """Set up and start the Analyzer. Its results (pulse counts, last width, plots) are only on the screen."""
        self.cmd(":ANAL:STAT OFF")
        if common:
            self.cmd(":ANAL:TYPE COM")
            self.cmd(f":ANAL:COMM:MEAS:TYPE {','.join(common)}")
        else:
            for ch in chans:
                if ch not in ("CH1", "CH2"):
                    raise PsuError("pulse current analysis is on CH1 / CH2 only")
            self.cmd(":ANAL:TYPE CURR")
            self.cmd(f":ANAL:CURR:MEAS:TYPE {','.join(chans)}")
            for ch in chans:
                self.cmd(f":ANAL:CURR:THRE {ch},UP,{'ON' if up is not None else 'OFF'},{up if up is not None else 1}")
                self.cmd(f":ANAL:CURR:THRE {ch},LOW,{'ON' if low is not None else 'OFF'},{low if low is not None else 0.1}")
        if log_path:
            # ROUTe in full (ROUT is -113 on fw 00.01.02). Path unquoted with a drive letter and forward
            # slashes: C:/ internal, D:/ first USB stick (FAT32; exFAT doesn't mount), E:/ second; quotes
            # or backslashes are -141. Setting the route creates the file at once.
            self.cmd(f":ANAL:SAVE:ROUTe {log_path}")
        self.cmd(f":ANAL:SAVE:STAT {'ON' if log_path else 'OFF'}")
        self.cmd(":ANAL:STAT ON")
        return {"type": self.query(":ANAL:TYPE?"), "on": self.query(":ANAL:STAT?"),
                "logger": self.query(":ANAL:SAVE:STAT?")}

    def arb_run(self, ch, on):
        """Start (output off, timer on, output on: the program plays from step 1) or stop the timer."""
        if on:
            if self.is_on(ch):
                self.output(ch, False)
            self.cmd(":TIME ON")
            self.output(ch, True)
        else:
            self.cmd(":TIME OFF")


class DP711(Supply):
    model = "DP711"
    channels = ("OUT",)

    def safe_check(self):
        pass

    def set(self, ch, volts, amps):
        self.cmd(f":VOLT {volts:.3f}")
        self.cmd(f":CURR {amps:.3f}")
        v = float(self.query(":VOLT?"))
        if abs(v - volts) > 0.002:
            raise PsuError(f"DP711 reads back {v} V, asked {volts}")

    def set_volts(self, ch, volts):
        self.link.send(f":VOLT {volts:.3f}")

    def output(self, ch, on):
        self.cmd(f":OUTP {'ON' if on else 'OFF'}")

    def is_on(self, ch):
        return self.query(":OUTP?") in ("1", "ON")

    def meas(self, ch):
        v, a = float(self.query(":MEAS:VOLT?")), float(self.query(":MEAS:CURR?"))
        return v, a, v * a

    def status(self, ch):
        return {"out": self.query(":OUTP?"), "set": self.query(":VOLT?"), "meas": "%.4f V %.4f A" % self.meas(ch)[:2]}


def open_supply(args):
    if args.psu == "dp711":
        s = DP711(Link(serial_dev=args.serial, baud=9600))
    else:
        if not args.ip:
            raise PsuError("DP932A address not known yet: pass --ip")
        s = DP932A(Link(args.ip, args.port))
    idn = s.query("*IDN?")
    if s.model not in idn:
        raise PsuError(f"expected a {s.model}, got {idn!r}; nothing was changed")
    s.idn = idn
    s.safe_check()
    return s


class Guard:
    """Switch the outputs a sequence uses off at the end, on Ctrl-C / SIGTERM and on errors."""

    def __init__(self, supply, chans, leave_on):
        self.s, self.chans, self.leave_on, self.done = supply, chans, leave_on, False
        atexit.register(self.off)
        signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))

    def off(self):
        if self.done or self.leave_on:
            return
        self.done = True
        for ch in self.chans:
            try:
                self.s.output(ch, False)
                print(f"{ch} off", flush=True)
            except Exception as e:      # still try the others
                print(f"{ch}: could not switch off: {e}", file=sys.stderr)


LOGGERS = []                # every Logger of this run: summarised at the end, also after Ctrl-C / errors


class Logger:
    def __init__(self, path, chans):
        self.t0 = time.monotonic()
        self.w = None
        self.path = path
        self.rows = []          # (t, note, [V, A, W per channel])
        LOGGERS.append(self)
        if path:
            self.f = open(path, "w", newline="")
            self.w = csv.writer(self.f)
            self.w.writerow(["t_s", "note"] + [f"{ch}_{k}" for ch in chans for k in ("V", "A", "W")])
        self.chans = chans

    def row(self, s, note=""):
        vals = [x for ch in self.chans for x in s.meas(ch)]
        t = time.monotonic() - self.t0
        print(f"{t:9.3f}  " + "  ".join(f"{ch} {vals[3*i]:7.3f} V {vals[3*i+1]:6.3f} A"
                                         for i, ch in enumerate(self.chans)) + (f"  {note}" if note else ""), flush=True)
        if self.w:
            self.w.writerow([f"{t:.3f}", note] + [f"{x:.4f}" for x in vals])
            self.f.flush()
        self.rows.append((t, note, vals))
        return vals

    def summary(self):
        """Per channel: V / A / W min, mean, max and energy over the run; then V / A range per note (step, dip,
        pulled ...) in the order they came. Printed, and written to <csv>_summary.csv with --csv."""
        if not self.rows:
            return
        out = []                # rows for the summary CSV
        t_all = [r[0] for r in self.rows]
        dur = t_all[-1] - t_all[0]
        print(f"\nSummary: {len(self.rows)} readings over {dur:.1f} s", flush=True)
        for i, ch in enumerate(self.chans):
            col = {k: [r[2][3 * i + j] for r in self.rows] for j, k in enumerate(("V", "A", "W"))}
            wh = sum((col["W"][n] + col["W"][n - 1]) / 2 * (t_all[n] - t_all[n - 1])
                     for n in range(1, len(t_all))) / 3600
            stats = {k: (min(v), sum(v) / len(v), max(v)) for k, v in col.items()}
            print(f"  {ch}  V {stats['V'][0]:.3f} / {stats['V'][1]:.3f} / {stats['V'][2]:.3f}   "
                  f"A {stats['A'][0]:.4f} / {stats['A'][1]:.4f} / {stats['A'][2]:.4f}   "
                  f"W {stats['W'][1]:.3f} mean, {stats['W'][2]:.3f} max   {wh * 1000:.3f} mWh   (min / mean / max)")
            out.append([ch, "all", f"{dur:.3f}", len(self.rows)] +
                       [f"{x:.4f}" for k in ("V", "A", "W") for x in stats[k]] + [f"{wh * 1000:.4f}"])
        groups = []             # consecutive runs of the same note
        for r in self.rows:
            if r[1] and (not groups or groups[-1][0] != r[1]):
                groups.append((r[1], []))
            if r[1]:
                groups[-1][1].append(r)
        show = 1 < len(groups) <= 40          # a long ramp has one step per voltage: those go to the CSV only
        if show:
            print("  by step (V min..max, A min..max):")
        elif len(groups) > 40:
            print(f"  {len(groups)} steps: per-step ranges only in the summary CSV (--csv)")
        for note, rows in (groups if len(groups) > 1 else []):
            parts = []
            for i, ch in enumerate(self.chans):
                v = [r[2][3 * i] for r in rows]; a = [r[2][3 * i + 1] for r in rows]
                parts.append(f"{ch} {min(v):.3f}..{max(v):.3f} V {min(a):.4f}..{max(a):.4f} A")
                out.append([ch, note, f"{rows[-1][0] - rows[0][0]:.3f}", len(rows),
                            f"{min(v):.4f}", f"{sum(v) / len(v):.4f}", f"{max(v):.4f}",
                            f"{min(a):.4f}", f"{sum(a) / len(a):.4f}", f"{max(a):.4f}", "", "", "", ""])
            if show:
                print(f"    {note:22} " + "   ".join(parts))
        if self.path:
            sp = self.path.rsplit(".", 1)[0] + "_summary.csv"
            with open(sp, "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["ch", "part", "secs", "readings", "V_min", "V_mean", "V_max", "A_min", "A_mean", "A_max",
                            "W_min", "W_mean", "W_max", "mWh"])
                w.writerows(out)
            print(f"  summary written to {sp}")

    def sample_for(self, s, secs, every, note=""):
        """Log every `every` s for `secs` s; always takes the full `secs` (a dip's hold time)."""
        end = time.monotonic() + secs
        nxt = time.monotonic()
        while nxt < end:
            self.row(s, note)
            nxt += every
            time.sleep(max(0.0, min(nxt, end) - time.monotonic()))


ROF_PREFIX = {"n": 1e-9, "u": 1e-6, "m": 1e-3, "": 1.0, "k": 1e3}


def parse_rof(path):
    """DP932A Analyzer logger file (.ROF): plain text, one row per line, one `<number><prefix><unit>,` per item
    in the order the items were chosen (`0.505V, 0.375mA,-12.000uW,`); a space or minus before the number,
    the prefix changes per value (u / m / none). No header, time or channel. Returns (units, rows) with the
    values in V / A / W; a row whose units differ from the first row's is refused."""
    units, rows = None, []
    with open(path, encoding="ascii", errors="replace") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            vals, us = [], []
            for field in (x.strip() for x in line.rstrip(",").split(",")):
                num = field.rstrip("VAW")
                unit = field[len(num):]
                pre = num[-1] if num and num[-1] in "numk" else ""
                num = num[:len(num) - len(pre)]
                try:
                    vals.append(float(num) * ROF_PREFIX[pre])
                except ValueError:
                    raise PsuError(f"{path} line {n}: can't read {field!r}") from None
                if unit not in ("V", "A", "W"):
                    raise PsuError(f"{path} line {n}: unknown unit in {field!r}")
                us.append(unit)
            if units is None:
                units = us
            elif us != units:
                raise PsuError(f"{path} line {n}: units {us} differ from the first line's {units}")
            rows.append(vals)
    if not rows:
        raise PsuError(f"{path}: no readings")
    return units, rows


def rof_command(args):
    units, rows = parse_rof(args.file)
    names = [x.strip() for x in args.items.split(",")] if args.items else [f"col{i + 1}" for i in range(len(units))]
    if len(names) != len(units):
        raise PsuError(f"--items names {len(names)} columns, the file has {len(units)}")
    head = ["row"] + (["t_s"] if args.period else []) + [f"{nm}_{u}" for nm, u in zip(names, units)]
    out = [[i] + ([round(i * args.period, 6)] if args.period else []) + r for i, r in enumerate(rows)]
    if args.csv:
        with open(args.csv, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(head)
            w.writerows(out)
        print(f"{args.csv}: {len(rows)} rows")
    else:
        print(",".join(head))
        for r in out:
            print(",".join(f"{x:.6g}" if isinstance(x, float) else str(x) for x in r))
    span = f", {len(rows) * args.period:.1f} s at {args.period} s per row" if args.period else ""
    print(f"\n{args.file}: {len(rows)} rows, {len(units)} columns{span} (min / mean / max)", file=sys.stderr)
    for j, (nm, u) in enumerate(zip(names, units)):
        col = [r[j] for r in rows]
        print(f"  {nm:8} {min(col):.6g} / {sum(col) / len(col):.6g} / {max(col):.6g} {u}", file=sys.stderr)


def chans_of(s, spec):
    chs = list(s.channels) if spec.upper() == "ALL" else [c.upper() for c in spec.split(",")]
    for ch in chs:
        s.check_channel(ch)
    return chs


def vcheck(ch, v, vmax):
    limit = min(vmax, VMAX_CH3) if ch == "CH3" else vmax
    if not 0 <= v <= limit:
        raise PsuError(f"{ch} {v} V outside 0..{limit} V (--vmax); nothing was changed")


def main():
    ap = argparse.ArgumentParser(description="DP932A / DP711 bench supplies")
    ap.add_argument("--psu", choices=("dp932a", "dp711"), default="dp932a")
    ap.add_argument("--ip", default=DP932A_IP, help="DP932A address")
    ap.add_argument("--port", type=int, default=DP932A_PORT)
    ap.add_argument("--serial", default=DP711_PORT, help="DP711 serial port (9600 baud)")
    ap.add_argument("--vmax", type=float, default=15.0, help="refuse voltages above this (CH3: 6 V at most)")
    ap.add_argument("--amps", type=float, default=CURR_A, help="current limit for set / sequences (default 1.0 A)")
    ap.add_argument("--leave-on", action="store_true", help="sequences leave their outputs on at the end")
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("idn")
    a = sub.add_parser("status"); a.add_argument("ch", nargs="?", default="ALL")
    a = sub.add_parser("set", help="voltage (+ current limit and protection); output unchanged")
    a.add_argument("ch"); a.add_argument("volts", type=float)
    for name in ("on", "off"):
        a = sub.add_parser(name); a.add_argument("ch", help="CH1, CH1,CH2 or ALL")
    a = sub.add_parser("meas", help="read V / A / W, once or logged")
    a.add_argument("ch", nargs="?", default="ALL")
    a.add_argument("--every", type=float, default=0.5); a.add_argument("--for", dest="secs", type=float, default=0)
    a.add_argument("--csv")
    a = sub.add_parser("ramp", help="step a channel from one voltage to another, logging")
    a.add_argument("ch"); a.add_argument("start", type=float); a.add_argument("stop", type=float)
    a.add_argument("--step", type=float, default=0.05); a.add_argument("--dwell", type=float, default=0.5)
    a.add_argument("--back", action="store_true", help="and back to the start the same way")
    a.add_argument("--csv")
    a = sub.add_parser("dip", help="base -> low for --hold s -> base, logging")
    a.add_argument("ch"); a.add_argument("--base", type=float, default=12.0); a.add_argument("--low", type=float, required=True)
    a.add_argument("--hold", type=float, required=True); a.add_argument("--settle", type=float, default=3.0)
    a.add_argument("--repeat", type=int, default=1); a.add_argument("--gap", type=float, default=5.0)
    a.add_argument("--every", type=float, default=0.05); a.add_argument("--csv")
    a = sub.add_parser("pull", help="output off for --hold s, then on again (hand-over / restart tests)")
    a.add_argument("ch"); a.add_argument("--hold", type=float, required=True); a.add_argument("--settle", type=float, default=3.0)
    a.add_argument("--every", type=float, default=0.1); a.add_argument("--csv")
    a = sub.add_parser("arb", help="DP932A timer: CSV rows volts,amps,seconds (>= 0.1 s)")
    a.add_argument("ch"); a.add_argument("file")
    a.add_argument("--cycles", type=int, default=1, help="0 = forever"); a.add_argument("--end", choices=("OFF", "LAST"), default="OFF")
    a.add_argument("--start", action="store_true", help="start the timer and switch the channel on after the upload")
    a.add_argument("--log", type=float, metavar="SECS", help="with --start: log V / A for SECS, then off")
    a = sub.add_parser("analyzer", help="DP932A Analyzer: pulse current counts (CH1 / CH2) or plots; results on screen")
    a.add_argument("ch", nargs="?", default="CH1", help="CH1, CH2 or CH1,CH2 (pulse current analysis)")
    a.add_argument("--up", type=float, metavar="A", help="count pulses above this current (0..3.15 A)")
    a.add_argument("--low", type=float, metavar="A", help="count pulses below this current")
    a.add_argument("--common", metavar="ITEMS", help="common analysis instead, e.g. CH1_C,CH2_C,CH1_P (up to 3)")
    a.add_argument("--rof", metavar="PATH", help="also run the logger into this file on the supply: D:/NAME.ROF = USB stick (FAT32), C:/ internal")
    a.add_argument("--secs", type=float, help="run this long (logging V / A / W here too), save the screen, stop")
    a.add_argument("--every", type=float, default=0.5); a.add_argument("--csv")
    a.add_argument("--shot", metavar="FILE.bmp", help="screen file (default analyzer-<time>.bmp with --secs)")
    a.add_argument("--stop", action="store_true", help="stop a running analysis (saves the screen with --shot)")
    a = sub.add_parser("shot", help="DP932A screen as BMP"); a.add_argument("file")
    a = sub.add_parser("scpi", help="any command; queries print their reply")
    a.add_argument("cmds", nargs="+")
    a = sub.add_parser("rof", help="read an Analyzer logger file (.ROF) from the USB stick: no supply needed")
    a.add_argument("file"); a.add_argument("--csv", help="write it here (values in V / A / W) instead of printing")
    a.add_argument("--items", help="column names in the analyzer's order, e.g. CH1_V,CH1_C,CH1_P")
    a.add_argument("--period", type=float, help="s per row, for a time column (about 1 s in common analysis; "
                                                    "not set by the file, check against a known event)")
    args = ap.parse_args()

    if args.what == "rof":
        try:
            rof_command(args)
        except (PsuError, OSError) as e:
            sys.exit(f"PSU: {e}")
        return
    try:
        s = open_supply(args)
        w = args.what
        if w == "idn":
            print(s.idn)
        elif w == "status":
            for ch in chans_of(s, args.ch):
                print(ch, s.status(ch))
        elif w == "set":
            ch = args.ch.upper(); s.check_channel(ch); vcheck(ch, args.volts, args.vmax)
            s.set(ch, args.volts, args.amps)
            print(ch, s.status(ch))
        elif w in ("on", "off"):
            for ch in chans_of(s, args.ch):
                s.output(ch, w == "on")
                print(ch, "on" if s.is_on(ch) else "off")
        elif w == "meas":
            chs = chans_of(s, args.ch)
            log = Logger(args.csv, chs)
            if args.secs:
                log.sample_for(s, args.secs, args.every)
            else:
                log.row(s)
        elif w == "ramp":
            ch = args.ch.upper(); s.check_channel(ch)
            for v in (args.start, args.stop):
                vcheck(ch, v, args.vmax)
            Guard(s, [ch], args.leave_on)
            s.set(ch, args.start, args.amps)
            s.output(ch, True)
            log = Logger(args.csv, [ch])
            n = max(1, round(abs(args.stop - args.start) / args.step))
            pts = [args.start + (args.stop - args.start) * i / n for i in range(n + 1)]
            if args.back:
                pts += pts[-2::-1]
            for v in pts:
                s.set_volts(ch, v)
                time.sleep(args.dwell)
                log.row(s, f"set {v:.3f}")
        elif w == "dip":
            ch = args.ch.upper(); s.check_channel(ch)
            for v in (args.base, args.low):
                vcheck(ch, v, args.vmax)
            Guard(s, [ch], args.leave_on)
            s.set(ch, args.base, args.amps)
            s.output(ch, True)
            log = Logger(args.csv, [ch])
            log.sample_for(s, args.settle, 0.5, "base")
            for i in range(args.repeat):
                s.set_volts(ch, args.low)
                log.sample_for(s, args.hold, args.every, f"dip {i + 1} to {args.low}")
                s.set_volts(ch, args.base)
                log.sample_for(s, args.gap if i + 1 < args.repeat else args.settle, min(0.5, args.every * 5),
                               f"back {i + 1}")
            print("Lowest voltage reached is in the log: a step down on CH1 / CH2 is slow without load (datasheet "
                  "< 400 ms), so a short dip may not reach --low.")
        elif w == "pull":
            ch = args.ch.upper(); s.check_channel(ch)
            if not s.is_on(ch):
                raise PsuError(f"{ch} is off: set it up and switch it on first")
            Guard(s, [], True)          # leaves the channel as it was (on)
            log = Logger(args.csv, [ch])
            log.sample_for(s, 1.0, args.every, "before")
            s.output(ch, False)
            log.sample_for(s, args.hold, args.every, "pulled")
            s.output(ch, True)
            log.sample_for(s, args.settle, args.every, "back")
        elif w == "arb":
            if not isinstance(s, DP932A):
                raise PsuError("the arb is a DP932A feature")
            ch = args.ch.upper(); s.check_channel(ch)
            steps = []
            with open(args.file) as f:
                for row in csv.reader(f):
                    if not row or row[0].strip().startswith("#") or not row[0].strip()[0].isdigit():
                        continue
                    v, a, t = (float(x) for x in row[:3])
                    vcheck(ch, v, args.vmax)
                    steps.append((v, a, t))
            s.arb(ch, steps, args.cycles, args.end)     # *RST, then protection on ch, then the upload
            total = sum(t for *_, t in steps) * (args.cycles or 1)
            print(f"Supply reset (*RST) for the upload: only {ch} has limits and protection set.")
            print(f"{ch}: {len(steps)} steps uploaded, {total:.1f} s per run{' (forever)' if not args.cycles else ''}")
            if args.start:
                Guard(s, [ch], args.leave_on)
                s.arb_run(ch, True)
                if args.log:
                    Logger(None, [ch]).sample_for(s, args.log, 0.1, "arb")
                    s.arb_run(ch, False)
        elif w in ("analyzer", "shot"):
            if not isinstance(s, DP932A):
                raise PsuError("the Analyzer and screenshots are DP932A features")
            if w == "shot":
                print(f"{args.file}: {s.screenshot(args.file)} bytes")
            elif args.stop:
                if args.shot:
                    print(f"{args.shot}: {s.screenshot(args.shot)} bytes")
                s.cmd(":ANAL:STAT OFF")
                print("analyzer stopped" + (" (logger file saved on the supply)" if s.query(":ANAL:SAVE:STAT?") in ("1", "ON") else ""))
            else:
                chs = chans_of(s, args.ch)
                common = [x.strip().upper() for x in args.common.split(",")] if args.common else None
                if common and not 1 <= len(common) <= 3:
                    raise PsuError("--common takes one to three items")
                for v in (args.up, args.low):
                    if v is not None and not 0 <= v <= 3.15:
                        raise PsuError("thresholds are 0..3.15 A")
                print("analyzer", s.analyzer(chs, args.up, args.low, common, args.rof))
                if args.secs:
                    try:
                        Logger(args.csv, chs).sample_for(s, args.secs, args.every, "analyzer")
                    finally:
                        shot = args.shot or time.strftime("analyzer-%Y%m%d-%H%M%S.bmp")
                        try:
                            print(f"{shot}: {s.screenshot(shot)} bytes (the supply stays on its home screen: open the Analyzer there to see results)")
                        finally:
                            s.cmd(":ANAL:STAT OFF")
                            print("analyzer stopped")
                else:
                    print("Running; results on the supply's screen. Stop with: analyzer --stop --shot FILE.bmp")
        elif w == "scpi":
            for c in args.cmds:
                if "?" in c.split()[0]:
                    print(f"{c} -> {s.query(c)}")
                else:
                    s.cmd(c)
                    print(f"{c} ok")
    except PsuError as e:
        sys.exit(f"PSU: {e}")
    except KeyboardInterrupt:
        sys.exit("Stopped")
    finally:
        for lg in LOGGERS:
            if len(lg.rows) > 1:
                lg.summary()


if __name__ == "__main__":
    main()
