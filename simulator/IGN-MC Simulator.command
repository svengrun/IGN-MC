#!/bin/bash
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
# Double-click: builds what changed, starts the simulator and opens it in the browser.
# Closing this window (or Ctrl-C) ends it.
cd "$(dirname "$0")" && exec python3 simulator.py
