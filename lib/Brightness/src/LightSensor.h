// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Ambient light sensor LTR-553ALS (CoreS3, bezel below the screen, slightly right of center; I2C 0x23 on the internal
// bus). The Core2 has none, and on a sensor fault begin() returns false too.
// Light: 100 ms integration, a new reading every 500 ms; the gain follows the light (96x in
// the dark, about 0.03 lux per count, down to 1x in sun), one step per reading, and each
// reading is scaled by the gain it was taken with (status register). Lux from channel 0
// (visible + IR) alone, lux = 2.9 x c^0.80 with c = its counts at 4x: fitted on the CoreS3
// to a light meter, LED light, 2.2 / 120 / 640 / 900 lux, each within 3 screen points
// (2026-11-24). The datasheet's two-channel formula read 0.4 lux for 2.2 behind the dark
// front window, which passes infrared better than visible light. No daylight point yet.
// Proximity: the same chip's IR LED and receiver, a reading every 50 ms, 0..2047
// counts (more = something closer; a hand within a few cm). No UI code in here.

#include <stdint.h>
#include "LightGain.h"

class LightSensor {
public:
  bool  begin();                     // after M5.begin(); false if no sensor answers
  bool  present() const { return _present; }
  bool  read(float* lux);            // latest reading; false on an I2C error or one to leave out (LightGain)
  bool  newLight();                  // a light reading not read yet (status bit 2)
  // Latest reading; false on an I2C error. overloaded: the sensor couldn't measure (strong
  // light; the datasheet promises proximity only up to 50,000 lux of sun), counts mean nothing.
  bool  readProximity(uint16_t* counts, bool* overloaded);
  // For the log: the last reading as it came, and the invalid ones since power-on.
  struct Raw { uint16_t ch0, ch1; uint8_t status; };
  const Raw& raw() const { return _raw; }
  uint32_t invalidCount() const { return _invalid; }

private:
  bool    _present = false;
  uint8_t _gainIdx = LightGain::START;   // the gain set now
  LightGain _gain;
  Raw     _raw = {0, 0, 0};
  uint32_t _invalid = 0;
};
