// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DimmerCurve.h"
#include <stdio.h>

bool DimmerCurve::set(const Point* pts, int n, char* err, size_t errLen) {
  if (n < MIN_POINTS || n > MAX_POINTS) {
    snprintf(err, errLen, "%d to %d points needed", MIN_POINTS, MAX_POINTS);
    return false;
  }
  Point s[MAX_POINTS];
  for (int i = 0; i < n; i++) s[i] = pts[i];
  for (int i = 1; i < n; i++)   // insertion sort by voltage
    for (int j = i; j > 0 && s[j].volts < s[j - 1].volts; j--) { Point t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; }
  for (int i = 0; i < n; i++) {
    if (!(s[i].volts >= 0.0f && s[i].volts <= MAX_VOLTS)) {
      snprintf(err, errLen, "Voltage out of range (0 to %.0f V)", MAX_VOLTS);
      return false;
    }
    if (s[i].pct < MIN_PCT || s[i].pct > MAX_PCT) {
      snprintf(err, errLen, "Brightness out of range (%d to %d %%)", MIN_PCT, MAX_PCT);
      return false;
    }
    if (i && s[i].volts - s[i - 1].volts < MIN_GAP - 0.001f) {
      snprintf(err, errLen, "Points %.1f V and %.1f V are closer than %.1f V", s[i - 1].volts, s[i].volts, MIN_GAP);
      return false;
    }
  }
  if (s[0].volts < MIN_OFF - 0.001f) {
    snprintf(err, errLen, "Off point %.1f V is below %.1f V: a dead lighting bus must read below it",
             s[0].volts, MIN_OFF);
    return false;
  }
  for (int i = 0; i < n; i++) _p[i] = s[i];
  _n = n;
  restart();
  if (errLen) err[0] = 0;
  return true;
}

int DimmerCurve::percentAt(float v) const {
  if (!_n) return MAX_PCT;
  if (v <= _p[0].volts) return _p[0].pct;
  for (int i = 1; i < _n; i++) {
    if (v <= _p[i].volts) {
      const Point& a = _p[i - 1];
      const Point& b = _p[i];
      const float f = (v - a.volts) / (b.volts - a.volts);
      const float pct = a.pct + f * (b.pct - a.pct);
      return (int)(pct + 0.5f);
    }
  }
  return _p[_n - 1].pct;
}

void DimmerCurve::restart() {
  _active = _low = _settling = _steady = false;
  _fresh = true;
  _keptN = _head = _dropN = 0;
}

void DimmerCurve::keep(uint32_t now, float v, float raw) {
  if (_keptN && now - _kept[(_head + TRACE - 1) % TRACE].at < STEP_MS) return;
  _kept[_head] = {now, v, raw};
  _head = (_head + 1) % TRACE;
  if (_keptN < TRACE) _keptN++;
}

int DimmerCurve::dropTrace(float* out) const {
  for (int i = 0; i < _dropN; i++) out[i] = _drop[i];
  return _dropN;
}

// The voltage is there: is it steady enough to take the brightness from it?
bool DimmerCurve::settled(uint32_t now, float v, float raw) {
  if (!_settling) { _settling = true; _settleSince = now; _steady = false; }
  const float d = raw > v ? raw - v : v - raw;
  if (d > STEADY_V) _steady = false;
  else if (!_steady) { _steady = true; _steadySince = now; }
  if ((_steady && now - _steadySince >= STEADY_MS) || now - _settleSince >= SETTLE_MS) {
    _settling = false;
    return true;
  }
  return false;
}

bool DimmerCurve::follow(uint32_t now, float v, float raw) {
  if (!valid()) { restart(); return false; }
  const float off = _p[0].volts;
  const bool fresh = _fresh;
  _fresh = false;
  keep(now, v, raw);
  if (!_active) {
    if (v < off || raw < off) { _settling = false; return false; }
    if (!fresh && !settled(now, v, raw)) return false;
    _active = true;
    _low = _settling = false;
    _shown = v;
    return true;
  }
  if (v < off - HYST || raw < off - HYST) {   // gone, or a short drop: _shown stays
    if (!_low) {
      _low = true;
      _lowSince = now;
      _dropN = _keptN;
      for (int i = 0; i < _keptN; i++) _drop[i] = _kept[(_head + TRACE - _keptN + i) % TRACE].raw;
    } else if (now - _lowSince >= DROP_MS) {
      _active = _low = false;
    }
    _settling = false;
    return _active;
  }
  if (_low) { _low = false; _settling = false; settled(now, v, raw); return true; }
  if (_settling && !settled(now, v, raw)) return true;
  _shown = v;
  for (int i = 0; i < _keptN; i++)
    if (now - _kept[i].at <= LAG_MS && _kept[i].volts > _shown) _shown = _kept[i].volts;
  return true;
}
