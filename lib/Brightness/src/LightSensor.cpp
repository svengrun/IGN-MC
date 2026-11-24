// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LightSensor.h"
#include <M5Unified.h>
#include <math.h>

namespace {
constexpr uint8_t  ADDR       = 0x23;
constexpr uint32_t FREQ       = 400000;
constexpr uint8_t  ALS_CONTR  = 0x80;   // bits 4..2 gain, bit 0 active
constexpr uint8_t  PS_CONTR   = 0x81;   // bits 1..0 = 0b11: active
constexpr uint8_t  PS_LED     = 0x82;   // LED pulse frequency / duty / current
constexpr uint8_t  PS_PULSES  = 0x83;   // LED pulses per reading
constexpr uint8_t  PS_MEAS    = 0x84;   // repeat rate
constexpr uint8_t  PS_DATA    = 0x8D;   // low byte, then bits 2..0 high + bit 7 saturated
constexpr uint8_t  ALS_MEAS   = 0x85;   // integration time / repeat rate
constexpr uint8_t  PART_ID    = 0x86;   // 0x92 (part 9, revision 2)
constexpr uint8_t  MANUFAC_ID = 0x87;   // 0x05
constexpr uint8_t  ALS_DATA   = 0x88;   // CH1 low, CH1 high, CH0 low, CH0 high: read as one block
constexpr uint8_t  ALS_STATUS = 0x8C;   // bits 6..4 = gain of the data in ALS_DATA
constexpr uint8_t  MEAS_100MS_500MS = 0x03;   // 100 ms integration, every 500 ms
constexpr float    INT_FACTOR = 1.0f;   // integration time / 100 ms
// Lux from ch0 (visible + IR) alone, fitted to a light meter (see .h): lux = A x c^P, c = ch0
// counts at 4x. The datasheet formula subtracts IR (ch1), and behind the CoreS3's dark window
// (which passes IR better) that left almost nothing in dim light: 0.4 lux for 2.2.
constexpr float    CURVE_A    = 2.9f;
constexpr float    CURVE_P    = 0.80f;
// Gains and their ALS_CONTR / status codes (4 and 5 are reserved).
constexpr uint8_t  GAIN_CODE[] = {0, 1, 2, 3, 6, 7};
constexpr float    GAIN_X[]    = {1, 2, 4, 8, 48, 96};
constexpr int      GAINS = sizeof(GAIN_CODE);
constexpr float    COUNT_HIGH = 40000;   // above: one gain step down (16-bit counts)
constexpr float    COUNT_LOW  = 300;     // below: one step up, if the next gain stays below HIGH
float gainOfCode(uint8_t code) {
  for (int i = 0; i < GAINS; i++) if (GAIN_CODE[i] == code) return GAIN_X[i];
  return 0;
}
}  // namespace

bool LightSensor::begin() {
  _present = false;
  if ((M5.In_I2C.readRegister8(ADDR, PART_ID, FREQ) >> 4) != 0x09) return false;
  if (M5.In_I2C.readRegister8(ADDR, MANUFAC_ID, FREQ) != 0x05) return false;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_MEAS, MEAS_100MS_500MS, FREQ)) return false;
  _gainIdx = 2;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_CONTR, GAIN_CODE[_gainIdx] << 2 | 0x01, FREQ)) return false;
  // Proximity: 60 kHz, 100 % duty, 50 mA (0x7B; the default 100 mA isn't needed for a hand),
  // 4 pulses, every 50 ms. A failure here leaves light working, proximity reads fail.
  M5.In_I2C.writeRegister8(ADDR, PS_LED, 0x7B, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_PULSES, 4, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_MEAS, 0x00, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_CONTR, 0x03, FREQ);
  _present = true;
  return true;
}

bool LightSensor::newLight() {
  return _present && (M5.In_I2C.readRegister8(ADDR, ALS_STATUS, FREQ) & 0x04);
}

bool LightSensor::readProximity(uint16_t* counts) {
  if (!_present) return false;
  uint8_t d[2];
  if (!M5.In_I2C.readRegister(ADDR, PS_DATA, d, sizeof(d), FREQ)) return false;
  *counts = (d[1] & 0x80) ? 2047 : (uint16_t)(d[0] | (d[1] & 0x07) << 8);   // saturated = closest
  return true;
}

bool LightSensor::read(float* lux) {
  if (!_present) return false;
  uint8_t d[5];   // CH1 low/high, CH0 low/high (0x88..0x8B), then ALS_STATUS (0x8C)
  if (!M5.In_I2C.readRegister(ADDR, ALS_DATA, d, sizeof(d), FREQ)) return false;
  static_assert(ALS_STATUS == ALS_DATA + 4, "one block read");
  const float ch1 = d[0] | d[1] << 8, ch0 = d[2] | d[3] << 8;
  const float gain = gainOfCode(d[4] >> 4 & 0x07);
  if (gain <= 0) return false;
  // Next gain: one step, from counts taken with the gain set now (read() may see the same
  // reading twice, or one from before the last change: no step then, or it would overshoot).
  const float top = ch0 > ch1 ? ch0 : ch1;
  int next = _gainIdx;
  if (gain != GAIN_X[_gainIdx]) {}
  else if (top > COUNT_HIGH && _gainIdx > 0) next = _gainIdx - 1;
  else if (top < COUNT_LOW && _gainIdx < GAINS - 1 &&
           top * GAIN_X[_gainIdx + 1] / gain < COUNT_HIGH) next = _gainIdx + 1;
  if (next != _gainIdx &&
      M5.In_I2C.writeRegister8(ADDR, ALS_CONTR, GAIN_CODE[next] << 2 | 0x01, FREQ))
    _gainIdx = next;
  if (ch0 >= 65535 || ch1 >= 65535) {   // saturated: brightest at 1x, else the next one lower
    if (gain <= 1) { *lux = MAX_LUX; return true; }
    return false;
  }
  const float c4 = ch0 * 4 / (gain * INT_FACTOR);   // ch0 as counted at 4x, 100 ms
  const float v = c4 > 0 ? CURVE_A * powf(c4, CURVE_P) : 0;
  *lux = v > MAX_LUX ? MAX_LUX : v;
  return true;
}
