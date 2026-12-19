// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EngineLock.h"
#include <Arduino.h>

bool EngineLock::streamTurning() const {
  if (!_stream) return false;
  for (int i = 0; i < 2; i++) {
    uint32_t ms = 0;
    float rpm = 0;
    _stream(i, ms, rpm);
    if (ms != 0 && millis() - ms <= FRESH_MS && rpm > _rpm) return true;
  }
  return false;
}

bool EngineLock::streamSilent() const {
  if (!_stream) return true;
  for (int i = 0; i < 2; i++) {
    uint32_t ms = 0;
    float rpm = 0;
    _stream(i, ms, rpm);
    if (ms != 0 && millis() - ms <= FRESH_MS) return false;
  }
  return true;
}
