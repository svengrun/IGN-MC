// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Auto brightness logic, no Arduino or hardware code (host-tested: lib/Brightness/test).
// Light: percent = 5 % at 1 lux, 56 % at 20 lux, 100 % at 16000 lux, log-linear between those
// points (the knee at 20 lux: found by trying it on the CoreS3), plus an offset of
// -50..+50 points. Readings are smoothed in log space (3 s time constant), and the shown
// percent only changes by 2 points or more (or to the 5 / 100 % limits).
// Hand hold: proximity readings are compared with a baseline that follows the lowest
// reading at once and a higher one slowly (1/60 of the difference per second, only while
// nothing is near). Near = more than 120 counts above it, gone again below 70. While near
// and for 2 s after, light readings are skipped (a hand's shadow). Near for more than 30 s
// becomes the new baseline (part of the mounting): the hold ends.
// Proximity overloaded by strong light: counts as no hand, and the baseline stays as it is, so
// sun on the sensor can't freeze the brightness. Overloads in between don't restart the 30 s.
// Times are in ms from any monotonic clock (wraps are fine).

#include <stdint.h>

class BrightnessCalc {
public:
  static constexpr int      MIN_PCT = 5, MAX_PCT = 100;
  static constexpr int      MIN_OFFSET = -50, MAX_OFFSET = 50;
  static constexpr float    MAX_LUX = 16000.0f;
  static constexpr float    TAU_S = 3.0f;           // light smoothing time constant
  static constexpr int      HYST_PCT = 2;           // smaller auto changes are left out
  static constexpr float    NEAR_COUNTS = 120;      // above the baseline: something near
  static constexpr float    FAR_COUNTS = 70;        // back below this: gone
  static constexpr uint32_t HOLD_AFTER_MS = 2000;   // keep holding this long after it's gone
  static constexpr float    BASE_RISE_S = 60;       // the baseline follows a higher reading this slowly
  static constexpr uint32_t NEAR_MAX_MS = 30000;    // near longer than this: new baseline

  // The curve: percent for a light level and offset, clamped to 5..100.
  static int percentFor(float lux, int offset);

  void restart();                        // forget the light reading (auto just switched on)
  void setOffset(int points);            // clamped to -50..50
  int  offset() const { return _offset; }
  void setHoldEnabled(bool on);          // off: proximity is ignored and the hold cleared
  bool holdEnabled() const { return _holdOn; }

  // A light reading. Returns the percent to show now, or -1 to keep `shown` (held, or
  // the change is below the hysteresis).
  int light(uint32_t now, float lux, int shown);
  // A proximity reading (counts, more = closer).
  void proximity(uint32_t now, uint16_t counts);
  void proximityOverloaded(uint32_t now);   // instead, when the sensor couldn't measure

  int   target() const;                  // percent for the smoothed light (no hysteresis)
  float lux() const { return _lux; }     // smoothed, < 0 before the first reading
  bool  held() const { return _holdOn && _holding; }
  float baseline() const { return _proxBase; }   // < 0 before the first proximity reading

private:
  static int percentForLog(float logLux, int offset);
  void updateHold(uint32_t now);         // after _near changed or stayed

  int      _offset = 0;
  float    _logLux = 0;                  // smoothed log10(lux)
  float    _lux = -1;
  bool     _haveLight = false;
  uint32_t _lastLight = 0;
  bool     _holdOn = true;
  bool     _haveProx = false;
  uint32_t _lastProx = 0;
  float    _proxBase = -1;
  bool     _near = false;
  uint32_t _nearSince = 0;
  bool     _nearPaused = false;          // near until an overload, the hold not over yet
  bool     _holding = false;
  bool     _holdForever = false;         // near right now: no end time yet
  uint32_t _heldUntil = 0;               // otherwise: hold until this time
};
