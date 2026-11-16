// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessControl.h"

BrightnessControl::BrightnessControl(const char* nvsNamespace) : _ns(nvsNamespace) {}

void BrightnessControl::begin() {
  _started = _prefs.begin(_ns, false);
  int saved = _started ? (int)_prefs.getUChar("pct", MAX_PCT) : MAX_PCT;
  _pct = constrain(saved, MIN_PCT, MAX_PCT);
  apply();
}

bool BrightnessControl::set(int pct) {
  pct = constrain(pct, MIN_PCT, MAX_PCT);
  if (pct == _pct) return false;
  _pct = pct;
  apply();
  return true;
}

void BrightnessControl::save() {
  if (_started) _prefs.putUChar("pct", (uint8_t)_pct);
}

void BrightnessControl::apply() {
  M5.Display.setBrightness((uint8_t)(_pct * 255 / 100));
}
