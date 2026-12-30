// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for DimmerCurve (lighting bus, rev B; no Arduino needed):
//   c++ -std=c++17 -Wall -Ilib/Brightness/src lib/Brightness/test/dimmer_test.cpp lib/Brightness/src/DimmerCurve.cpp -o /tmp/dimmer_test && /tmp/dimmer_test
#include "DimmerCurve.h"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
  printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

using P = DimmerCurve::Point;

int main() {
  char err[96];
  DimmerCurve c;

  // Refusals: curve stays as it was.
  P one[] = {{1.5f, 8}};
  CHECK(!c.set(one, 1, err, sizeof(err)) && c.count() == 0, "one point accepted");
  P low[] = {{0.6f, 8}, {5, 50}};
  CHECK(!c.set(low, 2, err, sizeof(err)) && strstr(err, "Off point"), "off point below 1 V: %s", err);
  P close[] = {{1.5f, 8}, {1.6f, 20}};
  CHECK(!c.set(close, 2, err, sizeof(err)) && strstr(err, "closer"), "points too close: %s", err);
  P dark[] = {{1.5f, 2}, {5, 50}};
  CHECK(!c.set(dark, 2, err, sizeof(err)), "4 %% accepted");
  P high[] = {{1.5f, 8}, {17, 50}};
  CHECK(!c.set(high, 2, err, sizeof(err)), "17 V accepted");
  P eleven[11];
  for (int i = 0; i < 11; i++) eleven[i] = {1.0f + i, 10 + i};
  CHECK(!c.set(eleven, 11, err, sizeof(err)), "11 points accepted");
  CHECK(c.count() == 0, "refused set changed the curve");

  // Unsorted input is sorted; off point = lowest voltage.
  P pts[] = {{9, 60}, {1.5f, 8}, {13.5f, 100}, {3, 15}, {6, 35}};
  CHECK(c.set(pts, 5, err, sizeof(err)), "valid curve refused: %s", err);
  CHECK(c.count() == 5 && c.offVolts() == 1.5f && c.point(4).volts == 13.5f, "not sorted");
  CHECK(c.percentAt(0) == 8 && c.percentAt(1.5f) == 8, "below / at the off point");
  CHECK(c.percentAt(4.5f) == 25, "4.5 V: %d", c.percentAt(4.5f));   // halfway 15..35
  CHECK(c.percentAt(13.5f) == 100 && c.percentAt(16) == 100, "above the last point");
  CHECK(c.percentAt(7.5f) == 48 || c.percentAt(7.5f) == 47, "7.5 V: %d", c.percentAt(7.5f));

  // Non-monotonic brightness is allowed (each point is set freely).
  P bump[] = {{2, 30}, {5, 20}};
  DimmerCurve d;
  CHECK(d.set(bump, 2, err, sizeof(err)) && d.percentAt(3.5f) == 25, "falling curve");

  // Follow: inactive at 0 V, takes over from the off point once the voltage is steady.
  uint32_t t = 0;
  auto same = [&](float v) { return c.follow(t += 50, v, v); };
  CHECK(!same(0.0f), "active at 0 V");
  CHECK(!same(1.49f), "active below the off point");
  for (int i = 0; i < 6; i++) CHECK(!same(1.5f), "took over before it was steady");
  CHECK(same(1.5f), "not active at the off point after 0.3 s");
  // Within the hysteresis band: stays.
  for (int i = 0; i < 100; i++) CHECK(same(1.25f), "dropped inside the band");
  // Below the band shorter than DROP_MS: stays.
  for (int i = 0; i < 15; i++) CHECK(same(1.1f), "dropped before 1 s");
  CHECK(same(1.3f), "dropped on a short dip");
  // A dip back up restarts the timer: 0.95 s low again is still active.
  for (int i = 0; i < 19; i++) CHECK(same(0.0f), "dropped before 1 s after a restart");
  // Then 1 s low: lets go.
  bool dropped = false;
  for (int i = 0; i < 4 && !dropped; i++) dropped = !same(0.0f);
  CHECK(dropped, "never let go at 0 V");
  for (int i = 0; i < 40; i++) CHECK(!same(1.4f), "took over below the off point");

  // The first reading after a restart counts at once.
  c.restart();
  CHECK(same(8.0f) && c.shownVolts() == 8.0f, "first reading not taken at once");

  // As the unit reads it: raw every 50 ms, smoothed with 0.25 s.
  float v = 8.0f;
  auto read = [&](float raw) { v += (raw - v) * 0.2f; return c.follow(t += 50, v, raw); };
  for (int i = 0; i < 40; i++) read(8.2f);
  const float before = c.shownVolts();
  CHECK(before > 8.15f, "not at 8.2 V: %.2f", before);
  // Main power off, the voltage gone at once or within 0.3 s: nothing darker until it lets go.
  const int falls[] = {1, 3, 6};
  for (int steps : falls) {
    for (int i = 1; i <= steps; i++) CHECK(read(8.2f * (steps - i) / steps), "let go while falling");
    int n = 0;
    while (read(0.0f) && n++ < 100) CHECK(c.shownVolts() > 8.0f, "%d steps: dimmed to %.2f V", steps, c.shownVolts());
    CHECK(n >= 17 && n <= 21, "%d steps: let go after %d readings", steps, n);
    float tr[DimmerCurve::TRACE];
    const int k = c.dropTrace(tr);
    CHECK(k == DimmerCurve::TRACE && tr[k - 1] < 1.2f && tr[0] > 8.1f, "trace: %d, %.1f .. %.1f V", k, tr[0], tr[k - 1]);
    // Power back, at once or rising over 0.3 s: takes over near the final level, within 1 s of the off point.
    n = 0;
    for (int i = 1; i <= steps; i++) CHECK(!read(8.2f * i / steps), "took over while rising");
    while (!read(8.2f) && n++ < 100) {}
    CHECK(n <= 21 && c.shownVolts() > 7.7f, "%d steps: took over after %d at %.2f V", steps, n, c.shownVolts());
    for (int i = 0; i < 40; i++) read(8.2f);
  }
  // Gone for 0.5 s only: never darker, stays in control.
  for (int i = 0; i < 10; i++) CHECK(read(0.0f) && c.shownVolts() > 8.0f, "short drop: %.2f V", c.shownVolts());
  for (int i = 0; i < 60; i++) CHECK(read(8.2f) && c.shownVolts() > 7.7f, "after a short drop: %.2f V", c.shownVolts());
  // Knob: down follows about 0.3 s late, up at once.
  for (int i = 0; i < 60; i++) read(4.0f);
  CHECK(c.shownVolts() < 4.1f, "didn't follow down: %.2f V", c.shownVolts());
  read(8.0f);
  CHECK(c.shownVolts() == v, "up came late");
  for (int i = 0; i < 60; i++) read(8.0f);
  read(5.0f); read(5.0f);
  CHECK(c.shownVolts() > 7.9f, "down came at once");
  for (int i = 0; i < 12; i++) read(5.0f);
  CHECK(c.shownVolts() < 6.0f, "down came too late: %.2f V", c.shownVolts());
  // Turned off slowly (2 s): dims on the way, then lets go.
  for (int i = 0; i < 40; i++) read(5.0f);
  float least = 9;
  for (int i = 1; i <= 40; i++) { read(5.0f * (40 - i) / 40); if (c.active() && c.shownVolts() < least) least = c.shownVolts(); }
  for (int i = 0; i < 25; i++) read(0.0f);
  CHECK(least < 3.0f && !c.active(), "slow turn off: %.2f V", least);

  // Clear: never active.
  c.clear();
  CHECK(!c.follow(t += 50, 12.0f, 12.0f), "active without a curve");

  if (failures) { printf("%d FAILED\n", failures); return 1; }
  printf("dimmer: all passed\n");
  return 0;
}
