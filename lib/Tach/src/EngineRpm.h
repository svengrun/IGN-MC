// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The rpm in use, from the tach inputs or the ignitions' stream (RPM source setting,
// DisplaySettings). One choice for the whole engine, made once per loop() in main.cpp, for
// everything that shows or calculates with rpm: the E-Mag page and the vibration orders.
// Not for the engine lock, which takes every source as it is (EngineLock).
// Hybrid: the stream decides, as the tach may read half at idle: tach from cutRpm up, stream
// below cutRpm - CUT_BAND. Without stream data the tach is all there is.
// No Arduino code (host test: lib/Tach/test/rpm_test.cpp).

#include <stdint.h>
#include "DisplaySettings.h"

class EngineRpm {
public:
  static constexpr uint32_t LIVE_MS = 3000;       // a stream frame counts this long
  static constexpr float    TACHS_AGREE = 0.05f;  // see crank()

  struct In {
    float    tach;       // 0 without pulses
    float    stream;     // the last frame's rpm
    uint32_t frameMs;    // when it came, 0 = none yet
  };

  void update(const In& left, const In& right, const DisplaySettings::Values& v, uint32_t nowMs);

  bool  useTach() const { return _tach; }
  float rpm(int side) const;                      // 0 without a signal
  bool  known(int side) const { return _tach || _live[side]; }   // false = stream in use, no data ("--")

  // One value for the crankshaft both sides are on. Tachs further apart than TACHS_AGREE
  // (lost pulses) aren't averaged: the stream counts then. Without one *sure = false.
  float crank(bool* sure) const;

private:
  In   _in[2] = {};
  bool _live[2] = {false, false};
  bool _tach = true;
  bool _above = false;    // Hybrid's memory for the band
};
