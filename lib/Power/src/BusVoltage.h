// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Aircraft bus voltage, read on the adapter PCBA's sense input (Core2 G35, CoreS3 G10:
// the same M-Bus pin).
// The bus goes through a ~0.4 V protection diode and a 100k / 15k divider:
// nominally V_bus = V_pin * 115 / 15 + 0.4 V; both boards use constants fitted to a meter. 0 V = no aircraft power. No UI code in here.

#include <stdint.h>

class BusVoltage {
public:
  static constexpr float ON_VOLTS  = 8.0f;   // present above this
  static constexpr float OFF_VOLTS = 7.0f;   // gone below this (hysteresis)

  explicit BusVoltage(int pin) : _pin(pin) {}

  void  begin();                     // ADC pin setup
  void  update();                    // take a reading (8 samples averaged)
  float volts() const { return _volts; }
  float pinMilliVolts(int samples) const;   // averaged pin reading, for calibration (blocks ~samples x 30 us)
  static float toVolts(float pinMv);
  bool  present() const { return _present; }

private:
  int   _pin;
  float _volts = 0.0f;
  bool  _present = false;
};
