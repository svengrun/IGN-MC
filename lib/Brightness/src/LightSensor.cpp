// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "LightSensor.h"
#include <M5Unified.h>

namespace {
constexpr uint8_t  ADDR       = 0x23;
constexpr uint32_t FREQ       = 400000;
constexpr uint8_t  ALS_CONTR  = 0x80;   // bits 4..2 gain, bit 0 active
constexpr uint8_t  ALS_MEAS   = 0x85;   // integration time / repeat rate
constexpr uint8_t  PART_ID    = 0x86;   // 0x92 (part 9, revision 2)
constexpr uint8_t  MANUFAC_ID = 0x87;   // 0x05
constexpr uint8_t  ALS_DATA   = 0x88;   // CH1 low, CH1 high, CH0 low, CH0 high: read as one block
constexpr uint8_t  GAIN_4X    = 0x02 << 2;
constexpr uint8_t  MEAS_100MS_500MS = 0x03;   // 100 ms integration, every 500 ms
constexpr float    GAIN       = 4.0f;
constexpr float    INT_FACTOR = 1.0f;   // integration time / 100 ms
}  // namespace

bool LightSensor::begin() {
  _present = false;
  if ((M5.In_I2C.readRegister8(ADDR, PART_ID, FREQ) >> 4) != 0x09) return false;
  if (M5.In_I2C.readRegister8(ADDR, MANUFAC_ID, FREQ) != 0x05) return false;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_MEAS, MEAS_100MS_500MS, FREQ)) return false;
  if (!M5.In_I2C.writeRegister8(ADDR, ALS_CONTR, GAIN_4X | 0x01, FREQ)) return false;
  _present = true;
  return true;
}

bool LightSensor::read(float* lux) {
  if (!_present) return false;
  uint8_t d[4];
  if (!M5.In_I2C.readRegister(ADDR, ALS_DATA, d, sizeof(d), FREQ)) return false;
  const float ch1 = d[0] | d[1] << 8, ch0 = d[2] | d[3] << 8;
  if (ch0 >= 65535 || ch1 >= 65535) { *lux = MAX_LUX; return true; }   // saturated
  if (ch0 + ch1 <= 0) { *lux = 0; return true; }
  const float ratio = ch1 / (ch0 + ch1);
  float v;
  if (ratio < 0.45f)      v = 1.7743f * ch0 + 1.1059f * ch1;
  else if (ratio < 0.64f) v = 4.2785f * ch0 - 1.9548f * ch1;
  else if (ratio < 0.85f) v = 0.5926f * ch0 + 0.1185f * ch1;
  else                    v = 0;
  v /= GAIN * INT_FACTOR;
  *lux = v < 0 ? 0 : v > MAX_LUX ? MAX_LUX : v;
  return true;
}
