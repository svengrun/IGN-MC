// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// ConfigPoller and EmagIgnition against two fake P-Mags, with a simulated
// clock (no Arduino needed):
//   c++ -std=c++17 -Ilib/Emag/test/stub -Ilib/Emag/src lib/Emag/test/poller_test.cpp \
//     lib/Emag/src/*.cpp -o /tmp/poller_test && /tmp/poller_test
#include <Arduino.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include "ConfigPoller.h"
#include "FakePMag.h"

uint32_t simMs = 1000;

#define CHECK(x) do { if (!(x)) { printf("line %d: %s (at %u ms, \"%s\")\n", __LINE__, #x, simMs, \
                                         poller ? poller->writeMessage() : ""); exit(1); } } while (0)

FakePMag mag[2];
EmagIgnition ign[2] = {EmagIgnition(mag[0].port), EmagIgnition(mag[1].port)};
ConfigPoller* poller = nullptr;
bool usePoller = true;

void pass() { simMs++; mag[0].run(); mag[1].run(); }
void delay(uint32_t ms) { while (ms--) pass(); }
void loopFor(uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { pass(); if (usePoller) poller->update(); }
}
bool until(std::function<bool()> f, uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { if (f()) return true; loopFor(1); }
  return f();
}
void boot() {           // power-up with the Config page shown
  delete poller;
  poller = new ConfigPoller(ign[0], ign[1]);
  for (FakePMag& m : mag) { m.sent.clear(); m.lose = nullptr; m.damage = nullptr; m.rpm = 0; m.power(true); }
  poller->start();
}
bool bothRead() { return poller->complete(0) && poller->complete(1); }
bool left() { return poller->toStore(0) || poller->toStore(1); }
bool ended() { return !poller->writing(); }
using WS = ConfigPoller::WriteState;

int main() {
  const char* why = "";
  const ConfigPoller::Settings a = {-3, 21, 11, 0, 2}, b = {0, 22, 11, 0, 2};

  // Plain write of both sides
  boot();
  CHECK(until(bothRead, 6000));
  CHECK(poller->write(a, 3, 3, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done);
  CHECK(mag[0].flash['n'] == 21 && mag[1].flash['c'] == 0xFC && !left());
  CHECK(mag[0].count("/I1") == 0);            // settings only, no stream

  // A damaged LED mode reply never counts: the side waits for two equal readings
  boot();
  int once = 1;
  mag[0].damage = [&](char k, int v) { return k == 'l' && once-- > 0 ? 1 : v; };
  CHECK(until(bothRead, 16000) && poller->raw(0, ConfigPoller::LED) == 3);

  // Done with the last /W: nothing is read before that, and both sides stay live with their
  // values (the left wasn't asked for anything while the right was written)
  boot();
  CHECK(until(bothRead, 6000));
  CHECK(poller->write(b, 3, 3, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done);
  CHECK(mag[0].flash['n'] == 22 && mag[1].flash['n'] == 22 && mag[1].sent.back() == "/W");
  for (int i = 0; i < 5000; i++) {
    loopFor(1);
    CHECK(poller->live(0) && poller->live(1) && poller->have(0, ConfigPoller::MAX_ADV));
  }

  // Lost and damaged read-backs before /W are asked again; a lost /W echo too
  boot();
  CHECK(until(bothRead, 6000));
  CHECK(poller->write(a, 3, 3, &why));
  int bad = 2, lost = 2;
  mag[0].damage = [&](char k, int v) { return k == 'n' && bad-- > 0 ? v + 1 : v; };
  mag[1].lose = [&](const std::string& c) { return c == "/W" && lost-- > 0; };
  CHECK(until(ended, 20000) && poller->writeState() == WS::Done && bad < 1 && lost < 1);
  CHECK(mag[0].flash['n'] == 21 && mag[1].flash['n'] == 21 && !left());

  // /W never confirmed: the first side's, then the second's
  for (int side = 0; side < 2; side++) {
    boot();
    CHECK(until(bothRead, 6000));
    mag[side].lose = [](const std::string& c) { return c == "/W"; };
    CHECK(poller->write(b, 3, 3, &why));
    CHECK(until(ended, 20000) && poller->writeState() == WS::Failed && poller->toStore(1));
    CHECK(poller->toStore(0) == (side == 0) && mag[side].count("/W") == ConfigPoller::WRITE_TRIES);
    CHECK(!strcmp(poller->writeMessage(), side ? "Right /W not confirmed: left stored, right may not be stored"
                                               : "Left /W not confirmed: left may not be stored, right not written"));
  }

  // A damaged LED mode reply on the open page: complete again after seconds, not 10
  boot();
  CHECK(until(bothRead, 6000));
  int ledBad = 1;
  mag[0].damage = [&](char k, int v) { return k == 'l' && ledBad-- > 0 ? 1 : v; };
  CHECK(until([] { return !poller->complete(0); }, 14000));
  CHECK(until(bothRead, 6000));

  // Any damaged setting: not complete until read twice the same again, so it never becomes BASE
  for (const char k : {'c', 'n', 'm', 'd', 't'}) {
    boot();
    int first = 1;                            // the very first reading
    mag[0].damage = [&](char l, int v) { return l == k && first-- > 0 ? v ^ 1 : v; };
    CHECK(until(bothRead, 8000));
    ConfigPoller::Settings s;
    CHECK(first < 1 && poller->settings(0, s) && s.maxAdv == mag[0].ram['n'] && s.maxRpm == mag[0].ram['m'] &&
          s.delay == mag[0].ram['d'] && s.ppr == mag[0].ram['t'] && s.shift == Emag::shiftSteps(mag[0].ram['c']));
    int later = 1;                            // and one on the open page
    mag[0].damage = [&](char l, int v) { return l == k && later-- > 0 ? v ^ 1 : v; };
    CHECK(until([] { return !poller->complete(0); }, 14000) && later < 1);
    CHECK(until(bothRead, 6000));
  }
  // What is written is what was asked for, LED mode too, whatever the side runs or was read as
  boot();
  mag[0].ram['l'] = mag[0].flash['l'] = 1;
  CHECK(until([] { return poller->live(0) && poller->live(1); }, 6000));
  CHECK(poller->write(a, 2, 3, &why) && until(ended, 15000) && poller->writeState() == WS::Done);
  for (FakePMag& m : mag) CHECK(m.flash['l'] == 2 && m.flash['n'] == 21 && m.flash['d'] == 0);
  CHECK(!poller->write(a, 4, 3, &why) && !poller->write(a, 3, 0, &why) && !poller->write(a, 3, 4, &why));
  mag[1].power(false);                        // a side that doesn't answer: nothing is sent at all
  loopFor(4000);
  const int sets = mag[0].count("/W");
  CHECK(!poller->write(a, 3, 3, &why) && strstr(why, "Right ignition not answering"));
  CHECK(poller->write(a, 3, 1, &why) && until(ended, 15000) && mag[0].count("/W") == sets + 1 && !left());
  mag[1].power(true);

  // Ignition restarted in the middle of its write: never a mix of old and new values
  for (const char* after : {"/M", "/N", "/C", "/D", "/L", "/T"}) {
    boot();
    CHECK(until(bothRead, 6000));
    for (FakePMag& m : mag) { m.ram = m.flash; m.ram['n'] = m.flash['n'] = 20; m.ram['m'] = m.flash['m'] = 9; m.sent.clear(); }
    CHECK(poller->write(b, 3, 1, &why));
    CHECK(until([&] { for (auto& c : mag[0].sent) if (c.compare(0, 2, after) == 0) return true; return false; }, 8000));
    mag[0].power(false);
    loopFor(300);
    mag[0].power(true);
    CHECK(until(ended, 20000));
    const bool stored = mag[0].flash['n'] == 22 && mag[0].flash['m'] == 11, old = mag[0].flash['n'] == 20 && mag[0].flash['m'] == 9;
    CHECK(stored || old);
    CHECK(stored == (poller->writeState() == WS::Done) && stored != left());
  }

  // Ignition switched off and on: the old values don't come back with the first reply
  boot();
  CHECK(until(bothRead, 6000));
  mag[0].ram['n'] = 30;                       // changed, not stored
  CHECK(until([] { return poller->raw(0, ConfigPoller::MAX_ADV) == 30; }, 14000));
  mag[0].power(false);
  loopFor(5000);
  CHECK(!poller->live(0) && !poller->have(0, ConfigPoller::MAX_ADV));
  mag[0].power(true);
  CHECK(until([] { return poller->live(0); }, 5000));
  for (int i = 0; i < 6000; i++) {
    loopFor(1);
    CHECK(!poller->have(0, ConfigPoller::MAX_ADV) || poller->raw(0, ConfigPoller::MAX_ADV) == mag[0].flash['n']);
  }
  CHECK(bothRead());

  // What a stopped write leaves behind, and how long that is remembered
  auto fresh = [&] {
    boot();
    CHECK(until(bothRead, 6000));
    for (FakePMag& m : mag) { m.ram = m.flash; m.ram['n'] = m.flash['n'] = 20; m.sent.clear(); }
  };
  auto reopen = [&] { poller->start(); CHECK(until(bothRead, 6000)); };
  fresh();                                    // page left before the first value
  CHECK(poller->write(b, 3, 3, &why));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored, right not written") && left());
  fresh();                                    // page left with the left's values sent
  CHECK(poller->write(b, 3, 3, &why));
  CHECK(until([] { return mag[0].ram['n'] == 22; }, 8000));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored"));
  CHECK(left() && mag[0].count("/W") == 0);
  reopen();                                   // tried again, stopped at once
  CHECK(poller->write(b, 3, 3, &why));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored") && left());
  reopen();                                   // the right side alone doesn't settle the left
  CHECK(poller->write(b, 3, 2, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && left());
  CHECK(poller->write(b, 3, 1, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && !left());
  fresh();                                    // page left between the two sides
  CHECK(poller->write(b, 3, 3, &why));
  CHECK(until([] { return mag[1].count("/*") > 0; }, 12000));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left stored, right not stored") && left());
  reopen();                                   // nor does the left side alone settle the right
  CHECK(poller->write(b, 3, 1, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && left());
  CHECK(until(bothRead, 6000));
  CHECK(poller->write(b, 3, 3, &why));
  CHECK(until(ended, 15000) && !left());
  fresh();                                    // a value never read back right
  mag[0].damage = [](char k, int v) { return k == 'd' ? v + 1 : v; };
  CHECK(poller->write(b, 3, 3, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Failed && left());

  // Streams: frames waiting after a held-up loop() count, and restarts keep their distance
  poller->stop();
  usePoller = false;
  for (int i = 0; i < 2; i++) { mag[i].power(true); ign[i].port().flushInput(); ign[i].setStreamMode(Emag::StreamMode::Hex); }
  auto polls = [](uint32_t ms) { for (const uint32_t t = simMs; simMs - t < ms;) { pass(); for (auto& x : ign) while (x.poll() != EmagIgnition::Event::None) {} } };
  polls(3000);
  delay(6000);                                // loop() held
  const uint32_t before = ign[0].streamRestarts() + ign[1].streamRestarts();
  polls(2000);
  CHECK(ign[0].streamRestarts() + ign[1].streamRestarts() == before);
  mag[0].power(false); mag[1].power(false);
  uint32_t at[2] = {0, 0}, seen[2] = {ign[0].streamRestarts(), ign[1].streamRestarts()};
  for (int i = 0; i < 10000; i++) {
    polls(1);
    for (int s = 0; s < 2; s++)
      if (ign[s].streamRestarts() != seen[s]) { seen[s] = ign[s].streamRestarts(); at[s] = simMs;
        CHECK(!at[!s] || at[s] - at[!s] >= 600); }
  }
  CHECK(at[0] && at[1]);
  printf("poller: all tests passed\n");
}
