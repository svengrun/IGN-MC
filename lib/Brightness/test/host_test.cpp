// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for BrightnessCalc (no Arduino needed):
//   c++ -std=c++17 -Ilib/Brightness/src lib/Brightness/test/host_test.cpp lib/Brightness/src/BrightnessCalc.cpp -o /tmp/brightness_test && /tmp/brightness_test
// Feeds light and proximity readings at the sensor's rates (500 ms / 50 ms) and checks the
// curve, smoothing, hysteresis, hand hold, the 30 s rule and the baseline.
#include "BrightnessCalc.h"
#include "BacklightMap.h"
#include "LightGain.h"
#include "Proximity.h"
#include <cmath>
#include <cstdio>
#include <functional>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
  printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

using B = BrightnessCalc;

// Runs from t0 to t1 (ms): proximity every 50 ms, light every 500 ms, like BrightnessControl.
// `shown` follows what light() returns. check(t) runs after every step.
struct Sim {
  B b;
  uint32_t t = 0;
  int shown = 100;
  std::function<float(uint32_t)> lux = [](uint32_t) { return 200.0f; };
  std::function<int(uint32_t)> prox = [](uint32_t) { return 20; };
  void run(uint32_t ms, const std::function<void(uint32_t)>& check = nullptr) {
    const uint32_t end = t + ms;
    while (t != end) {
      t += 50;
      if (b.holdEnabled()) {
        const int p = prox(t);   // < 0: overloaded
        if (p < 0) b.proximityOverloaded(t); else b.proximity(t, (uint16_t)p);
      }
      if (t % 500 == 0) { const int p = b.light(t, lux(t), shown); if (p >= 0) shown = p; }
      if (check) check(t);
    }
  }
};

int main() {
  // --- Curve ---
  CHECK(B::percentFor(1, 0) == 5, "1 lux: %d", B::percentFor(1, 0));
  CHECK(B::percentFor(0, 0) == 5, "0 lux: %d", B::percentFor(0, 0));
  CHECK(B::percentFor(0.3f, 0) == 5, "0.3 lux: %d", B::percentFor(0.3f, 0));
  CHECK(B::percentFor(16000, 0) == 100, "16000 lux: %d", B::percentFor(16000, 0));
  CHECK(B::percentFor(100000, 0) == 100, "100000 lux: %d", B::percentFor(100000, 0));
  CHECK(B::percentFor(20, 0) == 56, "20 lux (knee): %d", B::percentFor(20, 0));
  CHECK(B::percentFor(200, 0) == 71, "200 lux: %d", B::percentFor(200, 0));
  CHECK(B::percentFor(1000, 0) == 82, "1000 lux: %d", B::percentFor(1000, 0));
  CHECK(B::percentFor(200, 20) == 91, "200 lux +20: %d", B::percentFor(200, 20));
  CHECK(B::percentFor(200, -50) == 21, "200 lux -50: %d", B::percentFor(200, -50));
  CHECK(B::percentFor(1, -50) == 5, "1 lux -50: %d", B::percentFor(1, -50));
  CHECK(B::percentFor(16000, 50) == 100, "16000 lux +50: %d", B::percentFor(16000, 50));
  CHECK(B::percentFor(1, 50) == 55, "1 lux +50: %d", B::percentFor(1, 50));
  {
    int prev = 0;
    bool mono = true;
    for (float l = 0.5f; l < 20000; l *= 1.1f) { const int p = B::percentFor(l, 0); if (p < prev) mono = false; prev = p; }
    CHECK(mono, "curve not monotonic");
  }
  {
    B b;
    b.setOffset(99);  CHECK(b.offset() == 50, "offset clamp high: %d", b.offset());
    b.setOffset(-99); CHECK(b.offset() == -50, "offset clamp low: %d", b.offset());
  }

  // --- First reading and smoothing ---
  {
    B b;
    CHECK(b.lux() < 0, "lux before the first reading: %f", b.lux());
    CHECK(b.target() == 5, "target before the first reading: %d", b.target());
    CHECK(b.light(1000, 200, 100) == 71, "first reading is taken as it is");
    CHECK(fabsf(b.lux() - 200) < 0.5f, "first lux: %f", b.lux());
    b.restart();
    CHECK(b.lux() < 0, "restart forgets the reading");
    CHECK(b.light(1500, 16000, 71) == 100, "after restart: as it is");
  }
  {
    // Step 200 -> 16000 lux: after one time constant (3 s) 63 % of the way in log10.
    Sim s;
    s.b.setHoldEnabled(false);
    s.run(5000);
    CHECK(s.shown == 71, "settled at 200 lux: %d", s.shown);
    s.lux = [](uint32_t) { return 16000.0f; };
    s.run(3000);
    const float want = log10f(200) + (log10f(16000) - log10f(200)) * (1 - expf(-1));
    CHECK(fabsf(log10f(s.b.lux()) - want) < 0.01f, "after 3 s: log %.3f, want %.3f", log10f(s.b.lux()), want);
    bool up = true;
    int prev = s.shown;
    s.run(17000, [&](uint32_t) { if (s.shown < prev) up = false; prev = s.shown; });
    CHECK(up, "brightness went down on the way up");
    CHECK(s.shown == 100, "after 20 s at 16000 lux: %d", s.shown);
    // and down to 1 lux: reaches the 5 % limit (the limits skip the hysteresis)
    s.lux = [](uint32_t) { return 1.0f; };
    s.run(30000);
    CHECK(s.shown == 5, "after 30 s at 1 lux: %d", s.shown);
  }

  // --- Hysteresis ---
  {
    B b;
    b.light(0, 200, 57);
    CHECK(b.light(500, 200, 70) == -1, "1 point off: kept");
    CHECK(b.light(1000, 200, 69) == 71, "2 points off: changed");
    B c;
    c.light(0, 1, 6);
    CHECK(c.light(500, 1, 6) == 5, "the 5 %% limit is reached despite the hysteresis");
    B d;
    d.light(0, 16000, 99);
    CHECK(d.light(500, 16000, 99) == 100, "the 100 %% limit is reached despite the hysteresis");
  }

  // --- Proximity registers ---
  {
    using K = Proximity::Kind;
    const auto d = [](int low, int high) { return Proximity::decode((uint8_t)low, (uint8_t)high); };
    CHECK(d(26, 0).kind == K::Ok && d(26, 0).counts == 26, "26: %u", d(26, 0).counts);
    CHECK(d(0xFF, 0x07).kind == K::Ok && d(0xFF, 0x07).counts == 2047, "2047: %u", d(0xFF, 0x07).counts);
    CHECK(d(0x12, 0x80).kind == K::Overloaded && d(0xFF, 0x87).kind == K::Overloaded, "bit 7: overloaded");
    CHECK(d(0x1A, 0xFF).kind == K::Garbled && d(0xFF, 0xFF).kind == K::Garbled, "0xFF: garbled");
    for (int bit = 3; bit <= 6; bit++) CHECK(d(26, 1 << bit).kind == K::Garbled, "reserved bit %d", bit);
  }

  // --- Hand hold ---
  {
    Sim s;
    s.run(10000);
    CHECK(s.shown == 71 && !s.b.held(), "start: %d held %d", s.shown, s.b.held());
    CHECK(fabsf(s.b.baseline() - 20) < 0.01f, "baseline: %f", s.b.baseline());
    // A hand at 10 s: held at once; its shadow (2 lux) is left out.
    s.prox = [](uint32_t t) { return t < 15000 ? 300 : 20; };
    s.lux = [](uint32_t t) { return t < 15000 ? 2.0f : 200.0f; };
    uint32_t heldAt = 0, freeAt = 0;
    s.run(10000, [&](uint32_t t) {
      if (s.b.held() && !heldAt) heldAt = t;
      if (heldAt && !s.b.held() && !freeAt) freeAt = t;
    });
    CHECK(heldAt == 10050, "held at %u, want 10050 (first reading)", heldAt);
    CHECK(freeAt == 17000, "free at %u, want 17000 (2 s after the hand left at 15000)", freeAt);
    CHECK(s.shown == 71, "brightness kept: %d", s.shown);
    CHECK(fabsf(s.b.lux() - 200) < 1, "light kept: %f", s.b.lux());
  }
  {
    // Shadow that stays after the hand: brightness follows once the hold ends.
    Sim s;
    s.run(5000);
    s.prox = [](uint32_t t) { return t < 6000 ? 300 : 20; };
    s.lux = [](uint32_t) { return 2.0f; };
    s.run(1000);
    CHECK(s.shown == 71 && s.b.held(), "held: %d", s.shown);
    s.run(2500);   // free at 8000
    CHECK(!s.b.held() && s.shown < 71, "follows after the hold: %d held %d", s.shown, s.b.held());
  }
  {
    // Near / far thresholds: > 120 above the baseline is near, < 70 is gone again.
    Sim s;
    s.run(2000);
    s.prox = [](uint32_t) { return 140; };   // exactly 120 above: not near
    s.run(500);
    CHECK(!s.b.held(), "120 above counts as near");
    Sim n;
    n.run(2000);
    n.prox = [](uint32_t) { return 150; };
    n.run(200);
    CHECK(n.b.held(), "130 above: not near");
    n.prox = [](uint32_t) { return 100; };  // 80 above: still near
    n.run(3000);
    CHECK(n.b.held(), "80 above ended the hold");
    n.prox = [](uint32_t) { return 80; };   // 60 above: gone, hold 2 s more
    n.run(1950);
    CHECK(n.b.held(), "hold ended before 2 s");
    n.run(100);
    CHECK(!n.b.held(), "hold didn't end after 2 s");
  }
  {
    // 30 s near: part of the mounting, becomes the baseline; a lower reading pulls it back.
    Sim s;
    s.run(5000);
    s.prox = [](uint32_t) { return 300; };
    uint32_t freeAt = 0;
    s.run(40000, [&](uint32_t t) { if (!s.b.held() && !freeAt) freeAt = t; });
    CHECK(freeAt >= 37000 && freeAt <= 37200, "free at %u, want ~37050 (30 s + 2 s)", freeAt);
    CHECK(fabsf(s.b.baseline() - 300) < 1, "new baseline: %f", s.b.baseline());
    s.prox = [](uint32_t) { return 420; };  // 120 above the new baseline: not near
    s.run(1000);
    CHECK(!s.b.held(), "420 near a 300 baseline");
    s.prox = [](uint32_t) { return 20; };
    s.run(100);
    CHECK(fabsf(s.b.baseline() - 20) < 0.1f, "baseline follows a lower reading at once: %f", s.b.baseline());
    s.prox = [](uint32_t) { return 300; };
    s.run(100);
    CHECK(s.b.held(), "a hand after the baseline came back");
  }
  {
    // Slow baseline rise: 60 s time constant, never while near.
    Sim s;
    s.run(2000);
    s.prox = [](uint32_t) { return 100; };   // 80 above: not near
    s.run(60000);
    const float want = 100 - 80 * expf(-1);
    CHECK(fabsf(s.b.baseline() - want) < 1.5f, "after 60 s: %f, want %f", s.b.baseline(), want);
    CHECK(!s.b.held(), "held while rising");
    Sim n;
    n.run(2000);
    n.prox = [](uint32_t) { return 300; };
    n.run(20000);
    CHECK(fabsf(n.b.baseline() - 20) < 0.01f, "baseline rose while near: %f", n.b.baseline());
  }
  {
    // Proximity overloaded by strong light (prox < 0 here): no hold, the light is followed, the
    // baseline stays, and a hand counts again afterwards.
    Sim s;
    s.run(5000);
    s.prox = [](uint32_t) { return -1; };
    s.lux = [](uint32_t) { return 16000.0f; };
    s.run(20000, [&](uint32_t t) { CHECK(!s.b.held(), "held while overloaded at %u", t); });
    CHECK(s.shown == 100, "bright while overloaded: %d", s.shown);
    CHECK(fabsf(s.b.baseline() - 20) < 0.01f, "baseline after the overload: %f", s.b.baseline());
    s.prox = [](uint32_t) { return 20; };
    s.run(1000);
    CHECK(!s.b.held(), "held after the overload");
    s.prox = [](uint32_t) { return 300; };
    s.run(100);
    CHECK(s.b.held(), "a hand after the overload");
  }
  {
    // Overloaded while held (sun coming up looks like a hand first): free after 2 s, not 30 s.
    Sim s;
    s.run(5000);
    s.prox = [](uint32_t t) { return t < 6000 ? 300 : -1; };
    uint32_t freeAt = 0;
    s.run(10000, [&](uint32_t t) { if (t > 5050 && !s.b.held() && !freeAt) freeAt = t; });
    CHECK(freeAt == 8000, "free at %u, want 8000 (2 s after the overload)", freeAt);
  }
  {
    // Sun at the sensor's limit: overloaded and high readings in turn are one hold of 30 s, then
    // the high ones are the baseline. A real hand later gets its full 30 s again.
    for (int every = 2; every <= 20; every += 6) {
      Sim s;
      s.run(5000);
      s.prox = [every](uint32_t t) { return t / 50 % every == 0 ? 400 : -1; };
      uint32_t freeAt = 0;
      s.run(60000, [&](uint32_t t) { if (t > 6100 && !s.b.held() && !freeAt) freeAt = t; });
      CHECK(freeAt >= 37000 && freeAt <= 38100, "one high reading in %d: free at %u, want ~37000", every, freeAt);
      CHECK(!s.b.held(), "one high reading in %d: held again", every);
      s.prox = [](uint32_t) { return 20; };
      s.run(5000);
      s.prox = [](uint32_t) { return 300; };
      s.run(29000);
      CHECK(s.b.held(), "a hand after the sun: not held for its 30 s");
    }
  }
  {
    // Overloaded from the very first reading: the first real one becomes the baseline.
    Sim s;
    s.prox = [](uint32_t t) { return t < 1000 ? -1 : 200; };
    s.run(2000);
    CHECK(!s.b.held() && fabsf(s.b.baseline() - 200) < 0.01f, "held %d, baseline %f", s.b.held(), s.b.baseline());
  }
  {
    // A gap in the proximity readings (I2C error) doesn't jump the baseline.
    B b;
    b.proximity(0, 20);
    b.proximity(3000, 100);
    CHECK(fabsf(b.baseline() - 20) < 0.01f, "baseline after a 3 s gap: %f", b.baseline());
  }
  {
    // Hold off: proximity ignored, light followed; switching off ends a hold.
    Sim s;
    s.run(5000);
    s.prox = [](uint32_t) { return 300; };
    s.run(200);
    CHECK(s.b.held(), "not held");
    s.b.setHoldEnabled(false);
    CHECK(!s.b.held(), "switching off didn't end the hold");
    s.lux = [](uint32_t) { return 2.0f; };
    s.run(5000);
    CHECK(!s.b.held() && s.shown < 40, "hold off: %d held %d", s.shown, s.b.held());
    s.b.setHoldEnabled(true);
    s.run(200);
    CHECK(s.b.held(), "switched on again: a hand near isn't held");
  }
  {
    // millis() wraps during a hold.
    Sim s;
    s.t = 0xFFFFFFFFu - 9999u - 49u;   // keeps t a multiple of 50 apart from the wrap
    s.t -= s.t % 50;
    s.run(5000);
    s.prox = [&](uint32_t) { return 300; };
    s.run(1000);
    CHECK(s.b.held(), "not held before the wrap");
    s.prox = [](uint32_t) { return 20; };
    uint32_t n = 0;
    bool freed = false;
    s.run(6000, [&](uint32_t) { n += 50; if (!s.b.held() && !freed) { freed = true; CHECK(n >= 2000 && n <= 2100, "freed %u ms after, want 2000", n); } });
    CHECK(freed, "hold never ended across the wrap");
  }

  {
    // BacklightMap: percent -> light -> step + content level.
    using namespace BacklightMap;
    CHECK(fabsf(targetCd(5) - MIN_CD) < 0.01f && fabsf(targetCd(100) - MAX_CD) < 0.5f, "ends");
    const Plan lo = plan(targetCd(5)), hi = plan(targetCd(100));
    CHECK(lo.code == 21 && lo.level == 32, "5 %%: code %d level %d, want 21 / 32 (the A/B floor)", lo.code, lo.level);
    CHECK(hi.code == 28 && hi.level == 255, "100 %%: code %d level %d", hi.code, hi.level);
    float prevCd = 0;
    int prevPct = 0;
    for (int p = 5; p <= 100; p++) {
      const float want = targetCd(p);
      const Plan q = plan(want);
      CHECK(q.code >= 21 && q.code <= 28, "%d %%: code %d", p, q.code);
      CHECK(q.cd >= want * 0.998f && q.cd <= want * (q.code >= 24 ? 1.6f : 1.35f), "%d %%: %.2f cd/m², want %.2f", p, q.cd, want);
      CHECK(q.code < 24 || q.level == 255, "%d %%: content dimmed at step %d", p, q.code);
      CHECK(q.cd >= prevCd * 0.999f, "%d %%: %.2f cd/m² below %d %%'s %.2f", p, q.cd, prevPct, prevCd);
      prevCd = q.cd;
      prevPct = p;
    }
    // The measured greys come back (interpolation hits the table points).
    CHECK(fabsf(levelRatio(128) - 0.225f) < 0.001f && fabsf(levelRatio(32) - 0.057f) < 0.001f, "levelRatio table");
  }

  {
    // LightGain: which readings count, and the next gain.
    auto st = [](int idx, bool bad = false) { return uint8_t(LightGain::code(idx) << 4 | 0x04 | (bad ? 0x80 : 0)); };
    LightGain g;
    LightGain::Result r = g.take(1000, 400, st(2), 2);
    CHECK(r.ok && r.next == 2 && !r.invalid && fabsf(r.lux - 2.9f * powf(1000, 0.8f)) < 1, "plain reading: %.0f lux", r.lux);
    r = g.take(50000, 100, st(5), 5);
    CHECK(r.ok && r.next == 4, "high counts: gain %d, want down to 4", r.next);
    r = g.take(65509, 100, st(5), 5);
    CHECK(!r.ok && r.invalid && r.next == 4, "nearly full at 96x: left out, gain down");
    r = g.take(0, 65488, st(0), 0);
    CHECK(!r.ok && r.invalid, "0 / nearly full (seen on the CoreS3) is an overload");
    // Real darkness from bright light: confirmed at 96x, within 6 readings.
    g = LightGain();
    int idx = 0, n = 0;
    for (; n < 20; n++) {
      r = g.take(0, 2, st(idx, idx == 1), idx);   // marked at 2x, as seen when covered after a lamp
      idx = r.next;
      if (r.ok) break;
    }
    CHECK(r.ok && r.lux < 1 && n == 5, "darkness after %d readings, ok %d", n + 1, r.ok);
    // Overload from 96x (covered, then a strong lamp), all marked: never dark, then bright.
    g = LightGain();
    idx = 5;
    for (n = 0; n < 20; n++) {
      r = g.take(65521, 65525, st(idx, true), idx);
      idx = r.next;
      if (r.ok) break;
    }
    CHECK(r.ok && r.lux == LightGain::MAX_LUX && idx == 0 && n <= 8, "overload: lux %.0f after %d, gain %d", r.lux, n, idx);
    // Marked readings and unmarked zeros mixed (as on the CoreS3): only ever very bright.
    for (int every = 2; every <= 4; every++) {
      g = LightGain();
      idx = 5;
      int bright = 0;
      for (n = 0; n < 200; n++) {
        const bool zero = n % every == 0 && idx < 5;
        r = zero ? g.take(0, 1, st(idx, n & 2), idx) : g.take(65525, 65527, st(idx, n & 1), idx);
        idx = r.next;
        if (r.ok) { bright++; CHECK(r.lux == LightGain::MAX_LUX, "overload read as %.1f lux", r.lux); }
      }
      CHECK(bright > 40, "mixed overload, a zero every %d: bright only %d times", every, bright);
    }
    // Dark after strong light, readings still marked: never "very bright", at any gain and level.
    for (int counts : {0, 2, 19, 100, 5000}) {
      g = LightGain();
      idx = 1;
      for (n = 0; n < 60; n++) {
        r = g.take(counts / 2, counts, st(idx, true), idx);
        idx = r.next;
        CHECK(!r.ok && r.invalid, "marked %d counts: ok %d, %.0f lux", counts, r.ok, r.lux);
      }
      r = g.take(0, 2, st(5), 5);
      CHECK(r.ok && r.lux < 1, "dark once no longer marked: ok %d, %.1f lux", r.ok, r.lux);
    }
    // Marked dark readings between overloads don't count as overloads either.
    g = LightGain();
    for (n = 0; n < 5; n++) CHECK(!g.take(65525, 65527, st(0, true), 0).ok, "overload %d", n + 1);
    for (n = 0; n < 5; n++) CHECK(!g.take(0, 2, st(5, true), 5).ok, "marked dark after overloads");
    // The start: at 96x the first reading is believed in the dark and in a lit room; one that is
    // left out still tells very bright from dark.
    CHECK(LightGain::START == LightGain::GAINS - 1, "starts at gain %d", LightGain::START);
    g = LightGain();
    r = g.take(60, 70, st(LightGain::START), LightGain::START);
    CHECK(r.ok && r.lux < 10, "dark cockpit, first reading: ok %d, %.1f lux", r.ok, r.lux);
    g = LightGain();
    r = g.take(967, 759, st(LightGain::START), LightGain::START);
    CHECK(r.ok && fabsf(r.lux - 55.8f) < 0.5f, "lit room, first reading: ok %d, %.1f lux", r.ok, r.lux);
    CHECK(LightGain::guess(65330, 65404) == LightGain::MAX_LUX && LightGain::guess(0, 65488) == LightGain::MAX_LUX
          && LightGain::guess(0, 2) == 0, "guess for a first reading that is left out");
    g = LightGain();
    r = g.take(5000, 2000, st(0), 0);
    CHECK(r.ok && r.lux < LightGain::MAX_LUX + 1 && r.lux > 1000, "valid again: %.0f lux", r.lux);
    r = g.take(65531, 26000, st(0, true), 0);
    CHECK(!r.ok, "one overload at 1x is left out, not bright");
    // A reading from before the gain change: no further step.
    r = g.take(50000, 100, st(5), 4);
    CHECK(r.ok && r.next == 4, "old gain's reading: gain %d, want 4", r.next);
    r = g.take(0, 0, st(5, true), 4);
    CHECK(!r.ok && r.next == 4, "old gain's invalid reading: gain %d, want 4", r.next);
    // Half wrapped readings from a flight in direct sun (LOG0036, 2026-12-24), not marked: left
    // out, gain down. The ordinary ones around them, and a finger on the sensor, still count.
    struct Seen { uint16_t ch0, ch1; uint8_t status; int gain; bool ok; };
    const Seen SUN[] = {
      {4499, 5784, 0x31, 3, true},   {4128, 18892, 0x31, 3, false}, {1448, 23301, 0x31, 3, false},
      {5392, 7638, 0x31, 3, true},   {0, 47346, 0xB5, 3, false},    {1628, 8774, 0x35, 3, false},
      {1388, 1783, 0x25, 2, true},   {23, 18858, 0x21, 2, false},   {235, 20216, 0x21, 2, false},
      {1430, 1641, 0x25, 2, true},   {2575, 6269, 0x25, 2, true},   {27931, 33046, 0x21, 2, true},
      {322, 1077, 0x15, 1, true},    {53, 178, 0x15, 1, true},      {24899, 9586, 0x01, 0, true},
    };
    g = LightGain();
    for (const Seen& s : SUN) {
      r = g.take(s.ch0, s.ch1, s.status, s.gain);
      CHECK(r.ok == s.ok && r.invalid == !s.ok, "%u / %u: ok %d", s.ch0, s.ch1, r.ok);
      if (!s.ok) CHECK(r.next == s.gain - 1, "%u / %u: gain %d", s.ch0, s.ch1, r.next);
    }
    CHECK(LightGain::guess(23, 18858) == LightGain::MAX_LUX, "guess for a half wrapped first reading");
    // Half wrapped for good: very bright, never dark.
    g = LightGain();
    idx = 2;
    for (n = 0; n < 20; n++) {
      r = g.take(23, 18858, st(idx), idx);
      idx = r.next;
      if (r.ok) break;
    }
    CHECK(r.ok && r.lux == LightGain::MAX_LUX && n == LightGain::OVERLOAD_MAX - 1, "half wrapped: %.0f lux after %d", r.lux, n + 1);
    // A steady infrared source (ch1 = 10 x ch0) is read once the gain is down, and then stays read.
    g = LightGain();
    idx = LightGain::START;
    int read = 0;
    for (n = 0; n < 40; n++) {
      const float x = LightGain::times(idx);
      r = g.take(uint16_t(5 * x), uint16_t(50 * x), st(idx), idx);   // below 5000 at 96x: read at once
      if (r.ok) read++;
      idx = r.next;
    }
    CHECK(read == 40, "weak infrared source: read %d of 40", read);
    g = LightGain();
    idx = 3;
    read = 0;
    for (n = 0; n < 40; n++) {
      const float x = LightGain::times(idx);
      r = g.take(uint16_t(100 * x), uint16_t(1000 * x), st(idx), idx);
      if (r.ok) { read++; CHECK(r.lux < 1000, "infrared source read as %.0f lux", r.lux); }
      idx = r.next;
    }
    CHECK(read >= 38, "infrared source: read %d of 40", read);
    r = g.take(10, 10, 0x40, 2);
    CHECK(!r.ok && r.next == 2, "reserved gain code");
  }

  if (failures) { printf("%d failure(s)\n", failures); return 1; }
  printf("BrightnessCalc / BacklightMap: all tests passed\n");
  return 0;
}
