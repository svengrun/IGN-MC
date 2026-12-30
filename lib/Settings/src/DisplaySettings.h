// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Options set on the web page's Configuration card and kept in NVS (namespace "display"):
// which ignitions are fitted, the E-Mag page's display options (EmagPage reads them) and the
// rev B discrete alert output.
// WebUi changes them.

#include <stdint.h>

namespace DisplaySettings {
enum class Volt : uint8_t { Always = 0, Below = 1, Never = 2 };
// Where the rpm comes from. Tach: the tach inputs. Stream = no tach wires:
// the ignitions' stream only, no TD. Hybrid: the stream below the cutover, the tach
// above it (for the whole engine: EngineRpm). Stream has value 1, which
// in earlier firmware meant "rpm numbers from the ignition data".
enum class RpmSrc : uint8_t { Tach = 0, Stream = 1, Hybrid = 2 };
// When the rev B discrete alert output is on: never, during the TD alarm, or also while the E-Mag page
// says "Not on BASE".
enum class Status : uint8_t { Never = 0, Alarm = 1, AlarmOrSettings = 2 };

struct Values {
  bool     coilAllRpm = false;          // coil bars (in colour) at every rpm; false = hidden above 2000
  Volt     volt       = Volt::Always;   // the voltage row
  uint16_t voltRpm    = 2000;           // Below: shown below this rpm
  RpmSrc   rpmSrc     = RpmSrc::Tach;
  uint16_t cutRpm     = 1400;           // Hybrid: tach at and above this, stream below cutRpm - CUT_BAND
  uint8_t  fitted     = 3;              // bit 0 left, bit 1 right. A side without one is left alone (BaseConfig::setFitted)
  Status   status     = Status::Alarm;  // rev B discrete alert output
};

constexpr uint16_t VOLT_RPM_MIN = 500, VOLT_RPM_MAX = 2800, VOLT_RPM_STEP = 100;
constexpr uint16_t CUT_RPM_MIN = 800, CUT_RPM_MAX = 2500, CUT_RPM_STEP = 100;
constexpr uint16_t CUT_BAND = 150;   // Hybrid: back to the stream below cutRpm - CUT_BAND (no flip-flop)

void begin();                     // reads NVS once at startup
const Values& get();
inline bool fitted(int side) { return get().fitted >> side & 1; }
inline bool bothFitted() { return get().fitted == 3; }   // else there is no TD
uint32_t version();               // changes on every set(): EmagPage relays out
// Checks the ranges (voltRpm VOLT_RPM_MIN..MAX, a multiple of VOLT_RPM_STEP); false = refused.
bool set(const Values& v);
bool check(const Values& v);      // the same range check, nothing stored
}  // namespace DisplaySettings
