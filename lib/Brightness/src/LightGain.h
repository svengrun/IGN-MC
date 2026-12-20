// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// What to make of one LTR-553 light reading: lux, or leave it out, and the gain for the next
// one. No Arduino or hardware code (host-tested: lib/Brightness/test).
// Seen on the CoreS3 with a strong LED lamp (2026-12-19):
//  - Overload: one channel or both nearly full (65xxx), also "0 / 65488": visible + infrared
//    wrapped to 0, which alone would read as darkness and dim the screen in the sun. Mostly marked
//    invalid (status bit 7).
//  - Covered right after strong light: next to no counts, for many readings on end also marked
//    invalid at 1x / 2x, although it is dark.
// So:
//  - nearly full or marked readings are left out, and the gain goes down a step;
//  - next to no counts (marked or not) are only believed at the highest gain: below it the reading
//    is left out and the gain goes up a step. Real darkness gets there in a few readings;
//    an overloaded sensor shows itself on the way;
//  - OVERLOAD_MAX overloads without a usable reading between them (one more than the steps from
//    the highest gain to the lowest): taken as very bright (a readable screen, never a dark one).

// PENDING: checked with the LED lamp only (2026-12-19), not yet in direct sun. The BL: log lines
// show the raw counts for that.

#include <stdint.h>

class LightGain {
public:
  static constexpr float   MAX_LUX = 16000.0f;   // saturated (bright sun) reads as this
  static constexpr int     GAINS = 6;
  static constexpr int     START = 2;            // 4x
  static constexpr int     OVERLOAD_MAX = 6;
  static constexpr uint16_t NEAR_FULL = 60000;   // seen while overloaded: 61359..65535
  static constexpr uint16_t NO_COUNTS = 20;      // below: dark, or overloaded
  static constexpr uint8_t INVALID = 0x80;       // status bit 7
  static uint8_t code(int idx);                  // ALS_CONTR / status gain code of a gain index
  static float   times(int idx);                 // 1, 2, 4, 8, 48, 96

  struct Result {
    bool  ok;        // lux is usable
    float lux;
    bool  invalid;   // overloaded: marked invalid or nearly full
    int   next;      // gain index to set now (the same: leave it)
  };
  // ch0 / ch1: counts (100 ms); status: register 0x8C read with them; set: the gain index set now.
  Result take(uint16_t ch0, uint16_t ch1, uint8_t status, int set);

private:
  int _overloads = 0;    // since the last usable reading
};
