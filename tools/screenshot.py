#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Save the unit's screen (Core2 or CoreS3) as a PNG, over USB.

    python tools/screenshot.py docs/img/emag.png            # first unit found
    python tools/screenshot.py --port /dev/cu.usbserial-X out.png
    python tools/screenshot.py --series docs/img            # asks for a name per shot
    python tools/screenshot.py --crop 0,170,220,60 strip.png  # part of the screen only

The firmware answers a line "screenshot" on its USB serial port (main.cpp,
sendScreenshot). Opening the port restarts the unit (on macOS even with DTR/RTS
off), so the script waits until it has booted, and --series keeps the port open:
open the pages one after the other while it runs. Needs pyserial (the
PlatformIO Python has it: ~/.platformio/penv/bin/python). A shot takes a few
seconds at 115200 baud; black areas send fastest.
Manual: tools/screenshot.md (options, and how each picture in docs/img is made).
"""
import argparse
import os
import struct
import sys
import time
import zlib

import serial
from serial.tools import list_ports

BOARD_USB = {(0x1A86, 0x55D4), (0x10C4, 0xEA60),   # Core2, same list as flasher/flash_m5.py
             (0x303A, 0x1001), (0x303A, 0x8119)}  # CoreS3 (ESP32-S3 USB serial / JTAG)
HEADER = b"IGN-MC-SCREENSHOT "
END = b"\nIGN-MC-SCREENSHOT-END\n"
# The display reads back 6 bits per colour (0..252): stretch to 0..255.
SCALE = bytes(min(255, round(v * 255 / 252)) for v in range(256))


def find_port():
    ports = sorted(p.device for p in list_ports.comports() if (p.vid, p.pid) in BOARD_USB)
    if not ports:
        sys.exit("No Core2 / CoreS3 found on USB (use --port)")
    if len(ports) > 1:
        print("Several boards found, using %s (others: %s)" % (ports[0], ", ".join(ports[1:])))
    return ports[0]


def open_port(port):
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    s.dtr = False            # set before open(): no auto-reset into the bootloader / restart
    s.rts = False
    s.open()
    wait_ready(s)
    return s


def wait_ready(s, timeout=20.0):
    """Wait until the firmware answers "version" (the port open restarts the unit)."""
    deadline, buf = time.time() + timeout, b""
    while time.time() < deadline:
        s.write(b"\nversion\n")
        buf = (buf + s.read(512))[-4096:]
        if b"IGN-MC-FW-VERSION:" in buf:
            time.sleep(2.0)  # the boot check (1.5 s) answers "version" too: let it end
            s.reset_input_buffer()
            return
        time.sleep(0.3)
    raise TimeoutError("the unit doesn't answer on USB")


def read_exact(s, n, deadline):
    buf = b""
    while len(buf) < n:
        if time.time() > deadline:
            raise TimeoutError("screenshot data stopped after %d of %d bytes" % (len(buf), n))
        buf += s.read(n - len(buf))
    return buf


def grab(s, timeout=60.0):
    """Ask for one screenshot; returns (width, height, rgb bytes)."""
    s.reset_input_buffer()
    s.write(b"\nscreenshot\n")
    deadline = time.time() + timeout
    buf = b""
    while HEADER not in buf or not buf[buf.index(HEADER):].count(b"\n"):
        if time.time() > deadline:
            raise TimeoutError("no answer: is the firmware 2026-11-14-1927 or newer?")
        buf += s.read(256)
        buf = buf[-4096:]
    head = buf[buf.index(HEADER):]
    line, rest = head.split(b"\n", 1)
    _, w, h, fmt = line.decode().split()
    w, h = int(w), int(h)
    if fmt != "RLE24":
        raise ValueError("unknown format %s" % fmt)
    pending = rest

    def take(n):
        nonlocal pending
        if len(pending) < n:
            pending += read_exact(s, n - len(pending), deadline)
        out, pending = pending[:n], pending[n:]
        return out

    rows = []
    for y in range(h):
        (n,) = struct.unpack("<H", take(2))
        data = take(n)
        row = bytearray()
        for i in range(0, n, 4):
            row += data[i + 1:i + 4] * data[i]
        if len(row) != w * 3:
            raise ValueError("row %d has %d pixels, expected %d" % (y, len(row) // 3, w))
        rows.append(bytes(row).translate(SCALE))
    tail = take(len(END))
    if tail != END:
        raise ValueError("end marker missing")
    return w, h, rows


def write_png(path, w, h, rows):
    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    raw = b"".join(b"\x00" + r for r in rows)
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def crop(w, h, rows, box):
    """box = (x, y, width, height)"""
    x, y, cw, ch = box
    if x < 0 or y < 0 or cw <= 0 or ch <= 0 or x + cw > w or y + ch > h:
        raise ValueError("crop %s outside the %dx%d screen" % (box, w, h))
    return cw, ch, [r[x * 3:(x + cw) * 3] for r in rows[y:y + ch]]


def shoot(s, path, box=None):
    t0 = time.time()
    w, h, rows = grab(s)
    if box:
        w, h, rows = crop(w, h, rows, box)
    write_png(path, w, h, rows)
    print("%s  %dx%d  %.1f s" % (path, w, h, time.time() - t0))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", help="PNG file, or a folder with --series")
    ap.add_argument("--port", help="serial port (default: the first Core2 / CoreS3 found)")
    ap.add_argument("--crop", metavar="X,Y,W,H", help="save only this part of the screen")
    ap.add_argument("--series", action="store_true",
                    help="several shots: asks for a file name each time, empty name ends")
    a = ap.parse_args()
    box = tuple(int(v) for v in a.crop.split(",")) if a.crop else None
    s = open_port(a.port or find_port())
    try:
        if not a.series:
            shoot(s, a.out, box)
            return
        while True:
            name = input("Open the page on the unit, then type a name (empty = done): ").strip()
            if not name:
                break
            shoot(s, os.path.join(a.out, name if name.endswith(".png") else name + ".png"), box)
    finally:
        s.close()


if __name__ == "__main__":
    main()
