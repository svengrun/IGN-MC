// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BusVoltage.h"
#include <Arduino.h>

namespace {
constexpr int   SAMPLES       = 8;
constexpr float DIVIDER       = 115.0f / 15.0f;   // 100k over 15k
constexpr float DIODE_VOLTS   = 0.4f;
constexpr float MIN_PIN_VOLTS = 0.05f;            // below this: no input, don't add the diode drop
}  // namespace

void BusVoltage::begin() {
  pinMode(_pin, INPUT);                           // no pull-up (Core2 G35, CoreS3 G10)
  analogSetPinAttenuation(_pin, ADC_11db);        // up to ~3.1 V at the pin, ~24 V bus
  update();
}

void BusVoltage::update() {
  uint32_t mv = 0;
  for (int i = 0; i < SAMPLES; i++) mv += analogReadMilliVolts(_pin);
  float pin = mv / (SAMPLES * 1000.0f);
  _volts = pin < MIN_PIN_VOLTS ? 0.0f : pin * DIVIDER + DIODE_VOLTS;
  if (_volts > ON_VOLTS)  _present = true;
  if (_volts < OFF_VOLTS) _present = false;
}
