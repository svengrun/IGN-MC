// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "VibrationCalc.h"
#include <math.h>

namespace {
constexpr float PI_F = 3.14159265f;
constexpr float MAX_ORDER_FRACTION = 0.4f;   // 2x must stay below 0.4 x sample rate
}  // namespace

bool VibrationCalc::begin(float sampleHz, int window) {
  if (sampleHz <= 0 || window < 16 || window > MAX_SAMPLES) return false;
  _fs = sampleHz;
  _window = window;
  _n = 0;
  _hannSum = 0;
  for (int i = 0; i < window; i++) {
    _hann[i] = 0.5f - 0.5f * cosf(2 * PI_F * i / (window - 1));
    _hannSum += _hann[i];
  }
  return true;
}

void VibrationCalc::add(float x, float y, float z) {
  if (_n >= _window) return;
  _x[_n] = x;
  _y[_n] = y;
  _z[_n] = z;
  _n++;
}

// Goertzel at an arbitrary frequency on the Hann-windowed, mean-free signal.
float VibrationCalc::amplitude(const float* v, float mean, float hz) const {
  const float w = 2 * PI_F * hz / _fs;
  const float coeff = 2 * cosf(w);
  float s1 = 0, s2 = 0;
  for (int i = 0; i < _n; i++) {
    const float s = (v[i] - mean) * _hann[i] + coeff * s1 - s2;
    s2 = s1;
    s1 = s;
  }
  float power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
  if (power < 0) power = 0;
  const float peak = 2 * sqrtf(power) / _hannSum;   // sine amplitude
  return peak / sqrtf(2.0f);                     // as RMS
}

VibrationCalc::Result VibrationCalc::compute(float rpm) const {
  Result r;
  if (_n < 16) return r;
  double mx = 0, my = 0, mz = 0;
  for (int i = 0; i < _n; i++) { mx += _x[i]; my += _y[i]; mz += _z[i]; }
  mx /= _n; my /= _n; mz /= _n;
  double sq = 0;
  for (int i = 0; i < _n; i++) {
    const double dx = _x[i] - mx, dy = _y[i] - my, dz = _z[i] - mz;
    sq += dx * dx + dy * dy + dz * dz;
  }
  r.rms = (float)sqrt(sq / _n);
  const float f1 = rpm / 60;
  if (_n != _window || rpm < MIN_ORDER_RPM || 2 * f1 > MAX_ORDER_FRACTION * _fs) return r;
  auto order = [&](float hz) {
    const float ax = amplitude(_x, (float)mx, hz), ay = amplitude(_y, (float)my, hz),
                az = amplitude(_z, (float)mz, hz);
    return sqrtf(ax * ax + ay * ay + az * az);
  };
  r.x1 = order(f1);
  r.x2 = order(2 * f1);
  r.orders = true;
  return r;
}
