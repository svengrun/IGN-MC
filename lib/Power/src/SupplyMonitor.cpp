// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SupplyMonitor.h"
#include <M5Unified.h>
#include <math.h>

namespace {
// AXP2101 die temperature, 14-bit ADC at 0x3C/0x3D: 22 + (7274 - raw) / 20 C. M5Unified's
// getInternalTemperature() divides as integers (1 C steps); this keeps the 0.05 C steps.
float axp2101Temp() {
  uint8_t b[2] = {0, 0};
  if (!M5.Power.Axp2101.readRegister(0x3C, b, 2)) return NAN;
  return 22 + (7274 - ((b[0] & 0x3F) << 8 | b[1])) / 20.0f;
}
// VBUS; NaN if a read failed (M5Unified's getters turn that into 0.00 V, a dip that never was).
float axp2101Vbus() {
  uint8_t st, b[2];
  if (!M5.Power.Axp2101.readRegister(0x00, &st, 1)) return NAN;
  if (!(st & 0x20)) return 0;                       // no VBUS
  if (!M5.Power.Axp2101.readRegister(0x38, b, 2)) return NAN;
  const int mv = (b[0] & 0x3F) << 8 | b[1];
  return mv >= 16375 ? 0 : mv / 1000.0f;            // no valid conversion, as in M5Unified
}

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
// 12-bit ADC value (high 8 bits first), NaN if the read failed.
float axp192Adc(uint8_t reg) {
  uint8_t b[2];
  return M5.Power.Axp192.readRegister(reg, b, 2) ? (float)(b[0] << 4 | (b[1] & 0x0F)) : NAN;
}
float axp192Vbus() { return axp192Adc(0x5A) * 0.0017f; }
float axp192Amps() { return axp192Adc(0x5C) * 0.000375f; }
float axp192Usb()  { return axp192Adc(0x56) * 0.0017f; }
float axp192Temp() { return axp192Adc(0x5E) * 0.1f - 144.7f; }
#endif
}  // namespace

bool SupplyMonitor::begin() {
  switch (M5.Power.getType()) {
#if !defined(CONFIG_IDF_TARGET_ESP32S3)   // M5Unified has no AXP192 object on the ESP32-S3
    case m5::Power_Class::pmic_axp192:  _chip = Chip::Axp192;  break;
#endif
    case m5::Power_Class::pmic_axp2101:
      _chip = Chip::Axp2101;
      // M5Unified turns on the ADC for the voltages only (reg 0x30 = 0x0F); without bit 4
      // the die temperature reads 0, which its formula shows as 385 C (CoreS3, 2026-11-24).
      M5.Power.Axp2101.bitOn(0x30, 0x10);
      break;
    default:                                    _chip = Chip::None;    break;
  }
  return present();
}

const char* SupplyMonitor::chipName() const {
  return _chip == Chip::Axp192 ? "AXP192" : _chip == Chip::Axp2101 ? "AXP2101" : "none";
}

void SupplyMonitor::update() {
  float v = 0, a = -1;
  switch (_chip) {
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
    case Chip::Axp192:
      v = axp192Vbus();
      a = axp192Amps();
      break;
#endif
    case Chip::Axp2101:
      v = axp2101Vbus();             // no current reading on this chip
      break;
    default:
      return;
  }
  if (isnan(v)) return;
  _live.valid = true;
  _live.v = v;
  _live.amps = (a >= 0 && !isnan(a)) ? a : -1;
  if (_reads++ % 4 == 0) {           // temperature and USB-C once a second
    switch (_chip) {
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
      case Chip::Axp192:
        if (const float u = axp192Usb(); !isnan(u)) _live.usb = u;
        if (const float t = axp192Temp(); !isnan(t)) _live.tempC = t;
        break;
#endif
      case Chip::Axp2101:
        if (const float t = axp2101Temp(); !isnan(t)) _live.tempC = t;   // NaN breaks the JSON
        break;
      default:
        break;
    }
  }
  if (_n == 0 || v < _min) _min = v;
  if (_n == 0 || v > _max) _max = v;
  _sum += v;
  _ampSum += (a >= 0 && !isnan(a)) ? a : 0;
  _n++;
}

bool SupplyMonitor::take(Stats* s) {
  if (_n == 0) return false;
  s->n = _n;
  s->v = _sum / _n;
  s->vMin = _min;
  s->vMax = _max;
  s->amps = -1;
  s->usb = -1;
  switch (_chip) {
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
    case Chip::Axp192:
      s->amps = _ampSum / _n;
      s->usb = _live.usb;                   // at most 1 s old
      s->tempC = _live.tempC;
      break;
#endif
    case Chip::Axp2101:
      if (const float t = axp2101Temp(); !isnan(t)) s->tempC = t; else s->tempC = _live.tempC;
      break;
    default:
      break;
  }
  _prevMin = _min;
  _n = 0;
  _sum = _ampSum = 0;
  return true;
}

SupplyMonitor::Live SupplyMonitor::live() const {
  Live l = _live;
  l.vMin = _n ? _min : l.v;
  if (_prevMin >= 0 && _prevMin < l.vMin) l.vMin = _prevMin;
  return l;
}
