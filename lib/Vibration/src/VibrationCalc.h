// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Vibration from accelerometer samples, no Arduino or hardware code (host-tested:
// lib/Vibration/test). One window (1 s) of 3-axis samples in g:
//   rms: total vibration, the RMS of the acceleration with each axis' mean (gravity,
//        mounting tilt) removed, all frequencies the sensor passes.
//   1x / 2x: RMS of the component at crank frequency (rpm / 60: prop and crank imbalance)
//        and at twice that (4-cylinder firing), the three axes combined, so the result
//        doesn't depend on how the unit is mounted. Hann window, Goertzel at the exact
//        frequency. Only from MIN_ORDER_RPM and while 2x stays well below half the
//        sample rate.
// The values depend on the mounting: compare them with themselves (trend, mag check,
// before / after balancing), not with numbers from elsewhere.

#include <stdint.h>

class VibrationCalc {
public:
  static constexpr int   MAX_SAMPLES   = 1000;   // one window at 1 kHz
  static constexpr float MIN_ORDER_RPM = 300;

  struct Result {
    float rms = 0;          // g
    float x1 = 0, x2 = 0;   // g RMS at 1x / 2x crank frequency
    bool  orders = false;   // x1 / x2 valid
  };

  // Sample rate in Hz and samples per window (<= MAX_SAMPLES). False if out of range.
  bool begin(float sampleHz, int window);
  void add(float x, float y, float z);   // one sample, g
  bool full() const { return _n >= _window; }
  int  count() const { return _n; }
  void clear() { _n = 0; }
  // Over the samples collected since clear(); rpm = crank speed during the window.
  Result compute(float rpm) const;

private:
  float amplitude(const float* v, float mean, float hz) const;   // g RMS of one axis at hz

  float _fs = 1000;
  int   _window = MAX_SAMPLES;
  int   _n = 0;
  float _x[MAX_SAMPLES], _y[MAX_SAMPLES], _z[MAX_SAMPLES];
  float _hann[MAX_SAMPLES];             // for a full window (made in begin())
  float _hannSum = 0;
};
