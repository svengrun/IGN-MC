// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Leaves single wrong rpm values out of the stream (no Arduino code, host-tested:
// lib/Emag/test). A P-Mag now and then reports a complete frame with a wrong rpm when the
// upper byte changes (seen in flight: 2304 and 2816 near 2560, 1024 near 1280).
// A jump of more than JUMP counts only once the next frame is off the same way; while the
// rpm keeps moving that way, every frame counts. 0 counts at once. The first frame, and the
// first after GAP_MS without one, is taken as it is. Not for the engine lock: that
// takes every frame.

#include <stdint.h>

class RpmFilter {
public:
  static constexpr int      JUMP   = 150;
  static constexpr uint32_t GAP_MS = 3000;

  uint16_t add(uint16_t raw, uint32_t ms) {
    const bool fresh = !_any || ms - _ms > GAP_MS;
    _any = true;
    _ms = ms;
    const int d = (int)raw - (int)_rpm;
    const int dir = d > JUMP ? 1 : d < -JUMP ? -1 : 0;
    if (fresh || raw == 0 || _rpm == 0 || dir == 0) { _rpm = raw; _dir = 0; }
    else if (dir == _dir) _rpm = raw;       // confirmed, or still moving that way
    else _dir = dir;                        // wait for the next frame
    return _rpm;
  }
  uint16_t rpm() const { return _rpm; }

private:
  uint16_t _rpm = 0;
  int      _dir = 0;        // direction of the last jump, 0 = none
  bool     _any = false;
  uint32_t _ms = 0;
};
