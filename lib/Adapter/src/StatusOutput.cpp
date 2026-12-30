// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StatusOutput.h"
#include "AdapterBoard.h"
#include <Arduino.h>

bool StatusOutput::available() const { return AdapterBoard::revB(); }

bool StatusOutput::startTest(uint32_t nowMs) {
  if (!available() || !_ready) return false;
  _testUntil = (nowMs + TEST_MS) | 1;   // never 0 (= no test)
  return true;
}

uint32_t StatusOutput::testLeftMs(uint32_t nowMs) const {
  if (!_testUntil) return 0;
  const int32_t left = (int32_t)(_testUntil - nowMs);
  return left > 0 ? (uint32_t)left : 0;
}

bool StatusOutput::update(uint32_t nowMs, bool alarm, bool settings) {
  if (!available() || !_ready) return false;
  if (_testUntil && !testLeftMs(nowMs)) _testUntil = 0;
  if (settings && !_settings) _since = nowMs;
  _settings = settings;
  const bool lasting = settings && (_why == Why::Settings || nowMs - _since >= SETTINGS_MS);
  const Why why = alarm ? Why::Alarm : lasting ? Why::Settings : _testUntil ? Why::Test : Why::Off;
  if (why == _why) return false;
  _why = why;
  digitalWrite(_pin, on() ? HIGH : LOW);
  return true;
}
