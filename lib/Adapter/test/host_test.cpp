// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for StatusOutput:
//   c++ -std=c++17 -Ilib/Adapter/test/stub -Ilib/Adapter/src lib/Adapter/test/host_test.cpp
//       lib/Adapter/src/StatusOutput.cpp -o /tmp/adapter_test && /tmp/adapter_test
#include "AdapterBoard.h"
#include "StatusOutput.h"
#include <Arduino.h>
#include <stdio.h>

AdapterBoard::Rev AdapterBoard::_rev = AdapterBoard::Rev::B;
static int level = -1, failed = 0;
void digitalWrite(int pin, int v) { if (pin == 9) level = v; }

#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); failed++; } } while (0)
using Why = StatusOutput::Why;

static void run(uint32_t t) {              // t: also across the millis() wrap
  level = -1;
  StatusOutput o(9);
  CHECK(!o.startTest(t) && !o.update(t, true, true) && level == -1);   // before the boot check
  o.setReady();
  CHECK(!o.update(t, false, false) && !o.on());
  // the alarm: at once
  CHECK(o.update(t += 10, true, false) && o.why() == Why::Alarm && level == 1);
  CHECK(!o.update(t += 10, true, false));
  CHECK(o.update(t += 10, false, false) && !o.on() && level == 0);
  // settings: only once they last, off at once
  CHECK(!o.update(t += 10, false, true));
  CHECK(!o.update(t += 1990, false, true) && level == 0);
  CHECK(!o.update(t += 5, false, false));                              // gone again: starts over
  CHECK(!o.update(t += 5, false, true));
  CHECK(!o.update(t += 1999, false, true));
  CHECK(o.update(t += 1, false, true) && o.why() == Why::Settings && level == 1);
  // the alarm comes on top and goes: stays on
  CHECK(o.update(t += 10, true, true) && o.why() == Why::Alarm && level == 1);
  CHECK(o.update(t += 10, false, true) && o.why() == Why::Settings && level == 1);
  CHECK(o.update(t += 10, false, false) && level == 0);
  // the test
  CHECK(o.startTest(t) && o.update(t, false, false) && o.why() == Why::Test && level == 1);
  CHECK(!o.update(t += 4000, false, false) && o.testLeftMs(t) >= 1000 && o.testLeftMs(t) <= 1001);
  CHECK(o.startTest(t));                                               // again: starts over
  CHECK(!o.update(t += 4900, false, false) && level == 1);
  CHECK(o.update(t += 101, false, false) && level == 0 && !o.testLeftMs(t));
  // an alarm during a test outlasts it
  CHECK(o.startTest(t) && o.update(t, false, false));
  CHECK(o.update(t += 100, true, false) && o.why() == Why::Alarm);
  CHECK(!o.update(t += 6000, true, false) && level == 1);
  CHECK(o.update(t += 10, false, false) && level == 0);
}

int main() {
  run(1000);
  run(0xFFFFFFFFu - 9000);
  printf(failed ? "%d failed\n" : "StatusOutput: all tests passed\n", failed);
  return failed ? 1 : 0;
}
