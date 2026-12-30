// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Rev B discrete alert output (DA-15 pin 1): a protected low-side switch driven from the status
// pin (M-Bus 10: Core2 G26, CoreS3 G9). Pin high = pin 1 switched to ground = on, so a
// warning light fed from the bus comes on. On for one of these reasons, the first that applies:
//  - the TD alarm (the screen's CHECK IGNITION)
//  - a settings issue (the E-Mag page's red "Not on BASE"), if chosen, once it has been there
//    for SETTINGS_MS (no flash while something is just being read or switched)
//  - for TEST_MS after a test from the web page, engine turning or not
// The caller leaves out what the user hasn't chosen. Off on rev A (no output there: nothing is
// driven), and until the boot tach check is done. No UI code in here.

#include <stdint.h>

class StatusOutput {
public:
  static constexpr uint32_t TEST_MS = 5000;
  static constexpr uint32_t SETTINGS_MS = 2000;

  enum class Why : uint8_t { Off, Alarm, Settings, Test };

  explicit StatusOutput(int pin) : _pin(pin) {}

  bool available() const;                // rev B adapter
  void setReady() { _ready = true; }     // after the boot tach check
  bool startTest(uint32_t nowMs);        // false: not available or not ready yet
  // Drives the pin; true when why() changed (for the log).
  bool update(uint32_t nowMs, bool alarm, bool settings);

  bool on() const { return _why != Why::Off; }
  Why  why() const { return _why; }
  uint32_t testLeftMs(uint32_t nowMs) const;

private:
  int      _pin;
  bool     _ready = false;
  Why      _why = Why::Off;
  uint32_t _testUntil = 0;       // millis() end of a test, 0 = none
  bool     _settings = false;    // settings issue at the last update, since _since
  uint32_t _since = 0;
};
