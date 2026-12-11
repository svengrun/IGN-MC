// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// E-Mag page display options, set on the web page's Configuration card and kept
// in NVS (namespace "display"). EmagPage reads them; WebUi changes them.

#include <stdint.h>

namespace DisplaySettings {
enum class Volt : uint8_t { Always = 0, Below = 1, Never = 2 };
// Where the E-Mag page's rpm numbers come from (only those: everything else uses the tach).
enum class RpmSrc : uint8_t { Tach = 0, Stream = 1 };

struct Values {
  bool     coilAllRpm = false;          // coil bars (in colour) at every rpm; false = hidden above 2000
  Volt     volt       = Volt::Always;   // the voltage row
  uint16_t voltRpm    = 2000;           // Below: shown below this rpm
  RpmSrc   rpmSrc     = RpmSrc::Tach;   // rpm numbers: tach pulses or the ignition's stream
};

constexpr uint16_t VOLT_RPM_MIN = 500, VOLT_RPM_MAX = 2800, VOLT_RPM_STEP = 100;

void begin();                     // reads NVS once at startup
const Values& get();
uint32_t version();               // changes on every set(): EmagPage relays out
// Checks the ranges (voltRpm VOLT_RPM_MIN..MAX, a multiple of VOLT_RPM_STEP); false = refused.
bool set(const Values& v);
bool check(const Values& v);      // the same range check, nothing stored
}  // namespace DisplaySettings
