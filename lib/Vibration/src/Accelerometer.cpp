// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Accelerometer.h"
#include <M5Unified.h>
#include <esp_timer.h>
#include <stdio.h>

namespace {
constexpr uint32_t FREQ          = 400000;
constexpr uint8_t  CHIP_ID       = 0x00;   // 0x24
constexpr uint8_t  FIFO_LENGTH_0 = 0x24;   // + 0x25 bits 5..0
constexpr uint8_t  FIFO_DATA     = 0x26;
constexpr uint8_t  ACC_CONF      = 0x40;   // bit 7 filter perf, bits 6..4 bwp, bits 3..0 odr
constexpr uint8_t  ACC_RANGE     = 0x41;   // 0x02 = +-8 g
constexpr uint8_t  FIFO_DOWNS    = 0x45;   // bit 7: filtered accel data into the FIFO
constexpr uint8_t  FIFO_CONFIG_0 = 0x48;   // bit 0 stop on full, bit 1 sensor time
constexpr uint8_t  FIFO_CONFIG_1 = 0x49;   // bit 6 accel, bit 4 header
constexpr uint8_t  CMD           = 0x7E;   // 0xB0 = FIFO flush
constexpr uint8_t  ACC_800HZ     = 0xAB;   // performance filter, normal bandwidth, 800 Hz
constexpr int      FIFO_SIZE     = 2048;
constexpr int      FRAME         = 6;      // headerless, accel only: x, y, z, LSB first
constexpr float    LSB_PER_G     = 4096;   // +-8 g
constexpr int      CHUNK         = 192;    // bytes per I2C read, a multiple of FRAME
}  // namespace

bool Accelerometer::wr(uint8_t reg, uint8_t v) { return M5.In_I2C.writeRegister8(_addr, reg, v, FREQ); }

bool Accelerometer::flush() { return wr(CMD, 0xB0); }

int Accelerometer::fifoBytes() {
  uint8_t b[2];
  if (!M5.In_I2C.readRegister(_addr, FIFO_LENGTH_0, b, 2, FREQ)) return -1;
  return b[0] | (b[1] & 0x3F) << 8;
}

bool Accelerometer::begin() {
  _present = false;
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
  snprintf(_why, sizeof(_why), "CoreS3 only");
  return false;
#else
  if (M5.Imu.getType() != m5::imu_t::imu_bmi270) {   // the config upload is M5Unified's
    snprintf(_why, sizeof(_why), "M5Unified found no BMI270 (IMU type %d)", (int)M5.Imu.getType());
    return false;
  }
  _addr = 0;
  for (uint8_t a : {(uint8_t)0x69, (uint8_t)0x68})
    if (M5.In_I2C.readRegister8(a, CHIP_ID, FREQ) == 0x24) { _addr = a; break; }
  if (!_addr) { snprintf(_why, sizeof(_why), "BMI270 not answering at 0x68/0x69"); return false; }
  if (!wr(ACC_CONF, ACC_800HZ) || !wr(ACC_RANGE, 0x02) || !wr(FIFO_DOWNS, 0x80) ||
      !wr(FIFO_CONFIG_0, 0x01) || !wr(FIFO_CONFIG_1, 0x40) || !flush()) {
    snprintf(_why, sizeof(_why), "BMI270 setup write failed");
    return false;
  }
  // Roughly the rate, as a check: 100 ms into an empty FIFO.
  delay(5);
  if (!flush()) { snprintf(_why, sizeof(_why), "BMI270 flush failed"); return false; }
  const uint32_t t0 = millis();
  delay(100);
  const int c = fifoBytes();
  const float s = (millis() - t0) / 1000.0f;
  _hz = c > 0 ? c / FRAME / s : 0;
  if (_hz < 650 || _hz > 950) {
    snprintf(_why, sizeof(_why), "BMI270 FIFO: %d bytes in 100 ms", c);
    return false;
  }
  flush();
  _present = true;
  return true;
#endif
}

int Accelerometer::read(float* xyz, int max, bool* lost) {
  *lost = false;
  if (!_present) return 0;
  const int64_t t = esp_timer_get_time();   // when the FIFO held c bytes
  const int c = fifoBytes();
  if (c < 0) return 0;
  if (c > FIFO_SIZE - FRAME) {             // full: it stopped writing, samples were dropped
    flush();
    _rate.gap();
    *lost = true;
    return 0;
  }
  int frames = c / FRAME;
  if (frames > max) frames = max;
  uint8_t buf[CHUNK];
  int n = 0;
  while (n < frames) {
    const int k = (frames - n) * FRAME > CHUNK ? CHUNK / FRAME : frames - n;
    if (!M5.In_I2C.readRegister(_addr, FIFO_DATA, buf, k * FRAME, FREQ)) {
      flush();
      _rate.gap();
      *lost = true;
      return 0;                            // the frames read so far are before the gap: dropped too
    }
    for (int i = 0; i < k; i++) {
      const uint8_t* p = buf + i * FRAME;
      xyz[3 * (n + i) + 0] = (int16_t)(p[0] | p[1] << 8) / LSB_PER_G;
      xyz[3 * (n + i) + 1] = (int16_t)(p[2] | p[3] << 8) / LSB_PER_G;
      xyz[3 * (n + i) + 2] = (int16_t)(p[4] | p[5] << 8) / LSB_PER_G;
    }
    n += k;
  }
  _rate.add(n, n == c / FRAME, t);
  return n;
}
