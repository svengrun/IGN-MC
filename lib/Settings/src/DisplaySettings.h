// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// E-Mag page display options, set on the web page's Configuration card and kept
// in NVS (namespace "display"). EmagPage reads them; WebUi changes them.

#include <stdint.h>

namespace DisplaySettings {
enum class Volt : uint8_t { Always = 0, Below = 1, Never = 2 };
// Where the rpm comes from. Tach: the tach inputs (as before). Stream = no tach wires:
// the ignitions' stream only, no TD. Hybrid: the stream below the cutover, the tach
// above it (for the whole engine). In Stream and Hybrid the engine lock also needs
// the stream to say the engine is stopped (EngineLock). Stream keeps value 1 (it was
// "rpm numbers from the ignition data" before).
enum class RpmSrc : uint8_t { Tach = 0, Stream = 1, Hybrid = 2 };

struct Values {
  bool     coilAllRpm = false;          // coil bars (in colour) at every rpm; false = hidden above 2000
  Volt     volt       = Volt::Always;   // the voltage row
  uint16_t voltRpm    = 2000;           // Below: shown below this rpm
  RpmSrc   rpmSrc     = RpmSrc::Tach;
  uint16_t cutRpm     = 1400;           // Hybrid: tach at and above this, stream below cutRpm - CUT_BAND
};

constexpr uint16_t VOLT_RPM_MIN = 500, VOLT_RPM_MAX = 2800, VOLT_RPM_STEP = 100;
constexpr uint16_t CUT_RPM_MIN = 800, CUT_RPM_MAX = 2500, CUT_RPM_STEP = 100;
constexpr uint16_t CUT_BAND = 150;   // Hybrid: back to the stream below cutRpm - CUT_BAND (no flip-flop)

// Hybrid choice for the whole engine: true = tach. streamLive = some side's stream is live,
// streamMax = the highest live side's stream rpm (the tach may read half at idle, so the
// stream decides). useTach keeps the state between calls. Tach mode: always true; Stream: false.
bool useTach(const Values& v, bool streamLive, float streamMax, bool& useTachState);

void begin();                     // reads NVS once at startup
const Values& get();
uint32_t version();               // changes on every set(): EmagPage relays out
// Checks the ranges (voltRpm VOLT_RPM_MIN..MAX, a multiple of VOLT_RPM_STEP); false = refused.
bool set(const Values& v);
bool check(const Values& v);      // the same range check, nothing stored
}  // namespace DisplaySettings
