// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LightSensor.h"
#include <M5Unified.h>

namespace {
constexpr uint8_t  ADDR       = 0x23;
constexpr uint32_t FREQ       = 400000;
constexpr uint8_t  ALS_CONTR  = 0x80;   // bits 4..2 gain, bit 0 active
constexpr uint8_t  PS_CONTR   = 0x81;   // bits 1..0 = 0b11: active, bit 5: overload flag in PS_DATA on
constexpr uint8_t  PS_LED     = 0x82;   // LED pulse frequency / duty / current
constexpr uint8_t  PS_PULSES  = 0x83;   // LED pulses per reading
constexpr uint8_t  PS_MEAS    = 0x84;   // repeat rate
constexpr uint8_t  PS_DATA    = 0x8D;   // low byte, then bits 2..0 high + bit 7 overloaded (only if on in PS_CONTR)
constexpr uint8_t  ALS_MEAS   = 0x85;   // integration time / repeat rate
constexpr uint8_t  PART_ID    = 0x86;   // 0x92 (part 9, revision 2)
constexpr uint8_t  MANUFAC_ID = 0x87;   // 0x05
constexpr uint8_t  ALS_DATA   = 0x88;   // CH1 low, CH1 high, CH0 low, CH0 high: read as one block
constexpr uint8_t  ALS_STATUS = 0x8C;   // bit 7 = data invalid, bits 6..4 = gain of the data in ALS_DATA
constexpr uint8_t  MEAS_100MS_500MS = 0x03;   // 100 ms integration, every 500 ms
}  // namespace

bool LightSensor::begin() {
  _present = false;
  if ((M5.In_I2C.readRegister8(ADDR, PART_ID, FREQ) >> 4) != 0x09) return false;
  if (M5.In_I2C.readRegister8(ADDR, MANUFAC_ID, FREQ) != 0x05) return false;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_MEAS, MEAS_100MS_500MS, FREQ)) return false;
  _gainIdx = LightGain::START;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_CONTR, LightGain::code(_gainIdx) << 2 | 0x01, FREQ)) return false;
  // Proximity: 60 kHz, 100 % duty, 50 mA (0x7B; the default 100 mA isn't needed for a hand),
  // 4 pulses, every 50 ms. A failure here leaves light working, proximity reads fail.
  M5.In_I2C.writeRegister8(ADDR, PS_LED, 0x7B, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_PULSES, 4, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_MEAS, 0x00, FREQ);
  M5.In_I2C.writeRegister8(ADDR, PS_CONTR, 0x23, FREQ);
  _present = true;
  return true;
}

bool LightSensor::newLight() {
  return _present && (M5.In_I2C.readRegister8(ADDR, ALS_STATUS, FREQ) & 0x04);
}

bool LightSensor::readProximity(uint16_t* counts, bool* overloaded) {
  if (!_present) return false;
  uint8_t d[2];
  if (!M5.In_I2C.readRegister(ADDR, PS_DATA, d, sizeof(d), FREQ)) return false;
  *counts = (uint16_t)(d[0] | (d[1] & 0x07) << 8);
  *overloaded = d[1] & 0x80;
  return true;
}

bool LightSensor::read(float* lux) {
  if (!_present) return false;
  uint8_t d[5];   // CH1 low/high, CH0 low/high (0x88..0x8B), then ALS_STATUS (0x8C)
  if (!M5.In_I2C.readRegister(ADDR, ALS_DATA, d, sizeof(d), FREQ)) return false;
  static_assert(ALS_STATUS == ALS_DATA + 4, "one block read");
  _raw.ch1 = d[0] | d[1] << 8;
  _raw.ch0 = d[2] | d[3] << 8;
  _raw.status = d[4];
  const LightGain::Result r = _gain.take(_raw.ch0, _raw.ch1, _raw.status, _gainIdx);
  if (r.next != _gainIdx &&
      M5.In_I2C.writeRegister8(ADDR, ALS_CONTR, LightGain::code(r.next) << 2 | 0x01, FREQ))
    _gainIdx = r.next;
  if (r.invalid) _invalid++;
  if (r.ok) *lux = r.lux;
  return r.ok;
}
