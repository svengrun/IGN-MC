// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AdapterBoard.h"
#include <Arduino.h>

AdapterBoard::Rev AdapterBoard::_rev = AdapterBoard::Rev::A;
bool AdapterBoard::_up = true;
bool AdapterBoard::_down = false;
bool AdapterBoard::_noisy = false;

// Level after the pull has settled: 1 high, 0 low, -1 if three reads disagree.
static int readSettled(int pin, bool pullUp) {
  pinMode(pin, pullUp ? INPUT_PULLUP : INPUT_PULLDOWN);
  delay(2);   // pin + track capacitance against ~45k: microseconds; 2 ms is plenty
  int high = 0;
  for (int i = 0; i < 3; ++i) {
    high += digitalRead(pin) == HIGH;
    delayMicroseconds(200);
  }
  return high == 3 ? 1 : high == 0 ? 0 : -1;
}

void AdapterBoard::detect(int pin) {
  const int up = readSettled(pin, true);
  const int down = readSettled(pin, false);
  _up = up != 0;
  _down = down != 0;
  _noisy = up < 0 || down < 0;
  _rev = (up < 0 || down < 0) ? Rev::Unclear : classify(up == 1, down == 1);
#ifdef IGN_MC_TEST_REVB
  _rev = Rev::B;   // bench test of rev B features on a rev A unit (build flag only, never released)
#endif
  if (_rev == Rev::B) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);   // discrete alert output off until a feature drives it
  } else {
    pinMode(pin, INPUT);      // rev A: nothing on the pin, leave it floating
  }
}
