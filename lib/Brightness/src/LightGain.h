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
//  - Half wrapped (direct sun, 2026-12-24): only the visible + infrared channel far too low, not
//    marked, e.g. "23 / 18858" between readings of 1400 / 1700: 36 lux instead of about 950.
// So:
//  - nearly full readings (or marked ones with high counts) are overloads, and so are those with
//    infrared far above visible + infrared: left out, and the gain goes down a step;
//  - next to no counts are only believed at the highest gain and not marked: below it the reading
//    is left out and the gain goes up a step. Real darkness gets there in a few readings;
//    an overloaded sensor shows itself on the way;
//  - other marked readings are left out but are no overload: darkness must never add up to "very
//    bright";
//  - OVERLOAD_MAX overloads without a usable reading between them (one more than the steps from
//    the highest gain to the lowest): taken as very bright (a readable screen, never a dark one).

// Checked with the LED lamp (2026-12-19) and in direct sun, on a flight (2026-12-24, before the half
// wrapped rule): 5 overloaded readings, all left out, the screen didn't dim; in steady sun at most
// 24899 counts at 1x. The half wrapped rule is only tested on the host, with that flight's readings.

#include <stdint.h>

class LightGain {
public:
  static constexpr float   MAX_LUX = 16000.0f;   // saturated (bright sun) reads as this
  static constexpr int     GAINS = 6;
  static constexpr int     START = GAINS - 1;    // 96x: darkness is believed from the first reading
  static constexpr int     OVERLOAD_MAX = 6;
  static constexpr uint16_t NEAR_FULL = 60000;   // seen while overloaded: 61359..65535
  static constexpr uint16_t NO_COUNTS = 20;      // below: dark, or overloaded
  // Half wrapped: ch1 (infrared) from IR_MIN counts up and more than IR_TIMES ch0. Ordinary light
  // read at most 2.4 times there (3.4 at lower counts, a finger on the sensor). A real infrared
  // source ends up below IR_MIN as the gain goes down, and is read then.
  static constexpr uint16_t IR_MIN = 5000;
  static constexpr int      IR_TIMES = 4;
  static constexpr uint8_t INVALID = 0x80;       // status bit 7
  static uint8_t code(int idx);                  // ALS_CONTR / status gain code of a gain index
  static float   times(int idx);                 // 1, 2, 4, 8, 48, 96

  struct Result {
    bool  ok;        // lux is usable
    float lux;
    bool  invalid;   // marked invalid, or overloaded
    int   next;      // gain index to set now (the same: leave it)
  };
  // ch0 / ch1: counts (100 ms); status: register 0x8C read with them; set: the gain index set now.
  Result take(uint16_t ch0, uint16_t ch1, uint8_t status, int set);
  // For the start, when the first reading (at START) is left out: very bright or dark, from its counts.
  static float guess(uint16_t ch0, uint16_t ch1);

private:
  static bool halfWrapped(uint16_t ch0, uint16_t ch1) { return ch1 >= IR_MIN && ch1 > IR_TIMES * ch0; }
  int _overloads = 0;    // since the last usable reading
};
