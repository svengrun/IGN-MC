// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for TdCalc (no Arduino needed):
//   c++ -std=c++17 -Ilib/Tach/src lib/Tach/test/host_test.cpp lib/Tach/src/TdCalc.cpp -o /tmp/td_test && /tmp/td_test
// Simulates the two P-Mag tach signals: left edges every 180 crank degrees
// (2 ppr), right edges offset by a known angle, rpm and offset over time.
#include "TdCalc.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <tuple>
#include <vector>

using State = TdCalc::State;

struct Scenario {
  std::function<double(double)> rpm;                      // rpm at time t (s)
  double rightRpm = 0;                                     // > 0: right side runs on its own at this rpm
  std::function<double(double)> offset = [](double) { return 0.0; };   // + = left leads
  double jitter = 0;                                       // random period spread (fraction)
  std::function<bool(int)> dropLeft = [](int) { return false; };       // pulse k missing
  std::function<bool(double)> rightOff = [](double) { return false; };
  std::function<bool(double)> leftOff = [](double) { return false; };
  std::function<uint8_t(double)> offMask = [](double) { return (uint8_t)0; };  // setSideOff
  std::function<bool(double)> switching = [](double) { return false; };
  uint32_t tickBase = 12345;
  uint8_t ppr = 2;
};

struct Probe { double t; State state; float deg; };

// Runs until `seconds`, calls check(t, calc) after every update (every 20 ms).
static void run(const Scenario& s, double seconds,
                const std::function<void(double, const TdCalc&)>& check) {
  struct Ev { double t; bool left; };
  std::vector<Ev> ev;
  std::mt19937 rng(1);
  std::uniform_real_distribution<double> u(-1, 1);
  double t = 0.1;
  for (int k = 0; t < seconds; k++) {
    double period = 60.0 / (s.rpm(t) * s.ppr) * (1 + s.jitter * u(rng));
    if (!s.dropLeft(k) && !s.leftOff(t)) ev.push_back({t, true});
    double tr = t + s.offset(t) / (360.0 / s.ppr) * period;
    if (s.rightRpm == 0 && !s.rightOff(tr) && tr > 0) ev.push_back({tr, false});
    t += period;
  }
  if (s.rightRpm > 0)
    for (double tr = 0.1; tr < seconds; tr += 60.0 / (s.rightRpm * s.ppr)) ev.push_back({tr, false});
  std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });

  TdCalc calc;
  calc.setPpr(s.ppr, s.ppr);
  size_t i = 0;
  for (double now = 0; now < seconds; now += 0.02) {
    for (; i < ev.size() && ev[i].t <= now; i++) {
      uint32_t tick = s.tickBase + (uint32_t)(uint64_t)llround(ev[i].t * 80e6);
      uint32_t ms = (uint32_t)(now * 1000);
      if (ev[i].left) calc.addLeft(tick, ms);
      else            calc.addRight(tick, ms);
    }
    const uint8_t off = s.offMask(now);
    calc.setSideOff(off & 1, off & 2, (uint32_t)(now * 1000));
    calc.setSwitching(s.switching(now), (uint32_t)(now * 1000));
    calc.update((uint32_t)(now * 1000));
    check(now, calc);
  }
}

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
  printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

// Steady rpm + offset: armed after settling, reading within 0.1 deg, alarm
// only if |offset| > 6 for 2 s.
static void steady(double rpm, double off, double jitter = 0, uint8_t ppr = 2) {
  Scenario s;
  s.ppr = ppr;
  s.rpm = [=](double) { return rpm; };
  s.offset = [=](double) { return off; };
  s.jitter = jitter;
  float last = 0; State st = State::NoSignal; bool sawAlarmEarly = false;
  run(s, 6.0, [&](double t, const TdCalc& c) {
    if (t < 2.5 && c.state() == State::Alarm) sawAlarmEarly = true;
    last = c.divergenceDeg(); st = c.state();
  });
  bool wantAlarm = fabs(off) > 6;
  double tol = jitter > 0 ? 0.3 : 0.1;
  CHECK(fabs(last - off) < tol, "%.0f rpm %+.1f deg jitter %.2f: read %+.2f", rpm, off, jitter, last);
  CHECK(st == (wantAlarm ? State::Alarm : State::Ok), "%.0f rpm %+.1f deg: state %d", rpm, off, (int)st);
  CHECK(!sawAlarmEarly, "%.0f rpm %+.1f deg: alarm before settle + 2 s", rpm, off);
}

int main() {
  for (double rpm : {450.0, 500.0, 1000.0, 2000.0, 2800.0})
    for (double off : {0.0, 2.5, -2.5, 5.9, -7.0, 20.0})
      steady(rpm, off);

  // 1 ppr: same readings and rpm.
  for (double rpm : {450.0, 1000.0, 2800.0})
    for (double off : {0.0, 3.0, -7.0, 20.0})
      steady(rpm, off, 0, 1);
  {
    Scenario s;
    s.ppr = 1;
    s.rpm = [](double) { return 1500.0; };
    float rl = 0;
    run(s, 3.0, [&](double, const TdCalc& c) { rl = c.rpmLeft(); });
    CHECK(fabs(rl - 1500) < 1, "1 ppr rpm: %.1f", rl);
  }
  // Left 2 ppr, right 1 ppr: no comparison.
  {
    TdCalc c;
    c.setPpr(2, 1);
    for (int k = 0; k < 200; k++) {
      uint32_t ms = k * 20;
      c.addLeft(k * 1600000u, ms);
      if (k % 2 == 0) c.addRight(k * 1600000u + 1000, ms);
      c.update(ms);
    }
    CHECK(c.state() == State::PprMismatch, "ppr mismatch: state %d", (int)c.state());
  }

  // Idle roughness: +-5 % random period changes per pulse.
  steady(500, 3.0, 0.05);
  steady(500, -8.0, 0.05);

  // Counter wrap during the run (wraps every ~54 s).
  {
    Scenario s;
    s.rpm = [](double) { return 1200.0; };
    s.offset = [](double) { return 3.0; };
    s.tickBase = 0xFFFFFFFFu - 80000000u * 3;   // wraps at t = 3 s
    float last = 0; State st{};
    run(s, 6.0, [&](double, const TdCalc& c) { last = c.divergenceDeg(); st = c.state(); });
    CHECK(st == State::Ok && fabs(last - 3.0) < 0.1, "wrap: state %d read %.2f", (int)st, last);
  }

  // Acceleration 500 -> 2800 rpm in 3 s, offset 2 deg: no alarm, stays close.
  {
    Scenario s;
    s.rpm = [](double t) { return t < 1 ? 500 : t < 4 ? 500 + (t - 1) / 3 * 2300 : 2800; };
    s.offset = [](double) { return 2.0; };
    float worst = 0; bool alarm = false;
    run(s, 6.0, [&](double, const TdCalc& c) {
      if (c.armed()) worst = std::max(worst, (float)fabs(c.divergenceDeg() - 2.0));
      if (c.state() == State::Alarm) alarm = true;
    });
    CHECK(!alarm && worst < 0.3f, "accel: alarm %d worst error %.2f", alarm, worst);
  }

  // Below the arming rpm.
  {
    Scenario s;
    s.rpm = [](double) { return 400.0; };
    s.offset = [](double) { return 10.0; };
    State st{};
    run(s, 4.0, [&](double, const TdCalc& c) { st = c.state(); });
    CHECK(st == State::Low, "400 rpm: state %d", (int)st);
  }

  // A missed left pulse every 50: never a false reading or alarm.
  {
    Scenario s;
    s.rpm = [](double) { return 1500.0; };
    s.offset = [](double) { return 1.0; };
    s.dropLeft = [](int k) { return k % 50 == 25; };
    float worst = 0; bool alarm = false;
    run(s, 8.0, [&](double, const TdCalc& c) {
      if (c.armed()) worst = std::max(worst, (float)fabs(c.divergenceDeg() - 1.0));
      if (c.state() == State::Alarm) alarm = true;
    });
    CHECK(!alarm && worst < 0.2f, "missed pulse: alarm %d worst %.2f", alarm, worst);
  }

  // Right tach lost at 3 s, left lost at 3 s (separate runs).
  {
    Scenario s;
    s.rpm = [](double) { return 1500.0; };
    s.rightOff = [](double t) { return t > 3; };
    State st{};
    run(s, 5.0, [&](double, const TdCalc& c) { st = c.state(); });
    CHECK(st == State::RightLost, "right lost: state %d", (int)st);
    s.rightOff = [](double) { return false; };
    s.leftOff = [](double t) { return t > 3; };
    run(s, 5.0, [&](double, const TdCalc& c) { st = c.state(); });
    CHECK(st == State::LeftLost, "left lost: state %d", (int)st);
  }

  // Both stop: no signal.
  {
    Scenario s;
    s.rpm = [](double) { return 1500.0; };
    s.leftOff = [](double t) { return t > 3; };
    s.rightOff = [](double t) { return t > 3; };
    State st{};
    run(s, 5.0, [&](double, const TdCalc& c) { st = c.state(); });
    CHECK(st == State::NoSignal, "both stop: state %d", (int)st);
  }

  // Different rpm left / right: its own state, not "below 450 rpm".
  for (auto [l, r, want] : {std::tuple{1800.0, 2100.0, State::RpmDiffer},
                           std::tuple{2100.0, 1800.0, State::RpmDiffer},
                           std::tuple{600.0, 800.0, State::RpmDiffer},
                           std::tuple{400.0, 500.0, State::Low}}) {
    Scenario s;
    s.rpm = [l = l](double) { return l; };
    s.rightRpm = r;
    State st{};
    bool armed = false;
    run(s, 4.0, [&](double t, const TdCalc& c) {
      if (t > 1.0) { st = c.state(); armed |= c.armed(); }
    });
    CHECK(st == want && !armed, "rpm L%.0f R%.0f: state %d armed %d", l, r, (int)st, armed);
  }

  // Hysteresis: 7 deg -> alarm; 5 deg keeps it; 3 deg clears it.
  {
    Scenario s;
    s.rpm = [](double) { return 2000.0; };
    s.offset = [](double t) { return t < 6 ? 7.0 : t < 12 ? 5.0 : 3.0; };
    State at5{}, at11{}, at18{};
    run(s, 18.0, [&](double t, const TdCalc& c) {
      if (fabs(t - 5.5) < 0.011) at5 = c.state();
      if (fabs(t - 11.5) < 0.011) at11 = c.state();
      at18 = c.state();
    });
    CHECK(at5 == State::Alarm && at11 == State::Alarm && at18 == State::Ok,
          "hysteresis: %d %d %d", (int)at5, (int)at11, (int)at18);
  }

  // A brief 8 deg spike (0.5 s) doesn't alarm.
  {
    Scenario s;
    s.rpm = [](double) { return 2000.0; };
    s.offset = [](double t) { return (t > 4 && t < 4.5) ? 8.0 : 1.0; };
    bool alarm = false;
    run(s, 8.0, [&](double, const TdCalc& c) { if (c.state() == State::Alarm) alarm = true; });
    CHECK(!alarm, "short spike raised the alarm");
  }

  // Mag check: right switched off for 4 s (its pulse 17 deg later), reported off 0.8 s
  // after the switch and back on 0.8 s after (the stream comes once a second).
  // No alarm while off, none while the average settles; offMask() until then.
  {
    Scenario s;
    s.rpm = [](double) { return 1800.0; };
    s.offset = [](double t) { return (t > 4 && t < 8) ? 17.0 : 0.0; };
    s.offMask = [](double t) { return (uint8_t)((t > 4.8 && t < 8.8) ? 2 : 0); };
    bool alarm = false; uint8_t maskAt6 = 0, maskAt9 = 0, maskEnd = 9; float degAt6 = 0;
    run(s, 16.0, [&](double t, const TdCalc& c) {
      if (c.state() == State::Alarm) alarm = true;
      if (fabs(t - 6) < 0.011) { maskAt6 = c.offMask(); degAt6 = c.divergenceDeg(); }
      if (fabs(t - 9) < 0.011) maskAt9 = c.offMask();
      maskEnd = c.offMask();
    });
    CHECK(!alarm, "mag check raised the alarm");
    CHECK(maskAt6 == 2 && degAt6 > 10, "mag check: mask %d, %.1f deg at 6 s", maskAt6, degAt6);
    CHECK(maskAt9 == 2, "mag check: hold ended before the reading settled (mask %d)", maskAt9);
    CHECK(maskEnd == 0, "mag check: still shown off at the end");
  }
  // The off report comes late (3 s): the alarm that came up is cleared by it.
  {
    Scenario s;
    s.rpm = [](double) { return 1800.0; };
    s.offset = [](double t) { return t > 4 ? 17.0 : 0.0; };
    s.offMask = [](double t) { return (uint8_t)(t > 7.0 ? 1 : 0); };
    State at6 = {}, at8 = {};
    run(s, 8.0, [&](double t, const TdCalc& c) {
      if (fabs(t - 6.9) < 0.011) at6 = c.state();
      at8 = c.state();
    });
    CHECK(at6 == State::Alarm && at8 == State::Ok, "late off report: %d then %d", (int)at6, (int)at8);
  }
  // Stays diverged after the side is back on (a real fault): alarm after the 5 s hold.
  {
    Scenario s;
    s.rpm = [](double) { return 1800.0; };
    s.offset = [](double t) { return t > 4 ? 17.0 : 0.0; };
    s.offMask = [](double t) { return (uint8_t)((t > 4.5 && t < 7) ? 2 : 0); };
    State at11 = {}, at15 = {};
    run(s, 15.0, [&](double t, const TdCalc& c) {
      if (fabs(t - 11.5) < 0.011) at11 = c.state();
      at15 = c.state();
    });
    CHECK(at11 == State::Ok && at15 == State::Alarm, "fault after off: %d then %d", (int)at11, (int)at15);
  }

  // Timing switch (3.5 s, the sides apart for 3 s): no alarm; a divergence that stays does
  // alarm, 5 s + 2 s after it.
  for (const bool stays : {false, true}) {
    Scenario s;
    s.rpm = [](double) { return 2400.0; };
    s.offset = [=](double t) { return t > 4.5 && (stays || t < 7.5) ? 12.0 : 0.0; };
    s.switching = [](double t) { return t > 4 && t < 7.8; };
    double alarmAt = 0;
    run(s, 18.0, [&](double t, const TdCalc& c) { if (!alarmAt && c.state() == State::Alarm) alarmAt = t; });
    CHECK(stays ? alarmAt > 14.5 && alarmAt < 15.2 : alarmAt == 0, "timing switch (%d): alarm at %.1f", stays, alarmAt);
  }

  // Hold (Hybrid below the switchover): not armed while held, settles and arms after release.
  {
    TdCalc calc;
    calc.setPpr(2, 2);
    const double period = 60.0 / (1800.0 * 2);
    double next = 0.1;
    State held = {}, after = {}, at = {};
    for (double now = 0; now < 8.0; now += 0.02) {
      for (; next <= now; next += period) {
        const uint32_t tick = 12345 + (uint32_t)(uint64_t)llround(next * 80e6);
        calc.addLeft(tick, (uint32_t)(now * 1000));
        calc.addRight(tick, (uint32_t)(now * 1000));
      }
      calc.setHold(now > 2.0 && now < 5.0);
      calc.update((uint32_t)(now * 1000));
      if (fabs(now - 1.9) < 0.011) at = calc.state();
      if (fabs(now - 4.9) < 0.011) held = calc.state();
      if (fabs(now - 5.5) < 0.011) after = calc.state();
    }
    CHECK(at == State::Ok && held == State::Low && after == State::Settling && calc.state() == State::Ok,
          "hold: %d %d %d %d", (int)at, (int)held, (int)after, (int)calc.state());
  }

  if (failures) { printf("%d failure(s)\n", failures); return 1; }
  printf("TdCalc: all tests passed\n");
  return 0;
}
