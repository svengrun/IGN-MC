// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// How long the passes of loop() take: average and longest since the last take(), for the
// PW: log line. Every pass counts, so a stall can't be missed. A pass is measured from the
// start of one loop() to the start of the next.

#include <stdint.h>

class LoopTime {
public:
  void pass(uint32_t nowUs) {   // first thing in loop(), with micros()
    if (_started) {
      const uint32_t d = nowUs - _last;
      _sum += d;
      _n++;
      if (d > _max) _max = d;
    }
    _started = true;
    _last = nowUs;
  }

  struct Stats { float avgMs = 0, maxMs = 0; };
  Stats take() {
    Stats s;
    if (_n) s.avgMs = _sum / 1000.0f / _n;
    s.maxMs = _max / 1000.0f;
    _sum = 0;
    _n = _max = 0;
    return s;
  }

private:
  bool _started = false;
  uint32_t _last = 0, _n = 0, _max = 0;
  uint64_t _sum = 0;
};
