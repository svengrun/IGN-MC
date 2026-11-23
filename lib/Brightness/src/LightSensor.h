// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Ambient light sensor LTR-553ALS (CoreS3, front, top edge; I2C 0x23 on the internal
// bus). The CoreS3 SE and the Core2 don't have one: begin() then returns false.
// Light: gain 4x (about 0.25..16k lux), 100 ms integration, a new reading every 500 ms.
// Lux from the datasheet's two-channel formula.
// Proximity: the same chip's IR LED and receiver, a reading every 50 ms, 0..2047
// counts (more = something closer; a hand within a few cm). No UI code in here.

#include <stdint.h>

class LightSensor {
public:
  bool  begin();                     // after M5.begin(); false if no sensor answers
  bool  present() const { return _present; }
  bool  read(float* lux);            // latest reading; false on an I2C error
  bool  readProximity(uint16_t* counts);   // latest reading; false on an I2C error
  static constexpr float MAX_LUX = 16000.0f;   // saturated (bright sun) reads as this

private:
  bool _present = false;
};
