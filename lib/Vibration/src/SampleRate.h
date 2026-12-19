// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The sensor's real sample rate, counted while it runs (no Arduino code, host-tested:
// lib/Vibration/test). A count over the 100 ms at startup was up to 7 % off, which put the
// 1x / 2x orders at the wrong frequency. One sample in 2 s is 0.06 %, less as it goes on.

#include <stdint.h>

class SampleRate {
public:
  static constexpr int64_t FIRST_US  = 2000000;    // first result after this long
  static constexpr int64_t NEXT_US   = 20000000;   // later ones
  static constexpr int64_t REBASE_US = 60000000;   // then counted afresh (drift with temperature)

  // n samples were taken from the FIFO; drained: they were all it held at time us.
  void add(int n, bool drained, int64_t us) {
    if (_ref < 0) {                     // counting starts with an empty FIFO
      if (drained) { _ref = us; _count = 0; }
      return;
    }
    _count += n;
    const int64_t t = us - _ref;
    if (!drained || t < (measured() ? NEXT_US : FIRST_US)) return;
    _hz = (float)(_count * 1e6 / t);
    if (t >= REBASE_US) { _ref = us; _count = 0; }
  }
  void gap() { _ref = -1; }             // samples lost: count afresh, the last result stays
  bool measured() const { return _hz > 0; }
  float hz() const { return _hz; }      // 0 until measured

private:
  int64_t _ref = -1;
  int64_t _count = 0;
  float   _hz = 0;
};
