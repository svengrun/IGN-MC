// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// PresetSwitch against two fake P-Mags with a simulated clock, with every kind of failure
// halfway. After every single command the test checks that nothing but the allowed
// commands was sent (never "/W") and that the timing was never above both sets.
//   c++ -std=c++17 -Ilib/Emag/test/stub -Ilib/Emag/src lib/Emag/test/switch_test.cpp \
//     lib/Emag/src/*.cpp -o /tmp/switch_test && /tmp/switch_test
#include <Arduino.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "FakePMag.h"
#include "PresetSwitch.h"

uint32_t simMs = 1000;
FakePMag mag[2];
EmagIgnition* ign[2] = {};
PresetSwitch* sw = nullptr;
using PS = PresetSwitch;
using T = PS::Timing;

#define CHECK(x) do { if (!(x)) { printf("line %d: %s (at %u ms, \"%s\")\n", __LINE__, #x, simMs, \
                                         sw ? sw->message() : ""); exit(1); } } while (0)

const T BASE_T = {20, 0}, P1 = {18, 2}, P2 = {22, -3};
int limitAdv = 0, limitShift = 0, limitSum = 0;    // highest allowed on the way
size_t seen[2] = {0, 0};
uint32_t lastSet[2] = {0, 0}, firstSet[2] = {0, 0};   // /N or /C
uint32_t lastCmd[2] = {0, 0}, firstCmd[2] = {0, 0};   // any command
T ramOf(int s) { return {(uint8_t)mag[s].ram['n'], Emag::shiftSteps((uint8_t)mag[s].ram['c'])}; }

void allow(std::initializer_list<T> sets) {
  limitAdv = limitShift = limitSum = -99;
  for (const T& t : sets) {
    limitAdv = std::max(limitAdv, (int)t.maxAdv);
    limitShift = std::max(limitShift, (int)t.shift);
    limitSum = std::max(limitSum, t.maxAdv + t.shift);
  }
}
void pass() {
  simMs++;
  for (int s = 0; s < 2; s++) {
    mag[s].run();
    for (; seen[s] < mag[s].sent.size(); seen[s]++) {
      const std::string& c = mag[s].sent[seen[s]];
      CHECK(c == "/*" || c == "/I0" || c == "/I1" || c == "/n" || c == "/c" ||
            c == "/m" || c == "/d" || c == "/t" || c == "/l" ||
            c.compare(0, 2, "/N") == 0 || c.compare(0, 2, "/C") == 0);
      lastCmd[s] = simMs;
      if (!firstCmd[s]) firstCmd[s] = simMs;
      if (c[1] == 'N' || c[1] == 'C') { lastSet[s] = simMs; if (!firstSet[s]) firstSet[s] = simMs; }
    }
    const T t = ramOf(s);
    CHECK(t.maxAdv <= limitAdv && t.shift <= limitShift && t.maxAdv + t.shift <= limitSum);
    CHECK(mag[s].flash['n'] == BASE_T.maxAdv && mag[s].flash['c'] == 0);   // permanent: untouched
  }
}
void delay(uint32_t ms) { while (ms--) pass(); }
void step() {                                // one loop() of the firmware, the E-Mag page's part
  pass();
  for (int s = 0; s < 2; s++)
    for (auto e = ign[s]->poll(); e != EmagIgnition::Event::None; e = ign[s]->poll())
      if (e == EmagIgnition::Event::Line) sw->line(s, ign[s]->line());
  const uint32_t t = simMs;
  sw->update();
  CHECK(simMs - t < 60);                     // loop() is never held
}
void loopFor(uint32_t ms) { for (const uint32_t t = simMs; simMs - t < ms;) step(); }
bool until(std::function<bool()> f, uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { if (f()) return true; step(); }
  return f();
}
void unit() {                                // IGN-MC (re)starts, the ignitions keep running
  for (int s = 0; s < 2; s++) {
    delete ign[s];
    mag[s].port.flushInput(); mag[s].port.tx.clear();
    ign[s] = new EmagIgnition(mag[s].port);
    ign[s]->setStreamMode(Emag::StreamMode::Hex);
  }
  delete sw;
  sw = new PS(*ign[0], *ign[1]);
  CHECK(sw->setBase(BASE_T) && sw->setPreset(PS::PRESET1, P1) && sw->setPreset(PS::PRESET2, P2));
  sw->setRest({11, 2});
  sw->begin();
}
void clearSent() { for (int s = 0; s < 2; s++) { mag[s].sent.clear(); seen[s] = 0; lastSet[s] = firstSet[s] = lastCmd[s] = firstCmd[s] = 0; } }
void fresh(T start = BASE_T) {               // everything up, engine at 2400, both on "start"
  allow({BASE_T, P1, P2});
  for (FakePMag& m : mag) {
    m.flash['n'] = BASE_T.maxAdv; m.flash['c'] = 0;
    m.lose = nullptr; m.damage = nullptr; m.rpm = 2400; m.mode = 0; m.out.clear();
    m.power(true);
    m.ram['n'] = start.maxAdv; m.ram['c'] = Emag::shiftRaw(start.shift);
  }
  unit();
  CHECK(until([] { return sw->active() != PS::UNKNOWN && sw->allowed(PS::PRESET1); }, 15000));
  CHECK(until([] { return sw->restKnown(0) && sw->restKnown(1) && !sw->busy(); }, 8000));
  loopFor(PS::SIDE_GAP_MS);                  // the last read's "/I1" still going out
  clearSent();
}
bool ended() { return sw->state() == PS::State::Done || sw->state() == PS::State::Failed; }
bool streams(int s) { const uint32_t t = simMs; return until([=] { return (int32_t)(ign[s]->lastFrameMs() - t) > 0; }, 5000); }
bool both(const T& t) { return ramOf(0) == t && ramOf(1) == t; }
void go(PS::Set t) { const char* why = ""; if (!sw->start(t, &why)) { printf("refused: %s\n", why); CHECK(false); } }

int main() {
  const char* why = "";
  // ---- the sets
  fresh();
  CHECK(!sw->setPreset(PS::PRESET1, BASE_T, &why) && strstr(why, "BASE"));
  CHECK(!sw->setPreset(PS::PRESET1, P2, &why) && strstr(why, "other"));
  CHECK(!sw->setPreset(PS::PRESET1, {25, 0}) && !sw->setPreset(PS::PRESET1, {20, 5}));
  CHECK(sw->setPreset(PS::PRESET1, {24, -4}) && sw->setPreset(PS::PRESET1, P1));
  CHECK(!sw->setPreset(PS::BASE, P1) && !sw->setBase({13, 0}) && !sw->setBase({20, 10}));
  CHECK(sw->setBase(BASE_T) && sw->have(PS::PRESET1));       // the same BASE keeps them
  CHECK(sw->setBase({21, 0}) && !sw->have(PS::PRESET1) && !sw->have(PS::PRESET2));
  sw->clearBase();
  CHECK(!sw->start(PS::BASE, &why) && strstr(why, "BASE"));

  // ---- every switch there is
  const T sets[3] = {BASE_T, P1, P2};
  for (int from = 0; from < 3; from++) for (int to = 0; to < 3; to++) {
    fresh(sets[from]);
    CHECK(sw->active() == from);
    allow({sets[from], sets[to]});           // nothing above the two sets on the way
    go((PS::Set)to);
    CHECK(sw->busy() && !sw->start(PS::BASE) && !sw->setBase({21, 0}) && !sw->clearPreset(PS::PRESET1));
    const uint32_t t0 = simMs;
    CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(sets[to]) && sw->active() == to);
    CHECK(simMs - t0 < 6000);
    if (from == to) CHECK(!lastSet[0] && !lastSet[1]);       // nothing to change: nothing set
    else CHECK(lastSet[0] && firstSet[1] >= lastSet[0] + PS::SIDE_GAP_MS);   // left first
    CHECK(firstCmd[1] >= lastCmd[0] + PS::SIDE_GAP_MS);
    CHECK(streams(0) && streams(1));
  }

  // ---- tapped while the other settings are still being read: done all the same, and soon
  for (uint32_t ms = 0; ms < 3000; ms += 60) {
    fresh();
    unit();
    CHECK(until([] { return sw->allowed(PS::PRESET1); }, 15000));
    loopFor(ms);
    go(PS::PRESET1);
    const uint32_t t0 = simMs;
    CHECK(until(ended, 9000) && sw->state() == PS::State::Done && both(P1) && simMs - t0 < 7000);
    CHECK(until([] { return sw->restKnown(0) && sw->restKnown(1) && !sw->busy(); }, 8000) && sw->active() == PS::PRESET1);
  }
  // the other settings never answered: the switch works
  fresh();
  mag[0].lose = [](const std::string& c) { return c == "/t"; };
  unit();
  CHECK(until([] { return sw->allowed(PS::PRESET1); }, 15000));
  loopFor(400);
  go(PS::PRESET1);
  CHECK(until(ended, 12000) && sw->state() == PS::State::Done && both(P1) && !sw->restKnown(0));

  // ---- ignition switches off (left, right, both), engine stopped or running: switches all the same
  for (int off = 1; off < 4; off++)
    for (int rpm : {0, 1800}) {
      fresh();
      for (int s = 0; s < 2; s++) { mag[s].mode = off >> s & 1; mag[s].rpm = rpm; }
      loopFor(1500);
      CHECK(ign[off & 1 ? 0 : 1]->frame().switchedOff());
      go(PS::PRESET1);
      CHECK(until(ended, 10000) && sw->state() == PS::State::Done && both(P1));
      go(PS::BASE);
      CHECK(until(ended, 10000) && sw->state() == PS::State::Done && both(BASE_T));
    }

  // ---- refused
  // engine stopped (0 rpm) or at low idle: allowed, nobody can tap while starting
  fresh(); for (FakePMag& m : mag) m.rpm = 0; loopFor(1500);
  CHECK(sw->allowed(PS::PRESET1));
  mag[0].rpm = 400; loopFor(500); CHECK(sw->allowed(PS::PRESET1));
  mag[0].rpm = 0;
  go(PS::PRESET1);
  CHECK(until(ended, 10000) && sw->state() == PS::State::Done && both(P1));
  go(PS::BASE);
  CHECK(until(ended, 10000) && sw->state() == PS::State::Done && both(BASE_T));
  fresh(); mag[0].power(false); loopFor(4000);
  CHECK(!sw->start(PS::PRESET1, &why) && strstr(why, "left"));
  fresh(); sw->clearPreset(PS::PRESET1); CHECK(!sw->start(PS::PRESET1, &why) && strstr(why, "not set"));
  fresh(); sw->end(); CHECK(!sw->start(PS::BASE) && sw->active() == PS::UNKNOWN);
  CHECK(mag[0].sent.empty() && mag[1].sent.empty());

  // ---- values of no set: shown as such, only BASE is offered
  allow({BASE_T, P1, P2, {25, 0}});
  mag[0].ram['n'] = mag[1].ram['n'] = 25;
  unit();
  CHECK(until([] { return sw->active() == PS::OTHER; }, 15000));
  loopFor(6000);
  CHECK(!sw->start(PS::PRESET1, &why) && strstr(why, "BASE first"));
  go(PS::BASE);
  CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(BASE_T));

  // ---- one value never answered, from the start or once the new shift is in: gives up, streams back on
  for (int s = 0; s < 2; s++) for (const char* cmd : {"/n", "/c"}) for (bool later : {false, true}) {
    fresh();
    mag[s].lose = [s, cmd, later](const std::string& c) { return c == cmd && (!later || mag[s].ram['c'] == P1.shift); };
    go(PS::PRESET1);
    CHECK(until(ended, 12000) && sw->state() == PS::State::Failed && strstr(sw->message(), s ? "Right" : "Left"));
    CHECK(until([] { return streams(0) && streams(1); }, 3000));
    mag[s].lose = nullptr;
    go(PS::BASE);
    CHECK(until(ended, 12000) && sw->state() == PS::State::Done && both(BASE_T));
  }

  // ---- one lost or damaged command or reply at every position: still done
  for (int dmg = 0; dmg < 2; dmg++) for (int s = 0; s < 2; s++) for (int at = 0; at < 10; at++) {
    fresh();
    int n = at;
    if (dmg) mag[s].damage = [&n](char, int v) { return n-- == 0 ? v ^ 1 : v; };
    else     mag[s].lose = [&n](const std::string& c) { return c != "/I1" && n-- == 0; };
    go(PS::PRESET2);
    CHECK(until(ended, 12000) && sw->state() == PS::State::Done && both(P2));
    CHECK(streams(0) && streams(1));
  }

  // ---- the left's stream start lost, whenever its next frame comes: still done, on both
  for (uint32_t f = 0; f <= 1000; f += 50) {
    fresh();
    for (FakePMag& m : mag) m.firstFrame = f;
    int n = 1;
    mag[0].lose = nullptr;
    go(PS::PRESET1);
    CHECK(until([&] { if (n && mag[0].count("/I1")) { mag[0].stream = false; n = 0; } return ended(); }, 25000));
    CHECK(!n && sw->state() == PS::State::Done && both(P1) && sw->known(0));
  }
  // the same because the left lost power just then: switched once more, never only the right
  for (uint32_t off : {200u, 1500u, 3000u, 4000u}) {
    fresh();
    for (FakePMag& m : mag) m.firstFrame = 400;
    go(PS::PRESET1);
    CHECK(until([] { return mag[0].count("/I1") > 0; }, 5000));
    mag[0].power(false); loopFor(off); mag[0].power(true);
    CHECK(until(ended, 25000));
    CHECK(sw->state() == PS::State::Done ? both(P1) : ramOf(1) == BASE_T && !lastSet[1]);
  }

  // ---- a setting never taken, per side and value
  for (int s = 0; s < 2; s++) for (const char* cmd : {"/N", "/C"}) {
    fresh();
    mag[s].lose = [cmd](const std::string& c) { return c.compare(0, 2, cmd) == 0; };
    go(PS::PRESET1);
    CHECK(until(ended, 12000) && sw->state() == PS::State::Failed);
    CHECK(strstr(sw->message(), s ? "Right" : "Left") && strstr(sw->message(), cmd[1] == 'N' ? "max ADV" : "ADV shift"));
    CHECK(ramOf(0) == P1 || s == 0);
    if (s == 0) CHECK(!lastSet[1] && strstr(sw->message(), "right not switched"));
    CHECK(streams(0) && streams(1));
    CHECK(until([] { return sw->known(0) && sw->known(1); }, 15000));   // read again, as it is
    CHECK(sw->now(0) == ramOf(0) && sw->now(1) == ramOf(1));
    CHECK(sw->active() == (both(BASE_T) ? PS::BASE : PS::OTHER));   // BASE: the left's first value refused
    mag[s].lose = nullptr;                   // retry, or back
    CHECK(until([] { return sw->allowed(PS::PRESET1); }, 10000));
    go(cmd[1] == 'N' ? PS::PRESET1 : PS::BASE);
    CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(cmd[1] == 'N' ? P1 : BASE_T));
  }

  // ---- a side without power from any moment of the switch on, then back
  for (int s = 0; s < 2; s++) for (uint32_t at = 20; at < 4500; at += 60) for (uint32_t off : {200u, 30000u}) {
    fresh();
    go(PS::PRESET1);
    loopFor(at);
    mag[s].power(false);
    const uint32_t t0 = simMs;
    const bool atOnce = until(ended, off);
    if (off > 1000) CHECK(atOnce);
    if (simMs - t0 < off) loopFor(off - (simMs - t0));
    mag[s].power(true);
    CHECK(until(ended, 15000));
    // It is on BASE now, or on the preset if that came after. What is shown is what it runs.
    CHECK(until([] { return sw->active() != PS::UNKNOWN && sw->now(0) == ramOf(0) && sw->now(1) == ramOf(1); }, 25000));
    CHECK(streams(0) && streams(1));
    if (sw->state() == PS::State::Done && off < 1000 && both(P1)) continue;
    CHECK(until([] { return sw->allowed(PS::BASE); }, 1000));
    go(PS::BASE);
    CHECK(until(ended, 10000) && sw->state() == PS::State::Done && both(BASE_T));
  }

  // ---- BASE with one silent side: the other one goes back all the same
  for (int s = 0; s < 2; s++) {
    fresh(P1);
    mag[s].on = false;                       // silent, but keeps running its preset
    go(PS::BASE);
    CHECK(until(ended, 12000) && sw->state() == PS::State::Failed && ramOf(!s) == BASE_T);
    CHECK(strstr(sw->message(), s ? "Right" : "Left") && !strstr(sw->message(), "not switched"));
    CHECK(sw->running(s) == PS::UNKNOWN && sw->running(!s) == PS::BASE);
    mag[s].on = true;
    CHECK(until([s] { return sw->known(s); }, 15000) && sw->running(s) == PS::PRESET1 && sw->active() == PS::OTHER);
    go(PS::BASE);
    CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(BASE_T));
  }
  // and with the engine stopped or an ignition switched off
  fresh(P2); mag[0].rpm = mag[1].rpm = 0; mag[0].mode = 1; loopFor(2000);
  go(PS::BASE);
  CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(BASE_T));

  // ---- right switched off once the left is done: the right is switched all the same
  {
    fresh();
    go(PS::PRESET1);
    CHECK(until([] { return ramOf(0) == P1 && sw->known(0); }, 5000));
    mag[1].mode = 1;
    CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(P1));
  }

  // ---- IGN-MC restarts at any moment of a switch: it shows what runs, and gets back
  for (uint32_t at = 0; at < 4500; at += 45) {
    fresh(P2);
    go(PS::PRESET1);
    loopFor(at);
    unit();                                  // streams off or on, both cases
    CHECK(until([] { return sw->active() != PS::UNKNOWN; }, 15000));
    CHECK(sw->now(0) == ramOf(0) && sw->now(1) == ramOf(1));
    go(PS::BASE);
    CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(BASE_T));
  }

  // ---- the page gives the ports away halfway
  fresh(); go(PS::PRESET1); loopFor(300); sw->end();
  CHECK(sw->state() == PS::State::Failed && sw->message()[0]);
  const size_t n = mag[0].sent.size();
  loopFor(3000);
  CHECK(mag[0].count("/N18") <= 1 && mag[0].sent.size() <= n + 4);   // at most stream restarts

  // ---- an ignition back from a power loss runs BASE: noticed without being asked
  fresh(P1);
  mag[1].power(false); loopFor(6000); mag[1].power(true);
  CHECK(until([] { return sw->running(1) == PS::BASE; }, 15000) && sw->active() == PS::OTHER);

  // ---- 49.7 day counter: a switch across the wrap
  simMs = 0xFFFFFFFFu - 12000;
  fresh(); loopFor(0xFFFFFFFFu - simMs - 1500);
  go(PS::PRESET2);
  CHECK(until(ended, 8000) && sw->state() == PS::State::Done && both(P2));
  printf("preset switch: all tests passed\n");
}
