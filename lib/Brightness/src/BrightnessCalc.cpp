// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessCalc.h"
#include <math.h>
#include <stdlib.h>

namespace {
constexpr float LOG_SUN = 4.204f;   // log10(16000 lux) -> MAX_PCT; log10(1 lux) = 0 -> MIN_PCT

int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
float logOf(float lux) { return log10f(lux < 1 ? 1 : lux); }
}  // namespace

int BrightnessCalc::percentForLog(float logLux, int offset) {
  const int pct = MIN_PCT + (int)lroundf(logLux / LOG_SUN * (MAX_PCT - MIN_PCT)) + offset;
  return clampInt(pct, MIN_PCT, MAX_PCT);
}

int BrightnessCalc::percentFor(float lux, int offset) { return percentForLog(logOf(lux), offset); }

int BrightnessCalc::target() const { return percentForLog(_logLux, _offset); }

void BrightnessCalc::restart() {
  _haveLight = false;
  _lux = -1;
}

void BrightnessCalc::setOffset(int points) { _offset = clampInt(points, MIN_OFFSET, MAX_OFFSET); }

void BrightnessCalc::setHoldEnabled(bool on) {
  if (on == _holdOn) return;
  _holdOn = on;
  _near = false;
  _holding = false;
  _holdForever = false;
  _haveProx = false;
}

int BrightnessCalc::light(uint32_t now, float lux, int shown) {
  const float dt = _haveLight ? (now - _lastLight) / 1000.0f : 0;
  _lastLight = now;
  if (held()) return -1;                 // a hand near: this reading is probably its shadow
  const float l = logOf(lux);
  if (!_haveLight) { _logLux = l; _haveLight = true; }
  else             _logLux += (l - _logLux) * (1.0f - expf(-dt / TAU_S));
  _lux = powf(10.0f, _logLux);
  const int pct = target();
  if (abs(pct - shown) >= HYST_PCT || pct == MIN_PCT || pct == MAX_PCT) return pct;
  return -1;
}

void BrightnessCalc::proximity(uint32_t now, uint16_t counts) {
  if (!_holdOn) return;
  const float dt = _haveProx ? (now - _lastProx) / 1000.0f : 0;
  _lastProx = now;
  _haveProx = true;
  const float c = counts;
  if (_proxBase < 0 || c < _proxBase) _proxBase = c;
  const float above = c - _proxBase;
  if (!_near && above > NEAR_COUNTS) { _near = true; _nearSince = now; }
  else if (_near && above < FAR_COUNTS) _near = false;
  else if (_near && now - _nearSince > NEAR_MAX_MS) { _proxBase = c; _near = false; }
  if (!_near && dt < 1) _proxBase += (c - _proxBase) * dt / BASE_RISE_S;   // never while near

  if (_near) { _holding = true; _holdForever = true; }
  else if (_holdForever) { _holdForever = false; _heldUntil = now + HOLD_AFTER_MS; }
  else if (_holding && (int32_t)(now - _heldUntil) >= 0) _holding = false;
}
