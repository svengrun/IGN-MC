// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// ConfigPoller, EmagIgnition and StoredCheck against two fake P-Mags, with a simulated
// clock (no Arduino needed):
//   c++ -std=c++17 -Ilib/Emag/test/stub -Ilib/Emag/src lib/Emag/test/poller_test.cpp \
//     lib/Emag/src/*.cpp -o /tmp/poller_test && /tmp/poller_test
#include <Arduino.h>
#include <Preferences.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include "ConfigPoller.h"
#include "StoredCheck.h"

uint32_t simMs = 1000;

#define CHECK(x) do { if (!(x)) { printf("line %d: %s (at %u ms, \"%s\")\n", __LINE__, #x, simMs, \
                                         poller ? poller->writeMessage() : ""); exit(1); } } while (0)

struct FakePMag {
  Rs232Port port;
  std::map<char, int> flash{{'c', 0}, {'n', 20}, {'m', 11}, {'d', 0}, {'t', 2}, {'l', 3}, {'u', 41}, {'p', 0x50}};
  std::map<char, int> ram = flash;
  int rpm = 0;
  bool on = true, stream = false;
  uint32_t nextFrame = 0;
  std::vector<std::string> sent;              // commands received, in order
  std::function<bool(const std::string&)> lose;     // true: no reply to this one
  std::function<int(char, int)> damage;       // changes a reply's value
  std::vector<std::pair<uint32_t, std::string>> out;

  void power(bool x) { on = x; stream = false; if (x) ram = flash; }
  void run() {
    size_t cr;
    while ((cr = port.tx.find('\r')) != std::string::npos) {
      std::string c = port.tx.substr(0, cr);
      port.tx.erase(0, cr + 1);
      if (!c.empty() && on) command(c);
    }
    if (on && stream && (int32_t)(simMs - nextFrame) >= 0) {
      char b[32];
      snprintf(b, sizeof(b), "=%04X0F00008C141718\r", rpm);
      out.push_back({simMs, b});
      nextFrame = simMs + 1000;
    }
    for (size_t i = 0; i < out.size();)
      if ((int32_t)(simMs - out[i].first) >= 0) {
        for (char ch : out[i].second) port.rx.push_back(ch);
        out.erase(out.begin() + i);
      } else i++;
  }
  void command(const std::string& c) {
    sent.push_back(c);
    if (c == "/I1") { stream = true; nextFrame = simMs + 400; }
    if (c == "/I0") stream = false;
    const char k = c.size() > 1 ? c[1] : 0;
    if (lose && lose(c)) return;
    std::string r = c + "\r";
    if (k >= 'a' && ram.count(k)) {
      char b[8];
      snprintf(b, sizeof(b), "%c%02X\r", k, (damage ? damage(k, ram[k]) : ram[k]) & 0xFF);
      r = b + r;
    } else if (k == 'W') {
      flash = ram;
    } else if (strchr("CNMDTL", k) && k) {
      int v = atoi(c.c_str() + 2);
      if (k == 'C' && v < 0) v += 255;         // one's complement
      ram[(char)(k + 32)] = v;
    }
    out.push_back({simMs + 70, r});
  }
  int count(const char* c) const { int n = 0; for (auto& s : sent) n += s == c; return n; }
};

FakePMag mag[2];
EmagIgnition ign[2] = {EmagIgnition(mag[0].port), EmagIgnition(mag[1].port)};
ConfigPoller* poller = nullptr;
StoredCheck* stored = nullptr;
bool usePoller = true;

void pass() { simMs++; mag[0].run(); mag[1].run(); }
void delay(uint32_t ms) { while (ms--) pass(); }
void loopFor(uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { pass(); if (usePoller) { stored->update(); poller->update(); } }
}
bool until(std::function<bool()> f, uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { if (f()) return true; loopFor(1); }
  return f();
}
void boot() {           // power-up with the Config page shown
  delete poller; delete stored;
  poller = new ConfigPoller(ign[0], ign[1]);
  stored = new StoredCheck();
  stored->begin(*poller, "test", nullptr, nullptr);
  for (FakePMag& m : mag) { m.sent.clear(); m.lose = nullptr; m.damage = nullptr; m.rpm = 0; m.power(true); }
  poller->start();
}
bool bothWritable() { return poller->writable(0) && poller->writable(1); }
bool ended() { return !poller->writing(); }
using WS = ConfigPoller::WriteState;
using SR = StoredCheck::Result;

int main() {
  const char* why = "";
  const ConfigPoller::Settings a = {-3, 21, 11, 0, 2}, b = {0, 22, 11, 0, 2};

  // Plain write of both sides
  boot();
  CHECK(until(bothWritable, 6000));
  CHECK(poller->write(&a, &a, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done);
  CHECK(mag[0].flash['n'] == 21 && mag[1].flash['c'] == 0xFC && !poller->incomplete());
  CHECK(mag[0].count("/I1") == 0);            // settings only, no stream

  // Next power-up: as written. One damaged reply at first is not a difference.
  for (int damaged = 0; damaged < 2; damaged++) {
    boot();
    int n = damaged;
    mag[0].damage = [&](char k, int v) { return k == 'n' && n-- > 0 ? v + 1 : v; };
    CHECK(until([] { return stored->result(0) == SR::Same && stored->result(1) == SR::Same; }, 10000));
  }
  // A real difference is found, with the second reading
  mag[1].flash['n'] = 25;
  boot();
  CHECK(until([] { return stored->result(1) == SR::Differs; }, 10000));
  CHECK(stored->result(0) == SR::Same && stored->diffMask(1) == 1 << ConfigPoller::MAX_ADV);

  // A damaged LED mode reply is never written: the side waits for two equal readings
  boot();
  int once = 1;
  mag[0].damage = [&](char k, int v) { return k == 'l' && once-- > 0 ? 1 : v; };
  CHECK(until(bothWritable, 16000) && poller->raw(0, ConfigPoller::LED) == 3);

  // Done with the last /W: nothing is read before that, and both sides stay live with their
  // values (the left wasn't asked for anything while the right was written)
  boot();
  CHECK(until(bothWritable, 6000));
  CHECK(poller->write(&b, &b, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done);
  CHECK(mag[0].flash['n'] == 22 && mag[1].flash['n'] == 22 && mag[1].sent.back() == "/W");
  for (int i = 0; i < 5000; i++) {
    loopFor(1);
    CHECK(poller->live(0) && poller->live(1) && poller->have(0, ConfigPoller::MAX_ADV));
  }

  // Lost and damaged read-backs before /W are asked again; a lost /W echo too
  boot();
  CHECK(until(bothWritable, 6000));
  CHECK(poller->write(&a, &a, &why));
  int bad = 2, lost = 2;
  mag[0].damage = [&](char k, int v) { return k == 'n' && bad-- > 0 ? v + 1 : v; };
  mag[1].lose = [&](const std::string& c) { return c == "/W" && lost-- > 0; };
  CHECK(until(ended, 20000) && poller->writeState() == WS::Done && bad < 1 && lost < 1);
  CHECK(mag[0].flash['n'] == 21 && mag[1].flash['n'] == 21 && !poller->incomplete());

  // /W never confirmed: the first side's, then the second's
  for (int side = 0; side < 2; side++) {
    boot();
    CHECK(until(bothWritable, 6000));
    mag[side].lose = [](const std::string& c) { return c == "/W"; };
    CHECK(poller->write(&b, &b, &why));
    CHECK(until(ended, 20000) && poller->writeState() == WS::Failed && poller->toStore(1));
    CHECK(poller->toStore(0) == (side == 0) && mag[side].count("/W") == ConfigPoller::WRITE_TRIES);
    CHECK(!strcmp(poller->writeMessage(), side ? "Right /W not confirmed: left stored, right may not be stored"
                                               : "Left /W not confirmed: left may not be stored, right not written"));
  }

  // A damaged LED mode reply on the open page: writable again after seconds, not 10
  boot();
  CHECK(until(bothWritable, 6000));
  int ledBad = 1;
  mag[0].damage = [&](char k, int v) { return k == 'l' && ledBad-- > 0 ? 1 : v; };
  CHECK(until([] { return !poller->writable(0); }, 14000));
  CHECK(until(bothWritable, 6000));

  // Ignition restarted in the middle of its write: never a mix of old and new values
  for (const char* after : {"/M", "/N", "/C", "/D", "/L", "/T"}) {
    boot();
    CHECK(until(bothWritable, 6000));
    for (FakePMag& m : mag) { m.ram = m.flash; m.ram['n'] = m.flash['n'] = 20; m.ram['m'] = m.flash['m'] = 9; m.sent.clear(); }
    CHECK(poller->write(&b, nullptr, &why));
    CHECK(until([&] { for (auto& c : mag[0].sent) if (c.compare(0, 2, after) == 0) return true; return false; }, 8000));
    mag[0].power(false);
    loopFor(300);
    mag[0].power(true);
    CHECK(until(ended, 20000));
    const bool stored = mag[0].flash['n'] == 22 && mag[0].flash['m'] == 11, old = mag[0].flash['n'] == 20 && mag[0].flash['m'] == 9;
    CHECK(stored || old);
    CHECK(stored == (poller->writeState() == WS::Done) && stored != poller->incomplete());
  }

  // Ignition switched off and on: the old values don't come back with the first reply
  boot();
  CHECK(until(bothWritable, 6000));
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
  CHECK(bothWritable());

  // What a stopped write leaves behind, and how long that is remembered
  auto fresh = [&] {
    boot();
    CHECK(until(bothWritable, 6000));
    for (FakePMag& m : mag) { m.ram = m.flash; m.ram['n'] = m.flash['n'] = 20; m.sent.clear(); }
  };
  auto reopen = [&] { poller->start(); CHECK(until(bothWritable, 6000)); };
  fresh();                                    // page left before the first value
  CHECK(poller->write(&b, &b, &why));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored, right not written") && poller->incomplete());
  fresh();                                    // page left with the left's values sent
  CHECK(poller->write(&b, &b, &why));
  CHECK(until([] { return mag[0].ram['n'] == 22; }, 8000));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored"));
  CHECK(poller->incomplete() && mag[0].count("/W") == 0);
  reopen();                                   // tried again, stopped at once
  CHECK(poller->write(&b, &b, &why));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left not stored") && poller->incomplete());
  reopen();                                   // the right side alone doesn't settle the left
  CHECK(poller->write(nullptr, &b, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && poller->incomplete());
  CHECK(poller->write(&b, nullptr, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && !poller->incomplete());
  fresh();                                    // page left between the two sides
  CHECK(poller->write(&b, &b, &why));
  CHECK(until([] { return mag[1].count("/*") > 0; }, 12000));
  poller->stop();
  CHECK(strstr(poller->writeMessage(), "left stored, right not stored") && poller->incomplete());
  reopen();                                   // nor does the left side alone settle the right
  CHECK(poller->write(&b, nullptr, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Done && poller->incomplete());
  CHECK(until(bothWritable, 6000));
  CHECK(poller->write(&b, &b, &why));
  CHECK(until(ended, 15000) && !poller->incomplete());
  fresh();                                    // a value never read back right
  mag[0].damage = [](char k, int v) { return k == 'd' ? v + 1 : v; };
  CHECK(poller->write(&b, &b, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Failed && poller->incomplete());

  // Values that were never stored can't become the reference
  mag[0].flash['n'] = 25;
  boot();
  CHECK(until([] { return stored->result(0) == SR::Differs; }, 10000));
  CHECK(until(bothWritable, 6000));
  mag[0].damage = [](char k, int v) { return k == 'd' ? v + 1 : v; };
  CHECK(poller->write(&b, nullptr, &why));
  CHECK(until(ended, 15000) && poller->writeState() == WS::Failed && poller->toStore(0));
  mag[0].damage = nullptr;
  CHECK(until([] { return poller->writable(0); }, 14000));
  CHECK(!stored->accept(0, 0, &why) && strstr(why, "not stored"));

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
