// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SupplyMonitor.h"
#include <M5Unified.h>
#include <math.h>

bool SupplyMonitor::begin() {
  switch (M5.Power.getType()) {
#if !defined(CONFIG_IDF_TARGET_ESP32S3)   // M5Unified has no AXP192 object on the ESP32-S3
    case m5::Power_Class::pmic_axp192:  _chip = Chip::Axp192;  break;
#endif
    case m5::Power_Class::pmic_axp2101: _chip = Chip::Axp2101; break;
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
      v = M5.Power.Axp192.getVBUSVoltage();
      a = M5.Power.Axp192.getVBUSCurrent() / 1000.0f;   // mA -> A
      break;
#endif
    case Chip::Axp2101:
      v = M5.Power.Axp2101.getVBUSVoltage();             // no current reading on this chip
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
        _live.usb = M5.Power.Axp192.getACINVoltage();
        _live.tempC = M5.Power.Axp192.getInternalTemperature();
        break;
#endif
      case Chip::Axp2101:
        _live.tempC = M5.Power.Axp2101.getInternalTemperature();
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
      s->usb = M5.Power.Axp192.getACINVoltage();
      s->tempC = M5.Power.Axp192.getInternalTemperature();
      break;
#endif
    case Chip::Axp2101:
      s->tempC = M5.Power.Axp2101.getInternalTemperature();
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
