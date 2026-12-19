// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Boot screen: "Checking tach..." for holdMs; a touch pauses it, another resumes (and starts
// the time again). Paused, it also offers the firmware in the other slot (the one before the
// last install, or the one that failed to start), with a second tap to start it.

#include <stdint.h>
#include "SerialLogger.h"

namespace BootScreen {
// Blocks until the time is up; tick runs every 10 ms (tach, log, USB commands).
void run(SerialLogger& log, const char* version, uint32_t holdMs, void (*tick)());
}  // namespace BootScreen
