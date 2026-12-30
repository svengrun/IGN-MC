#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts the IGN-MC simulator and opens its window in the browser. Ctrl-C ends it.

  python3 simulator/simulator.py              goes on where it was left
  python3 simulator/simulator.py --reset      as new: settings, SD card and ignitions
"""
import argparse
import os
import shutil
import socket
import subprocess
import sys
import threading
import webbrowser

import build

HERE = os.path.dirname(os.path.abspath(__file__))


def free(port):
    with socket.socket() as s:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            s.bind(("127.0.0.1", port))
            return True
        except OSError:
            return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", default=os.path.join(HERE, "data"), help="folder for settings, SD card, ignitions (default simulator/data)")
    ap.add_argument("--port", type=int, default=8080, help="default 8080")
    ap.add_argument("--reset", action="store_true", help="forget settings, SD card files and ignitions")
    ap.add_argument("--no-browser", action="store_true")
    a = ap.parse_args()
    if not free(a.port):
        sys.exit("Port %d is in use: is the simulator already running? Else choose another one with --port." % a.port)

    print("Building (about a minute at most the first time)...", flush=True)
    out = build.build()
    data = os.path.abspath(a.data)
    if a.reset and os.path.exists(os.path.join(data, "world.bin")):   # a folder of the simulator
        for n in ("sd", "cores3"):                   # only what the simulator itself keeps there
            shutil.rmtree(os.path.join(data, n), ignore_errors=True)
        os.remove(os.path.join(data, "world.bin"))
    os.makedirs(data, exist_ok=True)

    url = "http://127.0.0.1:%d/" % a.port
    print("Simulator: %s\nThe unit's web page: %sweb\nCtrl-C ends it." % (url, url), flush=True)
    p = subprocess.Popen([os.path.join(out, build.EXE), "--data", data, "--window", os.path.join(HERE, "window.html"),
                          "--port", str(a.port)])
    if not a.no_browser:
        threading.Timer(0.7, webbrowser.open, [url]).start()
    try:
        sys.exit(p.wait())
    except KeyboardInterrupt:                        # the simulator got it too and saves its state
        p.wait()


if __name__ == "__main__":
    main()
