// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BusVoltage.h"
#include <Arduino.h>

namespace {
constexpr int   SAMPLES       = 8;
#if defined(CONFIG_IDF_TARGET_ESP32S3)
// Nominal: 100k over 15k = 115 / 15, plus ~0.4 V for the diode.
// CoreS3: fitted to a meter at 11.0 / 12.5 / 14.0 V (one unit, within 4 mV);
// the nominal values below read 0.13..0.21 V high there.
constexpr float DIVIDER       = 7.4875f;
constexpr float DIODE_VOLTS   = 0.513f;
// Rev B (SS36 diode): fitted on one board, without USB as in the aircraft: 10.984 / 12.486 /
// 13.981 V on DA-15 pin 5 against a meter, within 8 mV. Only the offset differs from rev A (divider unchanged).
constexpr float DIVIDER_B     = DIVIDER;
constexpr float DIODE_VOLTS_B = 0.667f;
constexpr bool  REVB_FITTED   = true;
#else
// Core2: fitted to a meter at 11.0 / 12.5 / 14.0 V (one unit, within 5 mV); the
// nominal 115 / 15 + 0.4 V read 0.42 V high there at every voltage.
constexpr float DIVIDER       = 7.6301f;
constexpr float DIODE_VOLTS   = 0.034f;
// Rev B (SS36 diode): fitted on one board, without USB: 10.984 / 12.484 / 13.984 V on DA-15 pin 5,
// within 22 mV. Only the offset differs from rev A (divider unchanged).
constexpr float DIVIDER_B     = DIVIDER;
constexpr float DIODE_VOLTS_B = 0.228f;
constexpr bool  REVB_FITTED   = true;
#endif
constexpr float MIN_BUS_VOLTS = 3.0f;             // below this: no input (the Core2's ADC never reads
                                                  // under ~142 mV, which would show as 1.1 V)
}  // namespace

void BusVoltage::begin() {
  pinMode(_pin, INPUT);                           // no pull-up (Core2 G35, CoreS3 G10)
  analogSetPinAttenuation(_pin, ADC_11db);        // up to ~3.1 V at the pin, ~24 V bus
  update();
}

void BusVoltage::update() {
  uint32_t mv = 0;
  for (int i = 0; i < SAMPLES; i++) mv += analogReadMilliVolts(_pin);
  _volts = toVolts(mv / (float)SAMPLES);
  if (_volts > ON_VOLTS)  _present = true;
  if (_volts < OFF_VOLTS) _present = false;
}

bool BusVoltage::revBFitted() { return REVB_FITTED; }

float BusVoltage::toVolts(float pinMv) const {
  const float pin = pinMv / 1000.0f;
  const float bus = _revB ? pin * DIVIDER_B + DIODE_VOLTS_B : pin * DIVIDER + DIODE_VOLTS;
  return bus < MIN_BUS_VOLTS ? 0.0f : bus;
}

float BusVoltage::pinMilliVolts(int samples) const {
  uint32_t mv = 0;
  for (int i = 0; i < samples; i++) mv += analogReadMilliVolts(_pin);
  return mv / (float)samples;
}
