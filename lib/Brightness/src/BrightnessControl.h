// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Screen brightness with persistence in NVS. No UI code in here.

#include <M5Unified.h>
#include <Preferences.h>

class BrightnessControl {
public:
  static constexpr int MIN_PCT = 5;     // never allow a fully dark screen
  static constexpr int MAX_PCT = 100;

  explicit BrightnessControl(const char* nvsNamespace = "brightness");

  void begin();                         // call after M5.begin(): loads + applies saved value

  int  percent() const { return _pct; }
  bool set(int pct);                    // clamps, applies; true if the value changed
  bool adjust(int delta) { return set(_pct + delta); }
  void save();                          // write current value to flash

private:
  void apply();

  const char*  _ns;
  Preferences  _prefs;
  int          _pct = MAX_PCT;
  bool         _started = false;
};
