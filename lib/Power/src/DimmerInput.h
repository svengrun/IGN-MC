// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Rev B dimmer input (DA-15 pin 2, the aircraft's panel lighting bus, 0..~14 V DC): 100k / 15k
// divider, then a BSS138 that passes it only while the adapter's 5 V is up, to the ADC (Core2 G36,
// CoreS3 G8; M-Bus 4). V = V_pin x 115 / 15, nominal constants (no diode). Measured at 7 and
// 14 V: CoreS3 within 0.1 V, Core2 up to 0.2 V high. Only begun on rev B: on rev A the pin is open (Core2) or the DIN base's Grove port (CoreS3).
// Without the adapter's 5 V (unit on USB only) the ADC pin floats and read 2.9 V: clear()
// keeps the reading at 0 V then. Smoothed (0.25 s), so a knob turn shows within about half a second. No UI code in here.

#include <stdint.h>

class DimmerInput {
public:
  explicit DimmerInput(int pin) : _pin(pin) {}
  void  begin();
  void  update(uint32_t nowMs);      // call often; reads every READ_MS
  void  clear(uint32_t nowMs);       // no aircraft power: 0 V, and readings start from there again
  bool  started() const { return _started; }
  float volts() const { return _volts; }
  float rawVolts() const { return _raw; }   // the last reading, not smoothed
  float pinMilliVolts(int samples) const;   // for calibration (USB `dim`)
  static float toVolts(float pinMv);
  static constexpr uint32_t READ_MS = 50;

private:
  int      _pin;
  bool     _started = false;
  bool     _first = true;
  float    _volts = 0.0f;
  float    _raw = 0.0f;
  uint32_t _readAt = 0;
};
