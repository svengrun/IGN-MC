#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Flash firmware to M5Stack Core2s / CoreS3s over USB serial and check the version it runs.

  python3 flash_m5.py ../firmware/ign-mc-2026-11-11-1051.m5fw
  python3 flash_m5.py                     the one .m5fw next to this script (release zip)
  python3 flash_m5.py FILE --port /dev/cu.usbserial-5C9A0574631
  python3 flash_m5.py FILE --all          every board of the image's kind, one after another
                                          (not CP210x ports: may be RS-232 adapters)
  python3 flash_m5.py --list              attached Core2s / CoreS3s and the firmware they run

FILE is a .m5fw (same as firmware.bin) from the firmware/ folder. Without FILE, the
.m5fw next to this script is used if there is exactly one (as in the release zip).
The board comes from the image header (chip ESP32 = Core2, ESP32-S3 = CoreS3,
built with `pio run -e m5stack-cores3`); a port of the other kind, or one
that is neither (an RS-232 adapter), isn't flashed (--any-port overrides the latter).
Writes, like PlatformIO: bootloader (0x1000 Core2, 0x0 CoreS3), partition table 0x8000,
OTA selector 0xe000 (boot_app0, so the board boots this app even after an SD / web
update put it on the other slot) and the app at 0x10000. The boot files are in boot/
(Core2) and boot/esp32s3/ (CoreS3).
Then the board restarts and is asked "version" over USB; the answer must match
the version inside FILE.

Needs pyserial and esptool, and sets them up by itself: if the Python it runs
under lacks them, it restarts with flasher/.venv (made on the first run, with
esptool and pyserial installed into it from PyPI; needs internet once), or with
PlatformIO's Python if PlatformIO is installed. Any python3 3.7 or newer works.
"""

import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
VENV = os.path.join(HERE, ".venv")
REQUIREMENTS = ["esptool>=4.7,<5", "pyserial>=3.5"]   # esptool 5 renamed its options
PIO_PYTHON = os.path.expanduser("~/.platformio/penv/Scripts/python.exe" if os.name == "nt"
                                else "~/.platformio/penv/bin/python")
PIO_ESPTOOL = os.path.expanduser("~/.platformio/packages/tool-esptoolpy/esptool.py")
RESTARTED = "IGN_MC_FLASHER_RESTARTED"


def _have(module):
    return importlib.util.find_spec(module) is not None


def _venv_python():
    if os.name == "nt":
        return os.path.join(VENV, "Scripts", "python.exe")
    return os.path.join(VENV, "bin", "python")


def _restart(python):
    """Run this script again under another Python, with the same arguments."""
    os.environ[RESTARTED] = "1"
    cmd = [python, os.path.abspath(__file__)] + sys.argv[1:]
    if os.name == "nt":                       # execv misbehaves in Windows consoles
        sys.exit(subprocess.call(cmd))
    os.execv(python, cmd)


def ensure_dependencies():
    """pyserial and esptool, or restart under a Python that has them."""
    pio = os.path.realpath(sys.executable) == os.path.realpath(PIO_PYTHON)
    if _have("serial") and (_have("esptool") or (pio and os.path.exists(PIO_ESPTOOL))):
        return
    if os.environ.get(RESTARTED):
        sys.exit("pyserial / esptool still missing. Delete %s and run again, or: "
                 "python3 -m pip install \"%s\" \"%s\"" % (VENV, *REQUIREMENTS))
    if os.path.exists(_venv_python()):
        _restart(_venv_python())
    if os.path.exists(PIO_PYTHON) and os.path.exists(PIO_ESPTOOL):
        _restart(PIO_PYTHON)
    if sys.version_info < (3, 7):
        sys.exit("Python 3.7 or newer needed (this is %d.%d)" % sys.version_info[:2])
    print("First run: setting up %s with esptool and pyserial (needs internet, about a minute)..."
          % os.path.relpath(VENV), flush=True)
    # PyYAML (an esptool dependency) is built from source on a Python too new for its
    # wheels, and its optional C part then needs a C compiler (on Windows: Visual C++).
    # esptool works with the pure-Python PyYAML, so skip the C part.
    env = dict(os.environ, PYYAML_FORCE_LIBYAML="0")
    try:
        subprocess.check_call([sys.executable, "-m", "venv", VENV])
        subprocess.check_call([_venv_python(), "-m", "pip", "install", "--disable-pip-version-check",
                               "-q", *REQUIREMENTS], env=env)
    except (subprocess.CalledProcessError, OSError) as e:
        shutil.rmtree(VENV, ignore_errors=True)    # so the next run sets it up again
        sys.exit("Setup failed (%s). Check the internet connection and run again. On Linux the "
                 "venv module may need installing first (Debian/Ubuntu: sudo apt install "
                 "python3-venv)." % e)
    print("Setup done.", flush=True)
    _restart(_venv_python())


ensure_dependencies()
import serial                                 # noqa: E402
from serial.tools import list_ports           # noqa: E402

APP_OFFSET = 0x10000
APP_SLOT_SIZE = 0x640000          # default_16MB.csv: app0 / app1 (both boards)
# Per board, keyed by the image header's chip id (bytes 12..13).
BOARDS = {
    0: dict(name="Core2", chip="esp32", boot=os.path.join(HERE, "boot"), freq="40m",
            parts=[(0x1000, "bootloader.bin"), (0x8000, "partitions.bin"), (0xE000, "boot_app0.bin")],
            usb={(0x1A86, 0x55D4), (0x10C4, 0xEA60)}),   # CH9102 (v1.1, later v1.0), CP2104
    9: dict(name="CoreS3", chip="esp32s3", boot=os.path.join(HERE, "boot", "esp32s3"), freq="80m",
            parts=[(0x0, "bootloader.bin"), (0x8000, "partitions.bin"), (0xE000, "boot_app0.bin")],
            usb={(0x303A, 0x1001), (0x303A, 0x8119)}),   # ESP32-S3 USB serial / JTAG
}
CP210X = (0x10C4, 0xEA60)          # early Core2 v1.0, but also many RS-232 adapters
ALL_USB = set().union(*(b["usb"] for b in BOARDS.values()))
DRIVER_HINT = ("Check the USB cable (some only charge). The Core2's USB chip needs a driver on "
               "Windows and on macOS before 11: WCH CH9102 (Core2 v1.1 and most v1.0) or "
               "Silicon Labs CP210x (early v1.0), from the chip maker's website. The CoreS3 "
               "needs no driver.")
TAG = re.compile(rb"(?:IGN-MC|EMAG)-FW-VERSION:(\d{4}-\d\d-\d\d-\d{4})")   # EMAG = before the rename
VERSION = re.compile(rb"\d{4}-\d\d-\d\d-\d{4}")


def file_version(path):
    """Version inside the image: the tag, or (older builds) the one version string it holds."""
    data = open(path, "rb").read()
    m = TAG.search(data)
    if m:
        return m.group(1).decode(), True
    found = set(VERSION.findall(data))
    return (found.pop().decode() if len(found) == 1 else None), False


def check_image(path):
    """Size and board (BOARDS entry) of the image, or exit."""
    data = open(path, "rb").read()
    if len(data) < 1024 or data[0] != 0xE9:
        sys.exit("%s: not an ESP32 app image (no 0xE9 magic)" % path)
    if len(data) > APP_SLOT_SIZE:
        sys.exit("%s: %d bytes, larger than the %d byte app slot" % (path, len(data), APP_SLOT_SIZE))
    chip = data[12] | data[13] << 8
    if chip not in BOARDS:
        sys.exit("%s: built for chip id %d, neither a Core2 nor a CoreS3" % (path, chip))
    return len(data), BOARDS[chip]


def board_ports(usb=ALL_USB):
    return sorted((p for p in list_ports.comports() if (p.vid, p.pid) in usb),
                  key=lambda p: p.device)


def maybe_adapter(port):
    """True if the USB id doesn't tell an early Core2 from an RS-232 adapter (wired to an ignition?)."""
    return any(p.device == port and (p.vid, p.pid) == CP210X for p in list_ports.comports())


def port_board(port):
    """BOARDS entry for a port, by its USB id; None if unknown (e.g. given with --port)."""
    for p in list_ports.comports():
        if p.device == port:
            return next((b for b in BOARDS.values() if (p.vid, p.pid) in b["usb"]), None)
    return None


def esptool_cmd():
    try:
        import esptool  # noqa: F401
        return [sys.executable, "-m", "esptool"]
    except ImportError:
        pass
    if os.path.exists(PIO_ESPTOOL):
        return [sys.executable, PIO_ESPTOOL]
    sys.exit("esptool missing: pip install esptool (or install PlatformIO)")


def query_version(port, timeout=20.0):
    """Open the port (on macOS this restarts either board), ask "version" until it answers.

    Returns (version, how): how = "query" for the firmware's answer, "boot" for
    the "Firmware ..." line older builds print when USB logging is on.
    The CoreS3's USB port goes away while it restarts, so opening is retried.
    """
    start = time.time()
    while True:
        try:
            s = serial.Serial(port, 115200, timeout=0.1)
            break
        except serial.SerialException as e:
            if time.time() - start > min(timeout, 10.0):
                return None, "port error: %s" % e
            time.sleep(0.3)
    buf = b""
    boot_version = None
    next_ask = time.time() + 1.0
    try:
        while time.time() - start < timeout:
            if time.time() >= next_ask:
                s.write(b"\nversion\n")
                next_ask = time.time() + 0.5
            try:
                buf += s.read(512)
            except serial.SerialException:   # CoreS3: port gone during a restart
                s.close()
                time.sleep(0.3)
                try:
                    s = serial.Serial(port, 115200, timeout=0.1)
                except serial.SerialException:
                    pass
                continue
            m = TAG.search(buf)
            if m:
                return m.group(1).decode(), "query"
            m = re.search(rb"Firmware (\d{4}-\d\d-\d\d-\d{4})", buf)
            if m:
                boot_version = m.group(1).decode()
            buf = buf[-4096:]
    finally:
        s.close()
    if boot_version:
        return boot_version, "boot"
    return None, ("no answer in %.0f s; builds before 2026-11-10-1146 only report it "
                  "with USB logging on" % timeout)


def flash(port, image, baud, board):
    cmd = esptool_cmd() + ["--chip", board["chip"], "--port", port, "--baud", str(baud),
                           "--before", "default_reset", "--after", "hard_reset",
                           "write_flash", "-z", "--flash_mode", "dio", "--flash_freq", board["freq"],
                           "--flash_size", "detect"]
    for offset, name in board["parts"]:
        cmd += ["0x%x" % offset, os.path.join(board["boot"], name)]
    cmd += ["0x%x" % APP_OFFSET, image]
    return subprocess.call(cmd) == 0   # esptool prints its own progress


def flash_one(port, image, want, baud, board, any_port=False):
    print("\n=== %s" % port)
    other = port_board(port)
    if other is not None and other is not board:
        print("FAILED: %s is a %s, the firmware is for the %s" % (port, other["name"], board["name"]))
        return False
    if other is None and not any_port:   # e.g. an RS-232 adapter wired to an ignition
        print("FAILED: %s isn't a Core2 or CoreS3 USB port (nothing sent; --any-port to flash it anyway)"
              % port)
        return False
    running, how = query_version(port, timeout=8.0)
    print("Running now: %s" % (running if running else "unknown (%s)" % how))
    print("Flashing %s (%s) at %d baud" % (os.path.basename(image), want or "version unknown", baud))
    t0 = time.time()
    ok = flash(port, image, baud, board)
    if not ok and baud != 115200:
        print("\nFlash failed at %d baud, retrying at 115200" % baud)
        ok = flash(port, image, 115200, board)
    if not ok:
        print("FAILED: esptool could not write %s" % port)
        return False
    print("Written in %.0f s. Waiting for the %s to report its version..." % (time.time() - t0, board["name"]))
    got, how = query_version(port)
    if got is None:
        print("NOT VERIFIED: %s" % how)
        return False
    if want and got != want:
        print("FAILED: %s runs %s, expected %s" % (board["name"], got, want))
        return False
    note = "" if how == "query" else " (from its boot line)"
    print("OK: %s runs %s%s" % (board["name"], got, note))
    return True


def ask(question):
    try:
        return input(question)
    except EOFError:                   # run from a script
        sys.exit("\nNothing flashed: give the port with --port")


def only_sure(ports, sure):
    """The ports that can't be an RS-232 adapter; says which ones are left out."""
    for p in ports:
        if p not in sure:
            print("Skipped %s: may be an RS-232 adapter (CP210x). If it is a Core2: --port %s" % (p, p))
    if not sure:
        sys.exit("Nothing flashed")
    return sure


def main():
    sys.stdout.reconfigure(line_buffering=True)   # keep our lines in order with esptool's
    ap = argparse.ArgumentParser(description="Flash IGN-MC firmware to M5Stack Core2s / CoreS3s over USB.")
    ap.add_argument("firmware", nargs="?", help=".m5fw or .bin app image")
    ap.add_argument("--port", help="serial port (default: the only board of the image's kind attached)")
    ap.add_argument("--any-port", action="store_true",
                    help="with --port: flash it even if its USB id isn't a known Core2 / CoreS3 one")
    ap.add_argument("--all", action="store_true", help="flash every attached board of the image's kind "
                    "(not CP210x ports, which may be RS-232 adapters: use --port)")
    ap.add_argument("--list", action="store_true", help="list attached Core2s / CoreS3s and their versions")
    ap.add_argument("--baud", type=int, default=460800, help="flash speed (default 460800, "
                    "falls back to 115200 if that fails)")
    a = ap.parse_args()

    if a.list:
        ports = [p.device for p in board_ports()]
        if not ports:
            sys.exit("No Core2 or CoreS3 attached.\n" + DRIVER_HINT)
        for p in ports:
            if maybe_adapter(p):
                print("%s  Core2 or an RS-232 adapter (CP210x): not asked" % p)
                continue
            v, how = query_version(p, timeout=8.0)
            print("%s  %-6s  %s" % (p, (port_board(p) or {}).get("name", "?"),
                                    v if v else "unknown (%s)" % how))
        return
    if not a.firmware:
        here = sorted(f for f in os.listdir(HERE) if f.endswith(".m5fw"))
        if len(here) != 1:
            ap.error("give the firmware file" +
                     (" (several .m5fw next to this script: %s)" % ", ".join(here) if here else ""))
        a.firmware = os.path.join(HERE, here[0])
        print("Using %s (next to this script)" % here[0])

    image = os.path.abspath(a.firmware)
    if not os.path.isfile(image):
        sys.exit("%s: no such file" % a.firmware)
    size, board = check_image(image)
    for _, name in board["parts"]:
        if not os.path.isfile(os.path.join(board["boot"], name)):
            sys.exit("%s missing" % os.path.relpath(os.path.join(board["boot"], name), HERE))
    want, tagged = file_version(image)
    print("Firmware %s: %d bytes, %s, version %s%s" % (os.path.basename(image), size, board["name"],
                                                        want or "unknown",
                                                        "" if tagged or not want else " (older build)"))
    ports = [p.device for p in board_ports(board["usb"])]
    sure = [p for p in ports if not maybe_adapter(p)]

    if a.port:
        targets = [a.port]
    elif not ports:
        sys.exit("No %s attached (looked for USB %s).\n%s" %
                 (board["name"], ", ".join("%04X:%04X" % u for u in sorted(board["usb"])), DRIVER_HINT))
    elif a.all:
        targets = only_sure(ports, sure)
    elif len(ports) == 1 and sure:
        targets = ports
    elif len(ports) == 1:
        print("%s has a CP210x USB chip: an early Core2, or an RS-232 adapter (maybe wired to an ignition)."
              % ports[0])
        if ask("Is it the Core2 (y/N)? ").strip().lower() not in ("y", "yes"):
            sys.exit("Nothing sent")
        targets = ports
    else:
        for i, p in enumerate(ports, 1):
            print("  %d  %s%s" % (i, p, "" if p in sure else "  (CP210x: or an RS-232 adapter?)"))
        choice = ask("Several %ss attached. Flash which (number, or a = all%s)? " %
                     (board["name"], "" if len(sure) == len(ports) else " but the CP210x ones")).strip()
        if choice.lower() == "a":
            targets = only_sure(ports, sure)
        elif choice.isdigit() and 1 <= int(choice) <= len(ports):
            targets = [ports[int(choice) - 1]]
        else:
            sys.exit("Nothing flashed")

    results = [(p, flash_one(p, image, want, a.baud, board, a.any_port)) for p in targets]
    print("\nSummary")
    for p, ok in results:
        print("  %-36s %s" % (p, "OK" if ok else "FAILED"))
    sys.exit(0 if all(ok for _, ok in results) else 1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("\nStopped")
