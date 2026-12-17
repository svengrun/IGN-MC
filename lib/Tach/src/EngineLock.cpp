// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EngineLock.h"
#include <Arduino.h>

bool EngineLock::streamFresh(float& maxRpm, uint32_t maxAgeMs) const {
  maxRpm = 0;
  if (!_stream) return false;
  bool any = false;
  const uint32_t now = millis();
  for (int i = 0; i < 2; i++) {
    uint32_t ms = 0;
    float rpm = 0;
    _stream(i, ms, rpm);
    if (ms == 0 || now - ms > maxAgeMs) continue;
    any = true;
    if (rpm > maxRpm) maxRpm = rpm;
  }
  return any;
}

void EngineLock::update() {
  if (turning()) {                       // whatever said stopped before no longer counts
    _stopped = false;
    _override = false;
    return;
  }
  if (_override || streamStopped()) _stopped = true;
}

void EngineLock::override() {
  if (turning()) return;                 // never against a reading
  _override = true;
  _stopped = true;
}
