// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Which adapter PCBA the unit sits on, from a strap on the discrete alert output pin (M-Bus 10:
// Core2 G26, CoreS3 G9). Rev B has a 4.7k pull-down there (the discrete alert output's, off at
// boot); rev A leaves the pin open. Read once at boot, before the pin is used and before
// the RS-232 transmitters come on: internal pull-up on, then internal pull-down on.
//   rev A (open) or no board: high, then low
//   rev B (4.7k to GND):      low,  then low  (4.7k beats the ~45k internal pull-up)
// Anything else (high both times: something drives the pin; reads that disagree) is "unclear" and treated as
// rev A, so rev B features stay hidden. No UI code in here.

#include <stdint.h>

class AdapterBoard {
public:
  enum class Rev : uint8_t { A, B, Unclear };

  // Reads the strap. Leaves the pin as an input without pulls (rev A / unclear) or driven
  // low (rev B: discrete alert output off, as its pull-down holds it anyway).
  static void detect(int pin);

  static Rev  rev() { return _rev; }
  static bool revB() { return _rev == Rev::B; }
  static char letter() { return _rev == Rev::B ? 'B' : 'A'; }   // unclear counts as A
  static bool readUp() { return _up; }       // raw reads, for the log
  static bool readDown() { return _down; }
  static bool noisy() { return _noisy; }     // reads disagreed (then unclear)

  // Pure decision (no Arduino): pin level with the pull-up on, then with the pull-down on.
  static Rev classify(bool upHigh, bool downHigh) {
    if (upHigh && !downHigh) return Rev::A;
    if (!upHigh && !downHigh) return Rev::B;
    return Rev::Unclear;
  }

private:
  static Rev  _rev;
  static bool _up, _down, _noisy;
};
