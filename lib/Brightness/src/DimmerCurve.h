// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Lighting bus (rev B dimmer input, DA-15 pin 2): calibration curve volts -> screen percent,
// and when the lighting bus is in control. No Arduino deps (host test).
// Points: 2..10, sorted by voltage, at least MIN_GAP apart. Point 1 is the off point: below it
// the lighting bus lets go and the screen goes back to Manual / Auto ("Dimmer off below"), so a
// dead lighting bus (0 V) or panel lights switched off in daylight never leave a dark screen.
// Letting go needs the voltage below off point - HYST for DROP_MS (no flicker from a dimmer that
// reads a little low at night). shownVolts(), which sets the brightness, keeps its value meanwhile:
// a lighting bus that loses its power would otherwise dim the screen all the way before it lets go.
// To know the value from before the drop, shownVolts() follows a falling voltage LAG_MS late
// (a rising one at once). Taking over, also after a short drop, waits until the voltage is steady
// (STEADY_MS within STEADY_V, SETTLE_MS at most), so the screen doesn't follow it up from the off
// point either. Only the first reading after a start / restart() counts at once (a night start stays dim).
// Between points: straight line; above the last point: the last point's percent.

#include <stdint.h>
#include <stddef.h>

class DimmerCurve {
public:
  struct Point { float volts; int pct; };
  static constexpr int   MAX_POINTS = 10, MIN_POINTS = 2;
  static constexpr float MIN_OFF = 1.0f;     // off point at least this: 0 V must be well below it
  static constexpr float MAX_VOLTS = 16.0f;
  static constexpr float MIN_GAP = 0.2f;     // between points
  static constexpr float HYST = 0.3f;        // letting go: this far below the off point ...
  static constexpr uint32_t DROP_MS = 1000;  // ... for this long
  static constexpr uint32_t LAG_MS = 300;    // a falling voltage shows this much later
  static constexpr uint32_t STEADY_MS = 300; // steady: raw and smoothed within STEADY_V this long
  static constexpr float    STEADY_V = 0.3f;
  static constexpr uint32_t SETTLE_MS = 1000;
  static constexpr uint32_t STEP_MS = 50;    // spacing of the kept readings
  static constexpr int   TRACE = 10;         // raw readings kept for the log (0.5 s)
  static constexpr int   MIN_PCT = 5, MAX_PCT = 100;

  // Checks and takes the points (any order: sorted here). False = refused, curve unchanged,
  // err says why (for the web page).
  bool set(const Point* pts, int n, char* err, size_t errLen);
  void clear() { _n = 0; restart(); }
  int   count() const { return _n; }
  bool  valid() const { return _n >= MIN_POINTS; }
  const Point& point(int i) const { return _p[i]; }
  float offVolts() const { return _n ? _p[0].volts : 0.0f; }
  int   percentAt(float volts) const;   // clamped to the first / last point

  // Is the lighting bus in control at this reading (smoothed and raw volts)? Call with every reading.
  bool  follow(uint32_t nowMs, float volts, float raw);
  bool  active() const { return _active; }
  float shownVolts() const { return _shown; }   // while active: the voltage to take the brightness from
  // The raw readings up to the start of the last drop, oldest first, STEP_MS apart. Returns how many.
  int   dropTrace(float* out) const;
  void  restart();

private:
  Point    _p[MAX_POINTS];
  int      _n = 0;
  bool  settled(uint32_t now, float volts, float raw);
  void  keep(uint32_t now, float volts, float raw);

  struct Kept { uint32_t at; float volts, raw; };
  bool     _active = false;
  bool     _fresh = true;        // no reading since restart()
  bool     _low = false;
  bool     _settling = false;    // voltage back, not steady yet
  bool     _steady = false;
  uint32_t _lowSince = 0, _settleSince = 0, _steadySince = 0;
  float    _shown = 0;
  Kept     _kept[TRACE];         // ring, newest at _head - 1
  int      _head = 0, _keptN = 0;
  float    _drop[TRACE];
  int      _dropN = 0;
};
