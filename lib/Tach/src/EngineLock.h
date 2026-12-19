// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Engine turning or not, from the tach inputs and the ignitions' stream rpm.
// Pages that talk to the ignitions' settings or flash firmware (Config, Setup,
// Wi-Fi, the web page's settings / uploads / downloads) are unavailable while
// it is locked.
//
//  - a tach above the limit, or a stream frame from the last FRESH_MS above it
//    (both sides are on one crankshaft: one side is enough).
// Only data that arrives anyway counts; nothing is asked for and nothing waits. Without
// tach wires the unit starts on the E-Mag page (main.cpp), so the stream says it first.
// The stream source is a hook (main.cpp: the two EmagIgnitions), so this library
// doesn't depend on the protocol one.
#include "TachInput.h"

class EngineLock {
public:
  static constexpr uint32_t FRESH_MS = 5000;   // a stream frame counts this long
  // Side 0 / 1: the last stream frame's time (0 = none) and its rpm.
  using StreamFn = void (*)(int side, uint32_t& frameMs, float& rpm);

  EngineLock(TachInput& left, TachInput& right, float rpm)
      : _left(left), _right(right), _rpm(rpm) {}

  void setStream(StreamFn f) { _stream = f; }
  bool  turning() const { return tachTurning() || streamTurning(); }
  bool  locked() const { return turning(); }
  bool  streamSilent() const;                  // no frame from either side for FRESH_MS
  float rpm() const { return _rpm; }

private:
  bool  tachTurning() const { return _left.rpm() > _rpm || _right.rpm() > _rpm; }
  bool  streamTurning() const;

  TachInput& _left;
  TachInput& _right;
  float      _rpm;
  StreamFn   _stream = nullptr;
};
