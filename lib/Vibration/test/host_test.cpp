// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for VibrationCalc (no Arduino needed):
//   c++ -std=c++17 -Ilib/Vibration/src lib/Vibration/test/host_test.cpp lib/Vibration/src/VibrationCalc.cpp -o /tmp/vibration_test && /tmp/vibration_test
// Synthetic accelerometer windows with known components: gravity, a tilt, sines at the
// crank orders and elsewhere, noise; checks the total RMS and the 1x / 2x amplitudes.
#include "VibrationCalc.h"
#include "SampleRate.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
  printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static const double PI = 3.14159265358979;
static VibrationCalc calc;   // 16 KB: not on the stack

struct Sine { double hz, peak, phase; int axis; };   // axis 0..2, or 3 = split over all three

// One full window at fs: gravity on z (plus tilt), the sines, optional noise (g RMS per axis).
static VibrationCalc::Result window(double fs, const std::vector<Sine>& sines, double rpm,
                                    double noise = 0, double tilt = 0, int n = 0) {
  if (!n) n = (int)fs;
  calc.begin((float)fs, n);
  std::mt19937 rng(7);
  std::normal_distribution<double> g(0, noise > 0 ? noise : 1);
  for (int i = 0; i < n; i++) {
    const double t = i / fs;
    double a[3] = {sin(tilt), 0, cos(tilt)};   // 1 g, tilted about y
    for (const Sine& s : sines) {
      const double v = s.peak * sin(2 * PI * s.hz * t + s.phase);
      if (s.axis < 3) a[s.axis] += v;
      else for (double& c : a) c += v / sqrt(3.0);
    }
    if (noise > 0) for (double& c : a) c += g(rng);
    calc.add((float)a[0], (float)a[1], (float)a[2]);
  }
  CHECK(calc.full(), "window not full after %d samples", n);
  return calc.compute((float)rpm);
}

static bool near(double v, double want, double tol) { return fabs(v - want) <= tol; }

int main() {
  const double rms1 = 0.1 / sqrt(2.0), rms2 = 0.05 / sqrt(2.0);

  // Gravity alone (any tilt): no vibration.
  {
    auto r = window(1000, {}, 1800, 0, 0.3);
    CHECK(r.rms < 1e-4 && r.x1 < 1e-4 && r.x2 < 1e-4, "still: rms %.5f 1x %.5f 2x %.5f", r.rms, r.x1, r.x2);
  }
  // ... also at 333 rpm (1x = 5.55 Hz, close to gravity's 0 Hz).
  {
    auto r = window(1000, {}, 333, 0, 0.3);   // 5.55 Hz: between the Hann zeros
    CHECK(r.orders && r.x1 < 1e-4, "gravity in 1x at 333 rpm: %.6f", r.x1);
  }
  // 1x on x and 2x on y at 1800 rpm (30 / 60 Hz).
  {
    auto r = window(1000, {{30, 0.1, 0.2, 0}, {60, 0.05, 1.1, 1}}, 1800, 0, 0.2);
    CHECK(r.orders, "no orders at 1800 rpm");
    CHECK(near(r.x1, rms1, 0.002), "1x %.4f, want %.4f", r.x1, rms1);
    CHECK(near(r.x2, rms2, 0.002), "2x %.4f, want %.4f", r.x2, rms2);
    CHECK(near(r.rms, sqrt(rms1 * rms1 + rms2 * rms2), 0.002), "rms %.4f", r.rms);
  }
  // rpm that isn't a whole number of cycles per second, phase on all three axes.
  {
    const double rpm = 2437;
    auto r = window(1000, {{rpm / 60, 0.1, 0.7, 3}, {2 * rpm / 60, 0.05, 2.0, 3}}, rpm);
    CHECK(near(r.x1, rms1, 0.002), "1x at %.0f rpm %.4f, want %.4f", rpm, r.x1, rms1);
    CHECK(near(r.x2, rms2, 0.002), "2x at %.0f rpm %.4f, want %.4f", rpm, r.x2, rms2);
  }
  // Mounting doesn't matter: the same 1x on x, on z, split over all axes.
  {
    const double x = window(1000, {{30, 0.1, 0, 0}}, 1800).x1;
    const double z = window(1000, {{30, 0.1, 0, 2}}, 1800).x1;
    const double split = window(1000, {{30, 0.1, 0, 3}}, 1800).x1;
    CHECK(near(x, rms1, 0.002) && near(z, rms1, 0.002) && near(split, rms1, 0.002),
          "axis dependence: x %.4f z %.4f split %.4f", x, z, split);
  }
  // Other frequencies count in rms, not in 1x / 2x (here 100 Hz and 13 Hz at 1800 rpm).
  {
    auto r = window(1000, {{100, 0.2, 0, 0}, {13, 0.1, 0, 1}}, 1800);
    CHECK(r.x1 < 0.002 && r.x2 < 0.002, "leak into orders: 1x %.4f 2x %.4f", r.x1, r.x2);
    CHECK(near(r.rms, sqrt(0.02 + 0.005), 0.002), "rms %.4f", r.rms);
  }
  // The orders follow the rpm given: a 30 Hz vibration at 1900 rpm (31.7 Hz) mostly isn't 1x.
  {
    auto r = window(1000, {{30, 0.1, 0, 0}}, 1900);
    CHECK(r.x1 < 0.25 * rms1, "1x %.4f with the wrong rpm", r.x1);
  }
  // Noise: the orders stay close, the rms includes it.
  {
    auto r = window(1000, {{40, 0.1, 0, 2}, {80, 0.05, 0, 2}}, 2400, 0.02);
    CHECK(near(r.x1, rms1, 0.006) && near(r.x2, rms2, 0.006), "with noise: 1x %.4f 2x %.4f", r.x1, r.x2);
    const double want = sqrt(rms1 * rms1 + rms2 * rms2 + 3 * 0.02 * 0.02);
    CHECK(near(r.rms, want, 0.004), "rms with noise %.4f, want %.4f", r.rms, want);
  }
  // Limits: no orders below 300 rpm, or once 2x is too close to half the sample rate.
  {
    auto low = window(1000, {{4, 0.1, 0, 0}}, 250);
    CHECK(!low.orders && low.rms > 0.05, "250 rpm: orders %d rms %.3f", low.orders, low.rms);
    auto ok = window(1000, {}, 6000);       // 2x = 200 Hz = 0.2 fs
    CHECK(ok.orders, "6000 rpm at 1 kHz: no orders");
    auto hi = window(400, {}, 3000, 0, 0, 400);    // 2x = 100 Hz = 0.25 x 400 Hz
    CHECK(hi.orders, "3000 rpm at 400 Hz: no orders");
    auto over = window(200, {}, 3000, 0, 0, 200);  // 2x = 100 Hz = 0.5 x 200 Hz
    CHECK(!over.orders, "orders above the limit");
  }
  // A partial window: rms only (the Hann table is for the full window).
  {
    calc.begin(1000, 1000);
    for (int i = 0; i < 500; i++) calc.add((float)(0.1 * sin(2 * PI * 30 * i / 1000.0)), 0, 1);
    auto r = calc.compute(1800);
    CHECK(!r.orders && near(r.rms, rms1, 0.003), "partial: orders %d rms %.4f", r.orders, r.rms);
    calc.clear();
    CHECK(calc.count() == 0 && !calc.full(), "clear");
  }
  // 800 Hz (CoreS3 BMI270 rate), 800-sample window.
  {
    auto r = window(800, {{30, 0.1, 0, 0}, {60, 0.05, 0, 1}}, 1800);
    CHECK(near(r.x1, rms1, 0.002) && near(r.x2, rms2, 0.002), "800 Hz: 1x %.4f 2x %.4f", r.x1, r.x2);
  }
  CHECK(!calc.begin(1000, 2000) && !calc.begin(0, 100) && !calc.begin(1000, 8), "bad begin accepted");

  // Sample rate counted from FIFO reads: sensor at 801.3 Hz, read every 50..90 ms, at most 64
  // at a time, a gap after 30 s; off by less than 0.1 % from the first result on.
  {
    SampleRate r;
    const double hz = 801.3;
    int64_t us = 0, taken = 0;
    std::mt19937 rng(3);
    double worst = 0, first = -1;
    while (us < 200000000) {
      us += 50000 + rng() % 40000;
      const int64_t made = (int64_t)(us * hz / 1e6);
      if (us > 30000000 && us < 30090000) { taken = made; r.gap(); continue; }
      for (;;) {
        const int have = (int)(made - taken), n = have > 64 ? 64 : have;
        r.add(n, n == have, us);
        taken += n;
        if (n < 64) break;
      }
      if (r.measured()) {
        if (first < 0) first = us / 1e6;
        worst = std::max(worst, fabs(r.hz() / hz - 1));
      }
    }
    CHECK(first > 2 && first < 2.3, "first rate after %.2f s", first);
    CHECK(worst < 0.001, "rate off by %.3f %%", worst * 100);
  }
  // Why it matters: the rate taken 2.6 % low reads 1x at 2560 rpm less than half.
  {
    calc.begin(780, 780);
    for (int i = 0; i < 780; i++) calc.add((float)(0.1 * sin(2 * PI * 2560 / 60 * i / 801.0)), 0, 1);
    CHECK(calc.compute(2560).x1 < 0.5 * rms1, "wrong rate not visible");
    calc.begin(801, 801);
    for (int i = 0; i < 801; i++) calc.add((float)(0.1 * sin(2 * PI * 2560 / 60 * i / 801.0)), 0, 1);
    CHECK(near(calc.compute(2560).x1, rms1, 0.002), "1x with the right rate");
  }

  if (failures) { printf("%d failure(s)\n", failures); return 1; }
  printf("VibrationCalc: all tests passed\n");
  return 0;
}
