// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessControl.h"
#include <math.h>

namespace {
constexpr uint32_t READ_MS   = 500;      // the sensor's repeat rate
constexpr float    TAU_S     = 3.0f;     // smoothing time constant
constexpr float    LOG_DARK  = 0.0f;     // log10(1 lux)     -> MIN_PCT
constexpr float    LOG_SUN   = 4.204f;   // log10(16000 lux) -> MAX_PCT
constexpr int      HYST_PCT  = 2;        // auto changes smaller than this are left out
constexpr uint32_t PROX_MS   = 50;       // the sensor's proximity repeat rate
constexpr float    NEAR_COUNTS = 120;    // above the baseline: something near
constexpr float    FAR_COUNTS  = 70;     // back below this: gone (hysteresis)
constexpr uint32_t HOLD_AFTER_MS = 2000; // keep holding this long after it's gone
constexpr float    BASE_RISE_S = 60;     // the baseline follows a higher reading this slowly
constexpr uint32_t NEAR_MAX_MS = 30000;  // "near" longer than this is part of the mounting:
                                         // it becomes the baseline, auto brightness goes on
}  // namespace

BrightnessControl::BrightnessControl(const char* nvsNamespace) : _ns(nvsNamespace) {}

void BrightnessControl::begin() {
  _started = _prefs.begin(_ns, false);
  int saved = _started ? (int)_prefs.getUChar("pct", MAX_PCT) : MAX_PCT;
  _manual = constrain(saved, MIN_PCT, MAX_PCT);
  _offset = _started ? constrain((int)_prefs.getChar("off", 0), MIN_OFFSET, MAX_OFFSET) : 0;
  if (_sensor) _sensor->begin();
  _auto = hasSensor() && _started && _prefs.getUChar("auto", 0);
  _holdOn = !_started || _prefs.getUChar("hold", 1);
  if (_auto) {
    float lux;
    if (_sensor->read(&lux)) {           // first reading may still be 0: smoothing catches up
      _lux = lux;
      _logLux = log10f(lux < 1 ? 1 : lux);
    }
    _lastRead = millis();
  }
  apply(_auto ? autoPercent() : _manual);
}

int BrightnessControl::autoPercent() const {
  const float f = (_logLux - LOG_DARK) / (LOG_SUN - LOG_DARK);
  const int pct = MIN_PCT + (int)lroundf(f * (MAX_PCT - MIN_PCT)) + _offset;
  return constrain(pct, MIN_PCT, MAX_PCT);
}

void BrightnessControl::updateProximity() {
  if (!_holdOn || millis() - _lastProx < PROX_MS) return;
  const float dt = (millis() - _lastProx) / 1000.0f;
  _lastProx = millis();
  uint16_t c;
  if (!_sensor->readProximity(&c)) return;
  if (_proxBase < 0 || c < _proxBase) _proxBase = c;
  const float above = c - _proxBase;
  if (!_near && above > NEAR_COUNTS) { _near = true; _nearSince = millis(); }
  else if (_near && above < FAR_COUNTS) _near = false;
  else if (_near && millis() - _nearSince > NEAR_MAX_MS) { _proxBase = c; _near = false; }
  if (!_near && dt < 1) _proxBase += above * dt / BASE_RISE_S;   // never while something is near
  if (_near) _heldUntil = UINT32_MAX;
  else if (_heldUntil == UINT32_MAX) _heldUntil = millis() + HOLD_AFTER_MS;
  else if (_heldUntil && (int32_t)(millis() - _heldUntil) >= 0) _heldUntil = 0;
}

void BrightnessControl::update() {
  if (!_auto) return;
  updateProximity();
  if (millis() - _lastRead < READ_MS) return;
  const float dt = (millis() - _lastRead) / 1000.0f;
  _lastRead = millis();
  float lux;
  if (!_sensor->read(&lux)) return;
  if (_holdOn && _heldUntil) return;    // a hand near: this reading is probably its shadow
  const float l = log10f(lux < 1 ? 1 : lux);
  if (_lux < 0) _logLux = l;
  else          _logLux += (l - _logLux) * (1.0f - expf(-dt / TAU_S));
  _lux = powf(10.0f, _logLux);
  const int pct = autoPercent();
  if (abs(pct - _pct) >= HYST_PCT || pct == MIN_PCT || pct == MAX_PCT) apply(pct);
}

void BrightnessControl::setAuto(bool on) {
  if (on && !hasSensor()) return;
  if (on == _auto) return;
  _auto = on;
  if (_started) _prefs.putUChar("auto", on ? 1 : 0);
  if (on) {
    _lux = -1;                           // start smoothing from the next reading
    _lastRead = millis() - READ_MS;
    update();
  } else {
    apply(_manual);
  }
}

void BrightnessControl::setHandHold(bool on) {
  if (on == _holdOn) return;
  _holdOn = on;
  _heldUntil = 0;
  _near = false;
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
  points = constrain(points, MIN_OFFSET, MAX_OFFSET);
  if (points == _offset) return false;
  _offset = points;
  if (_auto) apply(autoPercent());
  return true;
}

void BrightnessControl::save() {
  if (!_started) return;
  _prefs.putUChar("pct", (uint8_t)_manual);
  _prefs.putChar("off", (int8_t)_offset);
}

void BrightnessControl::apply(int pct) {
  _pct = pct;
  M5.Display.setBrightness((uint8_t)(_pct * 255 / 100));
}
