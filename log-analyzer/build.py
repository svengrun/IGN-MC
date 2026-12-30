#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds dist/: one self-contained log_analyzer.py (viewer.html inside), launchers, README.md and LICENSE,
plus dist/IGN-MC-log-analyzer-<version>.zip with all of it. Then runs the tests against the built script.

The version is IGN_MC_FW_VERSION when set (release builds: the tag's version, like the firmware),
otherwise the build time YYYY-MM-DD-HHMM."""

import datetime
import glob
import os
import stat
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
DIST = os.path.join(HERE, "dist")

COMMAND = """#!/bin/bash
# Double-click in Finder: analyzes every log file in this folder and opens the charts.
cd "$(dirname "$0")"
python3 log_analyzer.py
echo
read -n 1 -s -r -p "Press any key to close this window"
"""

BAT = """@echo off
rem Double-click: analyzes every log file in this folder and opens the charts.
cd /d "%~dp0"
py -3 log_analyzer.py 2>nul || python log_analyzer.py
echo.
pause
"""


def main():
    os.makedirs(DIST, exist_ok=True)
    with open(os.path.join(HERE, "log_analyzer.py"), encoding="utf-8") as f:
        src = f.read()
    with open(os.path.join(HERE, "viewer.html"), encoding="utf-8") as f:
        html = f.read()
    marker = 'HTML_TEMPLATE = r"""__HTML__"""'
    assert marker in src and '"""' not in html
    src = src.replace(marker, 'HTML_TEMPLATE = r"""' + html + '"""')
    version = os.environ.get("IGN_MC_FW_VERSION") or datetime.datetime.now().strftime("%Y-%m-%d-%H%M")
    vline = 'VERSION = "dev"'
    assert vline in src
    src = src.replace(vline, f'VERSION = "{version}"', 1)
    out = os.path.join(DIST, "log_analyzer.py")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(src)
    files = {"log_analyzer.py": out}
    for name, text in (("Analyze logs (Mac).command", COMMAND), ("Analyze logs (Windows).bat", BAT)):
        p = os.path.join(DIST, name)
        with open(p, "w", encoding="utf-8", newline="\r\n" if name.endswith(".bat") else "\n") as f:
            f.write(text)
        files[name] = p
    os.chmod(files["Analyze logs (Mac).command"], 0o755)
    os.chmod(out, 0o755)
    files["README.md"] = os.path.join(HERE, "README.md")
    files["LICENSE"] = os.path.join(os.path.dirname(HERE), "LICENSE")
    for old in glob.glob(os.path.join(DIST, "IGN-MC-log-analyzer*.zip")):
        os.remove(old)
    z = os.path.join(DIST, f"IGN-MC-log-analyzer-{version}.zip")
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as zf:
        for name, p in files.items():
            info = zipfile.ZipInfo("IGN-MC-log-analyzer/" + name)
            info.compress_type = zipfile.ZIP_DEFLATED
            mode = os.stat(p).st_mode
            info.external_attr = (stat.S_IFREG | (mode & 0o777)) << 16
            with open(p, "rb") as f:
                zf.writestr(info, f.read())
    print(f"Built {out} ({os.path.getsize(out) // 1024} KB) and {z}")
    env = dict(os.environ, IGN_MC_LA=out)
    r = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", os.path.join(HERE, "test")], env=env)
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
