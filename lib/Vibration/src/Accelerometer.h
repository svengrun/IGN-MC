// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Accelerometer for vibration logging: CoreS3 only (BMI270 on the main PCB; the Core2's
// MPU6886 sits in the battery base, which is not fitted, so begin() returns false there).
// M5Unified finds the BMI270 (I2C 0x69 or 0x68 on the internal bus) and uploads its
// config in M5.begin(); it doesn't read it afterwards (M5.Imu.update() isn't called).
// This class then sets the accelerometer to 800 samples/s, +-8 g, performance filter,
// and streams it into the BMI270's 2 KB FIFO (headerless, accel only, 6 bytes per
// sample: about 0.4 s), read in bursts from loop(). If loop() is away longer, the FIFO
// is flushed and read() reports the gap. begin() checks the rate roughly (100 ms); the real
// one is counted while reading (SampleRate).
// Tested on the CoreS3 (2026-11-24): ~780 samples/s, axes +Z out of the screen, +Y up, +X right.
// No UI code in here.

#include <stdint.h>
#include "SampleRate.h"

class Accelerometer {
public:
  bool  begin();                          // after M5.begin(); false: not available (why())
  bool  present() const { return _present; }
  // Counted while reading; until rateMeasured() (about 2 s) only the rough value from begin().
  float sampleHz() const { return _rate.measured() ? _rate.hz() : _hz; }
  bool  rateMeasured() const { return _rate.measured(); }
  const char* why() const { return _why; }

  // Up to max samples (g, x/y/z interleaved) from the FIFO. *lost = true if samples were
  // dropped: then nothing is returned, and the next call's samples start after the gap.
  int read(float* xyz, int max, bool* lost);

private:
  bool wr(uint8_t reg, uint8_t v);
  bool flush();
  int  fifoBytes();

  bool    _present = false;
  uint8_t _addr = 0x69;
  float   _hz = 800;
  SampleRate _rate;
  char    _why[48] = "";
};
