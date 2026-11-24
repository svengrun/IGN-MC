// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessControl.h"

namespace {
constexpr uint32_t READ_MS = 500;   // the sensor's light repeat rate
constexpr uint32_t PROX_MS = 50;    // the sensor's proximity repeat rate
constexpr uint32_t FIRST_READ_MS = 250;   // at begin(): wait this long for the first light reading
}  // namespace

BrightnessControl::BrightnessControl(const char* nvsNamespace) : _ns(nvsNamespace) {}

void BrightnessControl::begin() {
  _started = _prefs.begin(_ns, false);
  int saved = _started ? (int)_prefs.getUChar("pct", MAX_PCT) : MAX_PCT;
  _manual = constrain(saved, MIN_PCT, MAX_PCT);
  _calc.setOffset(_started ? (int)_prefs.getChar("off", 0) : 0);
  _calc.setHoldEnabled(!_started || _prefs.getUChar("hold", 1));
  if (_sensor) _sensor->begin();
  _auto = hasSensor() && _started && _prefs.getUChar("auto", 0);
  // Auto: start from the sensor's first real reading. Right after begin() its data registers
  // still hold 0 (first integration takes ~110 ms), which would start the screen at 5 % and
  // let the smoothing climb from there. Without a reading in time, the manual level until
  // update() takes one (the first reading is taken as it is, not smoothed).
  bool got = false;
  if (_auto) {
    for (const uint32_t t0 = millis(); millis() - t0 < FIRST_READ_MS; delay(10)) {
      float lux;
      if (_sensor->newLight()) {
        if (_sensor->read(&lux)) { _calc.light(millis(), lux, _pct); got = true; }
        break;
      }
    }
    _lastRead = millis();
  }
  apply(got ? _calc.target() : _manual);
}

void BrightnessControl::update() {
  if (!_auto) return;
  const uint32_t now = millis();
  if (_calc.holdEnabled() && now - _lastProx >= PROX_MS) {
    _lastProx = now;
    uint16_t c;
    if (_sensor->readProximity(&c)) _calc.proximity(now, c);
  }
  if (now - _lastRead < READ_MS) return;
  _lastRead = now;
  float lux;
  if (!_sensor->read(&lux)) return;
  const int pct = _calc.light(now, lux, _pct);
  if (pct >= 0) apply(pct);
}

void BrightnessControl::setAuto(bool on) {
  if (on && !hasSensor()) return;
  if (on == _auto) return;
  _auto = on;
  if (_started) _prefs.putUChar("auto", on ? 1 : 0);
  if (on) {
    _calc.restart();                     // start smoothing from the next reading
    _lastRead = millis() - READ_MS;
    update();
  } else {
    apply(_manual);
  }
}

void BrightnessControl::setHandHold(bool on) {
  if (on == _calc.holdEnabled()) return;
  _calc.setHoldEnabled(on);
  if (_started) _prefs.putUChar("hold", on ? 1 : 0);
}

bool BrightnessControl::set(int pct) {
  pct = constrain(pct, MIN_PCT, MAX_PCT);
  if (pct == _manual) return false;
  _manual = pct;
  if (!_auto) apply(pct);
  return true;
}

bool BrightnessControl::setOffset(int points) {
  const int before = _calc.offset();
  _calc.setOffset(points);
  if (_calc.offset() == before) return false;
  if (_auto) apply(_calc.target());
  return true;
}

void BrightnessControl::save() {
  if (!_started) return;
  _prefs.putUChar("pct", (uint8_t)_manual);
  _prefs.putChar("off", (int8_t)_calc.offset());
}

void BrightnessControl::apply(int pct) {
  _pct = pct;
  M5.Display.setBrightness((uint8_t)(_pct * 255 / 100));
}
