// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Notices coil data that no longer changes (no Arduino code, host-tested: lib/Emag/test).
// A P-Mag sometimes stops updating its two coil bytes from a mag check on: every frame then
// repeats them until the engine is shut down, while the rest of the frame stays live.
// Such values say nothing about the coils. Healthy ones stay the same for a few frames at
// most (one frame a second; 9 in the longest run seen).
//
// Frozen after FRAMES equal frames in a row over at least SPAN_MS, counted only with the
// engine turning and the ignition on. Any other value ends it at once; an engine stop or a
// gap in the data doesn't, as the same values may still be sent afterwards.
// Both bytes 0 never count: that is a reading (no coil current), shown as empty bars anyway.

#include <stdint.h>

class CoilWatch {
public:
  static constexpr int      FRAMES  = 30;
  static constexpr uint32_t SPAN_MS = 25000;   // a source sending faster than a P-Mag
  static constexpr uint32_t GAP_MS  = 3000;    // no frame this long: the count starts over
  static constexpr uint16_t MIN_RPM = 300;

  void add(uint8_t coil1, uint8_t coil2, uint16_t rpm, bool off, uint32_t ms) {
    if (!_any || coil1 != _c1 || coil2 != _c2) {
      _any = true;
      _c1 = coil1;
      _c2 = coil2;
      _sinceMs = ms;
      _n = 0;
      _frozen = false;
    }
    if (_n && ms - _lastMs > GAP_MS) _n = 0;
    _lastMs = ms;
    if (_frozen) return;
    if (rpm < MIN_RPM || (!coil1 && !coil2)) { _n = 0; return; }
    if (off) return;                            // held while off: normal, neither counts nor clears
    if (_n++ == 0) _countMs = ms;
    if (_n >= FRAMES && ms - _countMs >= SPAN_MS) _frozen = true;
  }

  bool     frozen() const { return _frozen; }
  uint32_t sinceMs() const { return _sinceMs; }   // first frame with the present values
  uint8_t  coil1() const { return _c1; }
  uint8_t  coil2() const { return _c2; }

private:
  bool     _any = false, _frozen = false;
  uint8_t  _c1 = 0, _c2 = 0;
  int      _n = 0;                                // equal frames counted
  uint32_t _sinceMs = 0, _countMs = 0, _lastMs = 0;
};
