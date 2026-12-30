// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Host test for EmagProtocol (no Arduino needed):
//   c++ -std=c++17 -Ilib/Emag/src lib/Emag/test/host_test.cpp lib/Emag/src/EmagProtocol.cpp -o /tmp/emag_test && /tmp/emag_test
#include "CoilWatch.h"
#include "EmagProtocol.h"
#include "RpmFilter.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace Emag;

static bool is(const Command& c, const char* s) {
  return c.len == strlen(s) && memcmp(c.text, s, c.len) == 0;
}

static Parser::Event feedAll(Parser& p, const char* s, size_t n) {
  Parser::Event e = Parser::Event::None;
  for (size_t i = 0; i < n; i++) {
    auto r = p.feed((uint8_t)s[i]);
    if (r != Parser::Event::None) e = r;
  }
  return e;
}
static Parser::Event feedStr(Parser& p, const char* s) { return feedAll(p, s, strlen(s)); }

int main() {
  // Commands
  assert(is(bypassSetup(), "/*\r"));
  assert(is(fullConfig(), "/F\r"));
  assert(is(streamMode(StreamMode::Hex), "/I1\r"));
  assert(is(streamMode(StreamMode::Off), "/I0\r"));
  assert(is(constellationShiftEnable(true), "/J0\r"));
  assert(is(constellationShift(-3), "/C-3\r"));
  assert(is(constellationShift(4), "/C4\r"));      // no "+"
  assert(is(constellationShift(0), "/C0\r"));
  assert(is(constellationShift(-20), "/C-9\r"));
  assert(is(maxRpmIndex(14), "/M14\r"));          // plain CR
  assert(is(maxRpmIndex(14, true), "/M14\n\r"));   // with lineFeed: LF before CR
  assert(is(cycleDelay(3), "/D3\r"));
  assert(is(ledMode(LedMode::PositionSensor), "/L3\r"));
  assert(is(maxAdvance(14), "/N14\r"));
  assert(is(maxAdvance(29), "/N29\r"));
  assert(is(request(Request::PMagVolts), "/w\r"));
  assert(is(resetIndexZero(), "/PZ\r"));
  assert(is(advanceUp(), "/S+\r"));
  assert(is(tachPpr(7), "/T2\r"));
  assert(is(watchdogTest(), "/Z\r"));
  assert(is(mapCalibrationSet(), "/G\r"));
  assert(is(command("A1"), "/A1\r"));

  // Replies
  char l; uint8_t v;
  assert(parseReply("n14", l, v) && l == 'n' && v == 0x14);
  // Shift
  // One's complement, as real P-Mags store it.
  assert(parseReply("\r\ncFC", l, v) && l == 'c' && shiftSteps(v) == -3);
  assert(parseReply("cFC\r", l, v) && shiftSteps(v) == -3);   // CR-only line end
  assert(shiftSteps(0xFE) == -1 && shiftSteps(0xFD) == -2 && shiftSteps(0xF6) == -9);
  assert(shiftSteps(0xFF) == 0 && shiftSteps(0x00) == 0 && shiftSteps(0x03) == 3 && shiftSteps(0x09) == 9);
  assert(shiftRaw(-3) == 0xFC && shiftRaw(-1) == 0xFE && shiftRaw(-9) == 0xF6 && shiftRaw(0) == 0);
  for (int s = -9; s <= 9; s++) assert(shiftSteps(shiftRaw((int8_t)s)) == s);
  assert(parseReply("m0E", l, v) && rpmLimit(v) == 3584);
  assert(!parseReply("/W", l, v));
  // Only a whole reply counts: 2 hex digits, or 4 for "p", then the end of the line.
  assert(parseReply("pBD00", l, v) && l == 'p' && v == 0xBD);
  assert(parseReply("n14 \r", l, v) && v == 0x14);
  assert(!parseReply("dead", l, v));
  assert(!parseReply("cafe", l, v));
  assert(!parseReply("n14x", l, v));
  assert(!parseReply("pBD00F", l, v));
  assert(parseReply("n14/n", l, v) && v == 0x14);   // echo run on without its CR
  assert(!parseReply("n1", l, v));
  assert(!parseReply("/N14", l, v));                // a command line is not a reply
  assert(parseReply("w8C", l, v) && pMagVolts(v) > 14.49f && pMagVolts(v) < 14.51f);
  assert(parseReply("p00", l, v) && propAngleDeg(v) == 0.0f);

  Parser p;
  // Reply lines come out as Line events
  assert(feedStr(p, "n14\r\n") == Parser::Event::Line && strcmp(p.line(), "n14") == 0);

  // Full 9-byte hex frame, with and without spaces
  assert(feedStr(p, "=0A 8C 1E 64 01 0F 2A 05 06\r\n") == Parser::Event::Frame);
  assert(p.frame().hasCoils() && p.frame().rpm == 0x0A8C && p.frame().temp == 0x2A && p.frame().coil2 == 6);
  assert(p.frame().targetAdvance == 0x1E && p.frame().byte3 == 0x64);
  assert(p.frame().pMagVolts() > 1.99f && p.frame().pMagVolts() < 2.01f);   // 0x0F / 10 + 0.5
  assert(feedStr(p, "=0a8c1e64010f2a0506\r") == Parser::Event::Frame);

  // 3-byte "=RRRRAA" frame
  assert(feedStr(p, "=0A2B0F\r") == Parser::Event::Frame);
  assert(p.frame().count == 3 && p.frame().rpm == 0x0A2B && p.frame().targetAdvance == 0x0F);
  assert(p.frame().targetAdvanceDeg() > 20.99f && p.frame().targetAdvanceDeg() < 21.01f);

  // Lines from a live P-Mag (firmware 41): replies, a command echo, a running frame
  assert(parseReply("u29", l, v) && l == 'u' && v == 41);
  assert(parseReply("pBD00", l, v) && l == 'p' && v == 0xBD);   // 4 hex digits, first byte used
  assert(feedStr(p, "/u\r") == Parser::Event::Line && !parseReply(p.line(), l, v));   // echo
  assert(feedStr(p, "=04A410000086141719\r\n") == Parser::Event::Frame);
  assert(p.frame().hasCoils() && p.frame().rpm == 1188 && p.frame().targetAdvance == 0x10);
  assert(p.frame().byte3 == 0 && p.frame().mode == 0 && p.frame().volt == 0x86 && p.frame().pMagVolts() > 13.89f && p.frame().pMagVolts() < 13.91f && p.frame().temp == 0x14);
  assert(p.frame().coil1 == 0x17 && p.frame().coil2 == 0x19);

  // Short form: 7 bytes, no coil data
  assert(feedStr(p, "=0A8C0E0F00820F\r\n") == Parser::Event::Frame);
  assert(p.frame().count == 7 && !p.frame().hasCoils() && p.frame().temp == 0x0F);
  // Lines that are neither replies nor frames are plain lines
  assert(feedStr(p, "/N14\r") == Parser::Event::Line && strcmp(p.line(), "/N14") == 0);

  // Frames without CR are closed by the next '='
  assert(feedStr(p, "=0BB80E=") == Parser::Event::Frame && p.frame().rpm == 3000);
  p.reset();
  // Characters lost: 8 or 5 bytes (everything after the gap shifted). Or an impossible rpm.
  assert(feedStr(p, "=FF0D0A0088141718\r") == Parser::Event::Line);
  assert(feedStr(p, "=0BB80E0F00\r") == Parser::Event::Line);
  assert(feedStr(p, "=FF0D0A008814171819\r") == Parser::Event::Line);

  // Too short is not a frame
  assert(feedStr(p, "=0A8C\r") == Parser::Event::Line && strcmp(p.line(), "=0A8C") == 0);

  // '-' is text unless binary is enabled
  assert(feedStr(p, "-1\r") == Parser::Event::Line && strcmp(p.line(), "-1") == 0);
  p.setBinary(true);
  const uint8_t bin[] = {'-', 0x0D, 0x0A, 0x20, 0x10, 0x00, 0x0D, 0x19, 0x03, 0x04, '\r'};  // CR/LF inside data
  assert(feedAll(p, (const char*)bin, sizeof bin) == Parser::Event::Frame);
  assert(p.frame().rpm == 0x0D0A && p.frame().volt == 0x0D && p.frame().coil2 == 4);
  const uint8_t binBad[] = {'-', 1, 2, 3, 4, 5, 6, 7, 8, 9, 'X'};
  assert(feedAll(p, (const char*)binBad, sizeof binBad) == Parser::Event::None);
  assert(feedStr(p, "=0A 8C 1E 64 01 0F 2A 05 06\r") == Parser::Event::Frame);   // resyncs

  // Rpm filter: wrong single values stay out, real changes come through
  {
    auto run = [](std::initializer_list<int> in, std::initializer_list<int> want) {
      RpmFilter r;
      uint32_t ms = 1000;
      auto w = want.begin();
      for (int v : in) { const int got = r.add((uint16_t)v, ms += 1000); assert(got == *w++); (void)got; }
    };
    run({2555, 2304, 2561, 2304, 2562, 2816, 2558}, {2555, 2555, 2561, 2561, 2562, 2562, 2558});
    run({1275, 1024, 1281}, {1275, 1275, 1281});
    run({2400, 2100, 1800, 1500, 1480}, {2400, 2400, 1800, 1500, 1480});   // throttle closed
    run({1000, 1300, 1700, 2100}, {1000, 1000, 1700, 2100});
    run({0, 800, 820, 0}, {0, 800, 820, 0});                                // start and stop at once
    RpmFilter r;
    r.add(2000, 1000);
    assert(r.add(1200, 5000) == 1200);                                      // after a gap
  }

  // Coil watch: frozen after 30 equal frames, ended by any change
  {
    CoilWatch w;
    uint32_t ms = 0;
    auto feed = [&](int n, int c1, int c2, int rpm = 2400, bool off = false, uint32_t step = 1000) {
      for (int i = 0; i < n; i++) w.add((uint8_t)c1, (uint8_t)c2, (uint16_t)rpm, off, ms += step);
      return w.frozen();
    };
    for (int i = 0; i < 100; i++) assert(!feed(9, 0x28 + i % 2, 0x2A));     // healthy: at most 9 the same
    assert(!feed(29, 0x20, 0x2A) && feed(1, 0x20, 0x2A));
    assert(w.sinceMs() == ms - 29000 && w.coil1() == 0x20 && w.coil2() == 0x2A);
    assert(feed(3, 0x20, 0x2A, 0) && feed(3, 0x20, 0x2A, 1100, true));      // stop, mag check: still the old values
    ms += 60000;
    assert(feed(1, 0x20, 0x2A));                                            // and after a gap
    assert(!feed(1, 0x20, 0x2B));                                           // one byte is enough to end it
    assert(!feed(200, 0x22, 0x22, 0));                                      // engine stopped
    assert(!feed(29, 0x22, 0x22));                                          // not counted from before the start
    assert(!feed(1, 0x22, 0x22, 0) && !feed(29, 0x22, 0x22));               // a stop starts over
    assert(!feed(20, 0x23, 0x24, 1900, true) && !feed(29, 0x23, 0x24) && feed(1, 0x23, 0x24));   // off frames don't count
    assert(w.sinceMs() == ms - 49000);                                      // but the values are that old
    assert(!feed(200, 0, 0));                                               // no coil current is a reading
    assert(!feed(20, 5, 6));
    ms += 5000;
    assert(!feed(29, 5, 6) && feed(1, 5, 6));                               // a gap starts the count over
    assert(!feed(120, 7, 8, 2400, false, 200) && feed(10, 7, 8, 2400, false, 200));   // 5 frames/s: 25 s at least
    ms = 0xFFFFFFFFu - 15000;                                               // millis() wrap
    assert(!feed(29, 9, 9) && feed(1, 9, 9));
  }

  printf("all tests passed\n");
}
