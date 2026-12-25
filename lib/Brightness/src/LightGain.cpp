// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LightGain.h"
#include <math.h>

namespace {
// Gains and their ALS_CONTR / status codes (4 and 5 are reserved).
constexpr uint8_t GAIN_CODE[LightGain::GAINS] = {0, 1, 2, 3, 6, 7};
constexpr float   GAIN_X[LightGain::GAINS]    = {1, 2, 4, 8, 48, 96};
// Lux from ch0 (visible + IR) alone, fitted to a light meter (see LightSensor.h): lux = A x c^P,
// c = ch0 counts at 4x. The datasheet formula subtracts IR (ch1), and behind the CoreS3's dark
// window (which passes IR better) that left almost nothing in dim light: 0.4 lux for 2.2.
constexpr float   CURVE_A    = 2.9f;
constexpr float   CURVE_P    = 0.80f;
constexpr float   COUNT_HIGH = 40000;   // above: one gain step down (16-bit counts)
constexpr float   COUNT_LOW  = 300;     // below: one step up, if the next gain stays below HIGH
}  // namespace

uint8_t LightGain::code(int idx) { return GAIN_CODE[idx]; }
float   LightGain::times(int idx) { return GAIN_X[idx]; }
float   LightGain::guess(uint16_t ch0, uint16_t ch1) {
  return ch0 > COUNT_HIGH || ch1 > COUNT_HIGH || halfWrapped(ch0, ch1) ? MAX_LUX : 0;
}

LightGain::Result LightGain::take(uint16_t ch0, uint16_t ch1, uint8_t status, int set) {
  Result r = {false, 0, false, set};
  int at = -1;
  for (int i = 0; i < GAINS; i++) if (GAIN_CODE[i] == (status >> 4 & 0x07)) at = i;
  if (at < 0) return r;
  // Next gain: one step, from counts taken with the gain set now (the same reading may be seen
  // twice, or one from before the last change: no step then, or it would overshoot).
  const bool current = at == set;
  const float top = ch0 > ch1 ? ch0 : ch1;
  if (top < NO_COUNTS && at < GAINS - 1) {   // dark? not believed yet
    r.invalid = status & INVALID;
    if (current) r.next = at + 1;
    return r;
  }
  const bool marked = status & INVALID;
  if (top >= NEAR_FULL || (marked && top > COUNT_HIGH) || halfWrapped(ch0, ch1)) {
    r.invalid = true;
    if (current && at > 0) r.next = at - 1;
    if (_overloads < OVERLOAD_MAX) _overloads++;
    if (_overloads < OVERLOAD_MAX) return r;
    r.ok = true;
    r.lux = MAX_LUX;
    return r;
  }
  if (!current) {}
  else if (top > COUNT_HIGH && at > 0) r.next = at - 1;
  else if (top < COUNT_LOW && at < GAINS - 1 && top * GAIN_X[at + 1] / GAIN_X[at] < COUNT_HIGH) r.next = at + 1;
  if (marked) { r.invalid = true; return r; }
  _overloads = 0;
  r.ok = true;
  const float c4 = ch0 * 4 / GAIN_X[at];   // ch0 as counted at 4x, 100 ms
  const float v = c4 > 0 ? CURVE_A * powf(c4, CURVE_P) : 0;
  r.lux = v > MAX_LUX ? MAX_LUX : v;
  return r;
}
