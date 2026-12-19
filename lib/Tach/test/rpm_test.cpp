// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for EngineRpm:
//   c++ -std=c++17 -Ilib/Tach/src -Ilib/Settings/src lib/Tach/test/rpm_test.cpp \
//     lib/Tach/src/EngineRpm.cpp -o /tmp/rpm_test && /tmp/rpm_test
#include <cstdio>
#include <cstdlib>
#include "EngineRpm.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

int main() {
  using Src = DisplaySettings::RpmSrc;
  DisplaySettings::Values v;
  bool sure;
  constexpr uint32_t T = 100000;

  EngineRpm e;                                        // tach pulses: the stream doesn't matter
  e.update({1800, 900, T}, {1790, 900, T}, v, T);
  CHECK(e.useTach() && e.rpm(0) == 1800 && e.rpm(1) == 1790 && e.crank(&sure) == 1795 && sure);
  e.update({0, 0, 0}, {0, 0, 0}, v, T);
  CHECK(e.rpm(0) == 0 && e.known(0) && e.crank(&sure) == 0);

  v.rpmSrc = Src::Stream;                             // no tach wires
  e.update({0, 1500, T}, {0, 1510, T - 3000}, v, T);
  CHECK(!e.useTach() && e.rpm(0) == 1500 && e.known(0) && e.rpm(1) == 0 && !e.known(1));
  CHECK(e.crank(&sure) == 1500 && sure);
  e.update({0, 0, 0}, {0, 0, 0}, v, T);
  CHECK(!e.known(0) && !e.known(1));

  v.rpmSrc = Src::Hybrid;                             // switchover 1400, back below 1250
  const struct { int stream; bool tach; } step[] = {{1000, false}, {1399, false}, {1400, true}, {1300, true},
                                                    {1250, true}, {1249, false}, {1300, false}, {1400, true}};
  EngineRpm h;
  for (auto& s : step) {
    h.update({700, (float)s.stream, T}, {1500, (float)s.stream - 20, T}, v, T);
    CHECK(h.useTach() == s.tach && h.rpm(0) == (s.tach ? 700 : s.stream));
  }
  h.update({1300, 1300, T}, {1300, 1300, T}, v, T + 3000);   // stream gone: tach, and not remembered
  CHECK(h.useTach() && h.known(0));
  h.update({1300, 1300, T}, {1300, 1300, T}, v, T);
  CHECK(!h.useTach());

  v.rpmSrc = Src::Tach;                               // a tach losing pulses isn't averaged in
  e.update({2400, 2410, T}, {1200, 2390, T}, v, T);
  CHECK(e.crank(&sure) == 2400 && sure);
  e.update({2400, 0, 0}, {1200, 0, 0}, v, T);
  CHECK(e.crank(&sure) == 2400 && !sure);
  e.update({2400, 0, 0}, {0, 0, 0}, v, T);
  CHECK(e.crank(&sure) == 2400 && sure);
  e.update({0, 2000, T}, {0, 2020, T}, v, T);
  CHECK(e.crank(&sure) == 2010 && sure);
  printf("EngineRpm: all tests passed\n");
}
