// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Trial start of newly installed firmware, and switching between the two
// firmware slots.
//
// The bootloader (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE, on in the Arduino ESP32
// build) starts a freshly installed image once as "pending verify". If that image
// doesn't confirm itself before the next restart (crash, hang + reset, power off),
// the bootloader goes back to the previous image. main.cpp keeps Arduino from
// confirming at startup (verifyRollbackLater() returns true); update() confirms
// after CONFIRM_MS of running.
//
// NVS namespace "fw", key "new": the version just installed, so the next start can
// tell a trial ("new" = running) from a rollback ("new" = something else).
// No UI code here.

#include <stddef.h>
#include <stdint.h>

namespace FwTrial {

constexpr uint32_t CONFIRM_MS = 15000;   // running this long = good (also in the texts of BootScreen, Widgets and the manual)

// At startup (before anything else of note). Writes what happened into msg
// ("" if nothing to report), e.g. "Firmware 2026-11-20-1450 failed to start:
// back to 2026-11-18-1953".
void begin(const char* runningVersion, char* msg, size_t len);
// Every loop (also during the boot check). True once, when it confirms.
bool update();
bool pending();      // running image not confirmed yet
const char* slot();  // running slot's partition label, e.g. "app0"
void confirm();      // confirm now (before an install: the IDF refuses one while pending)

// After a successful install (Update.end(true)): remembers the version for the next start.
void installed(const char* version);

// The image in the other slot: true if it is a valid IGN-MC firmware; version
// gets its version, failed whether it was the one that didn't start.
bool other(char* version, size_t len, bool* failed);
// Makes the other slot the boot slot and restarts. Returns only if that failed.
void startOther();

}  // namespace FwTrial
