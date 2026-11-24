// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The power chip's own readings, for the log: its 5 V input (VBUS: the adapter PCBA's
// M-Bus 5 V), the current drawn from it (AXP192 only), USB-C (AXP192 ACIN; the AXP2101
// takes USB on VBUS too) and the chip temperature. update() takes one reading (call it
// every 250 ms); take() returns the average / min / max since the last take() (the PW:
// log line, every 10 s); live() the latest readings for the web page. Readings 250 ms
// apart can miss a shorter dip. No UI code in here.

#include <stdint.h>

class SupplyMonitor {
public:
  struct Stats {
    int   n = 0;                      // readings
    float v = 0, vMin = 0, vMax = 0;  // VBUS, volts
    float amps = -1;                  // VBUS current average, < 0 = not measured
    float usb = -1;                   // ACIN volts (latest), < 0 = not measured
    float tempC = 0;                  // chip temperature (latest)
  };

  struct Live {
    bool  valid = false;
    float v = 0;                      // VBUS, latest
    float vMin = 0;                   // lowest VBUS in this and the previous take() window
    float amps = -1, usb = -1;        // < 0 = not measured (AXP2101)
    float tempC = 0;                  // updated once a second
  };

  bool begin();                       // after M5.begin(); false: no supported power chip
  bool present() const { return _chip != Chip::None; }
  const char* chipName() const;
  void update();
  bool take(Stats* s);                // false if there were no readings
  Live live() const;

private:
  enum class Chip { None, Axp192, Axp2101 };
  Chip  _chip = Chip::None;
  int   _n = 0;
  float _sum = 0, _min = 0, _max = 0, _ampSum = 0;
  float _prevMin = -1;                // previous window's min, < 0 = none yet
  uint32_t _reads = 0;
  Live  _live;
};
