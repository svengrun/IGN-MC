// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DimmerInput.h"
#include <Arduino.h>

namespace {
constexpr int   SAMPLES = 8;
constexpr float DIVIDER = 115.0f / 15.0f;   // nominal 100k over 15k
constexpr float TAU_MS  = 250.0f;           // smoothing time constant
#if defined(CONFIG_IDF_TARGET_ESP32S3)
constexpr float MIN_PIN_VOLTS = 0.02f;      // below this: 0 V (ADC offset)
#else
constexpr float MIN_PIN_VOLTS = 0.16f;      // the Core2's ADC never reads under ~142 mV: an open or dead lighting bus
#endif                                      // read 1.1 V (measured), above the lowest off point; so 0 V under 1.2 V
}  // namespace

void DimmerInput::begin() {
  pinMode(_pin, INPUT);                       // no pulls (Core2 G36 has none anyway)
  analogSetPinAttenuation(_pin, ADC_11db);
  _started = true;
  update(millis());
}

void DimmerInput::update(uint32_t now) {
  if (!_started || (!_first && now - _readAt < READ_MS)) return;
  const uint32_t dt = _first ? 0 : now - _readAt;
  _readAt = now;
  uint32_t mv = 0;
  for (int i = 0; i < SAMPLES; i++) mv += analogReadMilliVolts(_pin);
  const float v = toVolts(mv / (float)SAMPLES);
  _raw = v;
  if (_first) { _volts = v; _first = false; return; }
  float a = dt / TAU_MS;
  if (a > 1.0f) a = 1.0f;
  _volts += (v - _volts) * a;
}

void DimmerInput::clear(uint32_t now) {
  _volts = _raw = 0.0f;
  _first = false;
  _readAt = now;
}

float DimmerInput::toVolts(float pinMv) {
  const float pin = pinMv / 1000.0f;
  return pin < MIN_PIN_VOLTS ? 0.0f : pin * DIVIDER;
}

float DimmerInput::pinMilliVolts(int samples) const {
  uint32_t mv = 0;
  for (int i = 0; i < samples; i++) mv += analogReadMilliVolts(_pin);
  return mv / (float)samples;
}
