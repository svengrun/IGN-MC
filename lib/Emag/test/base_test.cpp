// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// BaseConfig (BASE, the presets, what the ignitions run) and TimingControl against two fake
// P-Mags, with a simulated clock (no Arduino needed):
//   c++ -std=c++17 -Ilib/Emag/test/stub -Ilib/Emag/src lib/Emag/test/base_test.cpp \
//     lib/Emag/src/*.cpp -o /tmp/base_test && /tmp/base_test
#include <Arduino.h>
#include <Preferences.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include "FakePMag.h"
#include "BaseConfig.h"
#include "TimingControl.h"
#include <string>

uint32_t simMs = 1000;

#define CHECK(x) do { if (!(x)) { printf("line %d: %s (at %u ms, \"%s\", \"%s\")\n", __LINE__, #x, simMs, \
                                         poller ? poller->writeMessage() : "", why); exit(1); } } while (0)

FakePMag mag[2];
EmagIgnition ign[2] = {EmagIgnition(mag[0].port), EmagIgnition(mag[1].port)};
ConfigPoller* poller = nullptr;
BaseConfig* base = nullptr;
const char* why = "";
int worstAdv[2];                              // highest max ADV + shift seen in each ignition

void pass() {
  simMs++;
  for (int i = 0; i < 2; i++) {
    mag[i].run();
    worstAdv[i] = std::max(worstAdv[i], mag[i].ram['n'] + Emag::shiftSteps(mag[i].ram['c']));
  }
}
void delay(uint32_t ms) { while (ms--) pass(); }
void loopFor(uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { pass(); base->update(); poller->update(); }
}
bool until(std::function<bool()> f, uint32_t ms) {
  for (const uint32_t t = simMs; simMs - t < ms;) { if (f()) return true; loopFor(1); }
  return f();
}
std::string clog;
bool logged(const char* t) { return clog.find(t) != std::string::npos; }
void restart() {                              // this unit alone; the ignitions run on
  delete poller; delete base;
  poller = new ConfigPoller(ign[0], ign[1]);
  base = new BaseConfig();
  clog.clear();
  base->begin(*poller, [](void*, const char* t) { clog += t; clog += '\n'; }, nullptr);
  for (FakePMag& m : mag) { m.sent.clear(); m.lose = nullptr; m.damage = nullptr; }
  poller->start();
}
// Runs other values, not stored; the Config page was closed meanwhile
void run(int side, int adv, int shift) {
  const bool shown = poller->running();
  if (shown) poller->stop();
  mag[side].ram['n'] = adv; mag[side].ram['c'] = Emag::shiftRaw(shift);
  if (shown) poller->start();
}
bool runs(int side, int adv, int shift) { return mag[side].ram['n'] == adv && Emag::shiftSteps(mag[side].ram['c']) == shift; }
void cycle(int side, uint32_t ms = 8000) { mag[side].power(false); loopFor(ms); mag[side].power(true); }
bool bothRead() { return poller->complete(0) && poller->complete(1); }
bool ended() { return !poller->writing(); }
BaseConfig::Preset pre(const char* name, int adv, int shift) {
  BaseConfig::Preset p;
  p.used = true;
  p.timing = {(uint8_t)adv, (int8_t)shift};
  snprintf(p.name, sizeof(p.name), "%s", name);
  return p;
}
bool save(BaseConfig::Preset a, BaseConfig::Preset b, bool on = true) {
  const BaseConfig::Preset p[2] = {a, b};
  return base->savePresets(p, on, &why);
}
using WS = ConfigPoller::WriteState;
using PS = PresetSwitch;
using Mark = TimingControl::Mark;
constexpr uint8_t bit(int f) { return (uint8_t)(1 << f); }
bool both(PS::Set l, PS::Set r) { return base->run(0) == l && base->run(1) == r; }
void flashIs(int side, int adv, int shift) { mag[side].flash['n'] = adv; mag[side].flash['c'] = Emag::shiftRaw(shift); mag[side].ram = mag[side].flash; }

// The E-Mag / Timing page: the streams run, TimingControl switches
void flight(TimingControl& tc, uint32_t ms, bool streaming = true) {
  for (const uint32_t t = simMs; simMs - t < ms;) {
    pass();
    if (streaming) for (int i = 0; i < 2; i++)
      for (auto e = ign[i].poll(); e != EmagIgnition::Event::None; e = ign[i].poll())
        if (e == EmagIgnition::Event::Line) tc.line(i, ign[i].line());
    tc.update(streaming);
    base->update(); poller->update();
  }
}
void streams(bool on) {
  for (auto& i : ign) i.setStreamMode(on ? Emag::StreamMode::Hex : Emag::StreamMode::Off);
}
void takeoff() {
  poller->stop();
  for (FakePMag& m : mag) { m.rpm = 2400; m.sent.clear(); }
  streams(true);
}
void land(TimingControl& tc) {
  streams(false);
  flight(tc, 10, false);
  for (FakePMag& m : mag) { m.rpm = 0; m.lose = nullptr; }
  poller->start();
}
auto logFn = [](void*, const char* t) { clog += t; clog += '\n'; };

// BASE max ADV 24, shift -1; CLIMB 26 / -3, LEAN 22 / 1
void control() {
  takeoff();
  TimingControl tc(ign[0], ign[1], *base);
  tc.begin(logFn, nullptr);
  CHECK(tc.ready() && tc.mark() == Mark::None);
  flight(tc, 10000);
  CHECK(tc.sw().active() == PS::BASE && tc.mark() == Mark::None && both(PS::BASE, PS::BASE));
  const size_t quiet = mag[0].sent.size();
  flight(tc, 5000);                           // read once, not all the time
  CHECK(mag[0].sent.size() == quiet);
  CHECK(tc.start(PS::PRESET1, &why) && tc.mark() == Mark::Switching);
  flight(tc, 10000);
  CHECK(tc.mark() == Mark::Preset && tc.shown(0) == PS::PRESET1 && !strcmp(tc.name(tc.shown(0)), "CLIMB"));
  CHECK(runs(0, 26, -3) && runs(1, 26, -3) && both(PS::PRESET1, PS::PRESET1));
  CHECK(logged("Timing switch BASE -> CLIMB") && logged("Timing now CLIMB on both sides"));

  restart(); takeoff();                       // this unit restarts in flight: found again
  TimingControl again(ign[0], ign[1], *base);
  again.begin(logFn, nullptr);
  flight(again, 10000);
  CHECK(again.mark() == Mark::Preset && both(PS::PRESET1, PS::PRESET1));
  mag[1].lose = [](const std::string& c) { return c[1] == 'N' || c[1] == 'C'; };
  CHECK(again.start(PS::PRESET2, &why));      // the right doesn't take it: the sides differ
  flight(again, 20000);
  CHECK(again.sw().state() == PS::State::Failed && again.mark() == Mark::Bad && both(PS::PRESET2, PS::PRESET1));
  mag[1].lose = nullptr;
  mag[0].power(false); flight(again, 6000); mag[0].power(true); flight(again, 12000);
  CHECK(both(PS::BASE, PS::PRESET1) && again.mark() == Mark::Bad);   // without power: BASE again
  CHECK(again.start(PS::BASE, &why));
  flight(again, 10000);
  CHECK(both(PS::BASE, PS::BASE) && again.mark() == Mark::None);

  // The ports go to the settings page in the middle of a switch: found there, and settled
  CHECK(again.start(PS::PRESET1, &why));
  flight(again, 600);
  streams(false);
  const size_t n0 = mag[0].sent.size(), n1 = mag[1].sent.size();
  flight(again, 3000, false);
  CHECK(mag[0].sent.size() <= n0 + 1 && mag[1].sent.size() <= n1 + 1 && logged("failed: Stopped"));
  CHECK(runs(0, 24, -3) && runs(1, 24, -1));
  land(again);
  CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 12000) && base->toWrite() == 1);
  CHECK(base->write(1, &why) && until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE); }, 5000));
  CHECK(mag[1].count("/W") == 0);

  // Switching not allowed: read once, nothing is set
  const BaseConfig::Preset a = base->preset(0), c = base->preset(1);
  CHECK(save(a, c, false) && !again.ready());
  takeoff();
  flight(again, 8000);
  CHECK(mag[0].count("/n") == 1 && mag[0].count("/m") == 1 && again.mark() == Mark::None && !again.available());
  CHECK(!again.start(PS::PRESET1, &why));
  land(again);
  // Not on BASE, and the engine is started like that: shown, back to BASE works, nothing else
  run(1, 23, -1);
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 30000));
  takeoff();
  CHECK(again.available() && again.mark() == Mark::Bad);
  flight(again, 10000);
  CHECK(again.mark() == Mark::Bad && again.timingBad() && !again.allowed(PS::PRESET1, &why) && strstr(why, "only back to BASE"));
  CHECK(again.start(PS::BASE, &why));
  flight(again, 12000);
  CHECK(runs(1, 24, -1) && again.mark() == Mark::None && !again.available());
  for (FakePMag& m : mag) CHECK(m.count("/W") == 0);
  land(again);
  // It runs BASE now: nothing to write
  CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 12000) && !base->toWrite());
  // Start delay: found on the Config page, but nothing for a red tag with the engine running
  mag[0].ram['d'] = 3;
  CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 30000) && !base->timingOff(0) && again.mark() == Mark::Bad);
  takeoff();
  flight(again, 10000);
  CHECK(again.mark() == Mark::None && !again.available() && !again.timingBad());
  land(again);
  CHECK(until(bothRead, 12000) && base->write(1, &why) && until(ended, 15000));
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 5000) && again.mark() == Mark::None);

  // Max RPM, with presets switched on: the timing read in flight is BASE's
  CHECK(save(a, c, true));
  mag[0].ram['m'] = 5;
  CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 30000));
  takeoff();
  flight(again, 10000);
  CHECK(again.sw().running(0) == PS::BASE && again.mark() == Mark::Bad && !again.timingBad());   // nothing for the Timing page
  CHECK(!strcmp(again.fault(), "Max RPM") && again.start(PS::PRESET1, &why));
  flight(again, 10000);
  CHECK(again.sw().active() == PS::PRESET1 && again.mark() == Mark::Bad && !strcmp(again.fault(), "Max RPM"));
  CHECK(again.start(PS::BASE, &why));
  flight(again, 10000);
  land(again);
  CHECK(until(bothRead, 12000) && base->write(1, &why) && until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE); }, 5000));

  // Presets swapped on the web page: taken over
  CHECK(save(c, a, true));
  takeoff();
  flight(again, 10000);
  CHECK(again.sw().timing(PS::PRESET1).maxAdv == 22 && again.sw().timing(PS::PRESET2).maxAdv == 26 && again.sw().active() == PS::BASE);
  land(again);
  CHECK(until(bothRead, 12000) && save(a, c, true));
}

// This unit restarts in the middle of a switch: known afterwards, until it is settled.
// Starts and ends as control() does.
void cutOff() {
  auto began = [](uint32_t ms) {              // a switch to CLIMB, this unit gone after ms
    takeoff();
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    flight(tc, 10000);
    CHECK(tc.sw().active() == PS::BASE && !tc.interrupted() && tc.start(PS::PRESET1, &why));
    flight(tc, ms);
    CHECK(!tc.interrupted() && base->switchCut());
    restart();
    CHECK(base->switchCut() && logged("The restart cut off a timing switch"));
  };
  auto until0 = [](TimingControl& tc, uint32_t ms) { takeoff(); flight(tc, ms); };
  for (uint32_t ms : {600u, 1700u}) {         // halfway through the left / the left done
    began(ms);
    CHECK(!runs(0, 24, -1) && runs(1, 24, -1));
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    CHECK(tc.interrupted() && tc.available() && tc.timingBad());     // before anything was read
    until0(tc, 10000);
    CHECK(tc.interrupted() && tc.differ() && tc.mark() == Mark::Bad && tc.timingBad());
    CHECK(!strcmp(tc.fault(), ms < 1000 ? "Timing" : "L/R differ"));   // halfway: no known set
    CHECK(!runs(0, 24, -1) && runs(1, 24, -1));                      // nothing was sent by itself
    restart();                                // once more: still not settled
    TimingControl t2(ign[0], ign[1], *base);
    t2.begin(logFn, nullptr);
    until0(t2, 10000);
    CHECK(t2.interrupted() && t2.start(PS::BASE, &why) && !t2.interrupted());
    flight(t2, 12000);
    CHECK(runs(0, 24, -1) && runs(1, 24, -1) && !t2.interrupted() && !t2.differ() && t2.mark() == Mark::None);
    streams(false);
    restart();
    CHECK(!base->switchCut());
  }
  {                                           // before the first command: both on BASE after all
    began(0);
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    until0(tc, 10000);
    CHECK(!tc.interrupted() && tc.mark() == Mark::None && !base->switchCut());
    land(tc);
  }
  {                                           // the left silent since: not on BASE as far as anyone knows
    began(1700);
    mag[0].power(false);
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    until0(tc, 10000);
    CHECK(tc.interrupted() && tc.mark() == Mark::Bad && tc.timingBad() && tc.allowed(PS::BASE, &why));
    mag[0].power(true);                       // on what it has stored
    flight(tc, 15000);
    CHECK(!tc.interrupted() && tc.mark() == Mark::None);
    land(tc);
  }
  {                                           // the left runs on, but doesn't answer: BASE fails, the warning stays
    began(1700);
    takeoff();
    mag[0].lose = [](const std::string&) { return true; };
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    flight(tc, 10000);
    CHECK(tc.interrupted() && tc.mark() == Mark::Bad && tc.start(PS::BASE, &why));
    flight(tc, 25000);
    CHECK(tc.sw().state() == PS::State::Failed && !runs(0, 24, -1) && runs(1, 24, -1));
    CHECK(tc.mark() == Mark::Bad && tc.timingBad() && tc.available());
    mag[0].lose = nullptr;                    // it answers again
    flight(tc, 15000);
    CHECK(tc.differ() && tc.start(PS::BASE, &why));
    flight(tc, 12000);
    CHECK(runs(0, 24, -1) && runs(1, 24, -1) && tc.mark() == Mark::None);
    land(tc);
  }
  {                                           // engine stopped: the Config page finds it, and then says it all
    began(1700);
    CHECK(until([] { return both(PS::PRESET1, PS::BASE); }, 12000) && !base->switchCut());
    CHECK(base->backToBase(&why) && until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 12000));
  }
  for (FakePMag& m : mag) CHECK(m.count("/W") == 0);
}

// What is known stays known, and an unfinished write is remembered: the E-Mag page depends on it.
// Starts and ends with BASE 24 / -1 on both, CLIMB 26 / -3 and LEAN 22 / 1.
void remembered() {
  const ConfigPoller::Settings b = {-1, 24, 11, 0, 2}, other = {-1, 28, 11, 0, 2};
  const BaseConfig::Preset climb = pre("CLIMB", 26, -3), lean = pre("LEAN", 22, 1);
  TimingControl tc(ign[0], ign[1], *base);
  tc.begin(logFn, nullptr);
  auto onBase = [] { return both(PS::BASE, PS::BASE) && bothRead(); };
  auto settle = [&] {
    poller->start();
    for (FakePMag& m : mag) { m.rpm = 0; m.lose = nullptr; }
    CHECK(until(bothRead, 12000));
    loopFor(5);                               // compared in the next pass
    if (base->toWrite()) CHECK(base->write(base->toWrite(), &why) && until(ended, 20000));
    else if (!onBase()) CHECK(base->backToBase(&why) && until(ended, 20000));
    TimingControl now(ign[0], ign[1], *base);  // (tc's BaseConfig is gone after a restart())
    CHECK(until(onBase, 12000) && !base->unsettled() && now.mark() == Mark::None);
  };
  // The Config page opened again, and the engine started before it has read anything
  CHECK(save(climb, lean, false));
  for (const uint32_t ms : {100u, 1500u, 3000u}) {
    mag[0].ram['n'] = 28; mag[0].ram['d'] = 2;
    CHECK(until([] { return base->run(0) == PS::OTHER; }, 30000));
    poller->stop(); loopFor(500); poller->start();
    CHECK(base->run(0) == PS::UNKNOWN && !base->toWrite() && !base->diffMask(0));   // nothing old on that page
    loopFor(ms);
    takeoff(); flight(tc, 10000);
    CHECK(tc.mark() == Mark::Bad && tc.available());
    land(tc); settle();
  }
  // Silent when it was started: the same
  mag[1].ram['d'] = 2;
  CHECK(until([] { return base->run(1) == PS::OTHER; }, 30000));
  mag[1].power(false); loopFor(6000);
  CHECK(base->run(1) == PS::UNKNOWN && tc.mark() == Mark::Bad);
  mag[1].power(true);
  settle();
  // Back to BASE in flight, one side doesn't answer (it was never read since the restart)
  run(0, 26, -3); run(1, 26, -3);
  {
    restart();
    TimingControl t2(ign[0], ign[1], *base);
    t2.begin(logFn, nullptr);
    mag[1].lose = [](const std::string&) { return true; };
    CHECK(until([] { return both(PS::PRESET1, PS::UNKNOWN); }, 30000));
    poller->stop(); mag[0].rpm = mag[1].rpm = 2400; streams(true);
    flight(t2, 10000);
    CHECK(t2.start(PS::BASE, &why));
    flight(t2, 30000);
    CHECK(runs(0, 24, -1) && t2.mark() == Mark::Bad && t2.available());
    mag[1].lose = nullptr;
    CHECK(until([&] { flight(t2, 100); return t2.allowed(PS::BASE); }, 20000) && t2.start(PS::BASE, &why));
    flight(t2, 15000);
    CHECK(runs(1, 24, -1) && t2.mark() == Mark::None && !t2.available());
    land(t2); settle();
  }
  CHECK(save(climb, lean, true));

  // Cut off anywhere: marked until both are stored, also after a restart of this unit
  for (uint32_t ms = 50; ms < 9000; ms += 350) {
    CHECK(base->set(other, &why) && base->write(3, &why));
    loopFor(ms);
    const bool done = ended();
    poller->stop();
    const bool stored[2] = {mag[0].flash['n'] == 28, mag[1].flash['n'] == 28};
    for (int again = 0; again < 2; again++) {
      TimingControl t2(ign[0], ign[1], *base);
      for (int i = 0; i < 2; i++) CHECK(base->unsaved(i) || stored[i]);   // never "stored" when it isn't
      CHECK(done || (t2.mark() == Mark::Bad && !t2.allowed(PS::PRESET1, &why) && strstr(why, "isn't stored")));
      if (!again) { poller->stop(); restart(); poller->stop(); }
    }
    poller->start();
    CHECK(until(bothRead, 12000) && !(done ? base->toWrite() : 0));
    if (!done) CHECK(base->toWrite());
    CHECK(base->set(b, &why) && base->write(3, &why) && until(ended, 20000) && until(onBase, 5000) && !base->unsettled());
  }
  // The left is stored, the right cut off and put right in flight: no alarm left for the left
  mag[0].ram['d'] = 2; run(1, 26, -3);
  CHECK(until([] { return both(PS::OTHER, PS::PRESET1); }, 30000) && base->write(3, &why));
  CHECK(until([] { return !poller->toStore(0); }, 15000));
  loopFor(5);
  poller->stop();
  CHECK(base->last(0) == PS::BASE && !base->unsaved(0) && base->unsaved(1));
  poller->start();
  CHECK(until(bothRead, 12000) && base->write(2, &why) && until(ended, 15000) && until(onBase, 5000) && !base->unsettled());

  // BASE changed while a side is silent: the other is written, and this one isn't forgotten
  mag[1].power(false); loopFor(5000);
  CHECK(base->set(other, &why) && !base->write(3, &why) && base->write(1, &why) && until(ended, 15000));
  CHECK(!strcmp(poller->writeMessage(), "Left written and read back") && base->unread(1) && !base->unread(0));
  {
    TimingControl t2(ign[0], ign[1], *base);
    CHECK(t2.mark() == Mark::Bad);
  }
  restart();
  CHECK(base->unread(1) && base->unsettled());
  mag[1].power(true);
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 15000) && !base->unread(1));
  CHECK(base->set(b, &why) && base->write(3, &why) && until(ended, 15000) && until(onBase, 5000));

  // Half a preset isn't on BASE, and could be used as BASE; a preset's timing can't
  run(0, 24, -3); run(1, 26, -1);
  CHECK(until([] { return both(PS::OTHER, PS::OTHER) && bothRead(); }, 30000) && base->toWrite() == 3);
  for (int i = 0; i < 2; i++) CHECK(base->canTake(i));
  run(0, 26, -3); mag[0].ram['m'] = 10;      // with another setting too
  CHECK(until([] { return poller->raw(0, ConfigPoller::MAX_RPM) == 10 && bothRead(); }, 30000) && !base->canTake(0));
  CHECK(base->write(3, &why) && until(ended, 15000) && until(onBase, 5000));
  run(0, 26, -3); run(1, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1); }, 30000));
  CHECK(!save(pre("CLIMB", 26, -2), lean) && !save(climb, lean, false) && base->preset(0).timing.shift == -3 && base->enabled());

  // Back to BASE: nothing to a side that is on it, and said if one didn't answer
  mag[0].flash['n'] = 24;
  CHECK(base->backToBase(&why) && until(ended, 15000) && until(onBase, 8000));
  run(1, 26, -3);
  CHECK(until([] { return both(PS::BASE, PS::PRESET1); }, 30000));
  mag[0].sent.clear();
  CHECK(base->backToBase(&why));
  while (!ended()) { loopFor(1); CHECK(ended() || (!base->canTake(0) && !save(climb, lean))); }
  CHECK(!mag[0].count("/N24") && !mag[0].count("/C-1"));
  CHECK(!strcmp(poller->writeMessage(), "Back on BASE") && until(onBase, 8000));
  run(1, 26, -3);
  CHECK(until([] { return base->run(1) == PS::PRESET1; }, 30000));
  mag[0].power(false); loopFor(5000);
  CHECK(base->backToBase(&why) && until(ended, 15000) && !strcmp(poller->writeMessage(), "Right back on BASE, left didn't answer"));
  mag[0].power(true);
  CHECK(until(onBase, 15000));
  // Page left in the middle of it
  run(0, 26, -3); run(1, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1); }, 30000) && base->backToBase(&why));
  loopFor(300);
  poller->stop();
  CHECK(poller->writeState() == WS::Failed && base->last(1) == PS::PRESET1);
  poller->start();
  settle();

  // The unit can't store it: the old BASE stays, and so do the presets
  Preferences::full() = true;
  const uint16_t n = base->number();
  CHECK(!base->set(other, &why) && strstr(why, "could not be stored") && base->base().s.maxAdv == 24 && base->number() == n);
  mag[0].ram['n'] = 30;
  CHECK(until([] { return base->run(0) == PS::OTHER && base->canTake(0); }, 30000) && !base->take(0, &why) && base->base().s.maxAdv == 24);
  mag[0].ram['n'] = 24;
  CHECK(until(onBase, 30000) && !save(climb, pre("OTHER", 23, 0)) && !strcmp(base->preset(1).name, "LEAN"));
  Preferences::full() = false;
}

void fresh(int fit);

// This unit was switched on with the engine running: changes by someone else are found too.
void inFlight() {
  auto onIn = [](TimingControl& tc) { tc.begin(logFn, nullptr); takeoff(); flight(tc, 10000); };
  auto sets = [] { int n = 0; for (FakePMag& m : mag) for (auto& c : m.sent) n += c.size() > 1 && c[1] >= 'A' && c[1] <= 'Z' && c != "/I0" && c != "/I1"; return n; };
  struct { char key; int v; const char* name; } const X[] = {{'n', 22, "Timing"}, {'c', 2, "Timing"}, {'m', 5, "Max RPM"},
                                                            {'t', 1, "Tach PPR"}, {'d', 3, nullptr}, {'l', 1, nullptr}};
  for (int side = 0; side < 2; side++) for (auto& x : X) {
    fresh(3);
    mag[side].ram[x.key] = mag[side].flash[x.key] = x.v;
    restart();
    TimingControl tc(ign[0], ign[1], *base);
    CHECK(tc.mark() == Mark::None);           // nothing known yet
    tc.begin(logFn, nullptr); takeoff();
    for (int ms = 0; ms < 10000; ms += 50) {  // one name from the first moment on
      flight(tc, 50);
      if (tc.mark() == Mark::Bad) CHECK(x.name && !strcmp(tc.fault(), x.name));
    }
    CHECK(sets() == 0 && !mag[side].count("/d") && !mag[side].count("/l"));
    if (!x.name) {                            // start delay, LED mode: only on the Config page
      CHECK(tc.mark() == Mark::None && !tc.available());
      land(tc);
      CHECK(until([&] { return base->run(side) == PS::OTHER; }, 15000) && tc.mark() == Mark::Bad);
      takeoff(); flight(tc, 10000);
      CHECK(tc.mark() == Mark::None);
      restart();
      TimingControl t2(ign[0], ign[1], *base);
      onIn(t2);                               // only known that something was off
      CHECK(t2.mark() == Mark::None);
      land(t2);
      continue;
    }
    const bool timing = x.key == 'n' || x.key == 'c';
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), x.name) && tc.timingBad() == timing && tc.available() == timing);
    CHECK(base->last(side) == PS::OTHER && base->last(!side) == PS::BASE);
    if (!timing) CHECK(logged(side ? "Right not on BASE: " : "Left not on BASE: "));
    const size_t n = mag[side].sent.size();
    flight(tc, 10000);
    CHECK(mag[side].sent.size() == n);        // once
    restart();                                // remembered, before anything is read
    { TimingControl t2(ign[0], ign[1], *base); CHECK(t2.mark() == Mark::Bad); }
    // put right by someone else, seen once its power was off
    mag[side].flash = mag[!side].flash;
    TimingControl t3(ign[0], ign[1], *base);
    onIn(t3);
    CHECK(t3.mark() == Mark::Bad);
    mag[side].power(false); flight(t3, 6000); mag[side].power(true); flight(t3, 12000);
    CHECK(t3.mark() == Mark::None);
    land(t3);
  }
  // Several at once are all named; what is put right goes
  fresh(3);
  for (FakePMag& m : mag) { m.ram['n'] = 22; m.ram['m'] = 5; }
  mag[1].ram['t'] = 1;
  restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Timing+RPM+PPR") && tc.start(PS::BASE, &why));
    flight(tc, 12000);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "RPM+PPR") && !tc.timingBad());
    land(tc);
  }
  // Both the same wrong timing
  fresh(3);
  for (FakePMag& m : mag) m.ram['n'] = 22;
  restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Timing"));
    land(tc);
  }
  // Found while running after a power failure of the ignition alone
  fresh(3);
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(tc.mark() == Mark::None && logged("Left: max RPM and tach ppr as BASE"));
    mag[1].flash['m'] = 5;
    mag[1].power(false); flight(tc, 6000); mag[1].power(true); flight(tc, 12000);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Max RPM"));
    land(tc);
  }
  // One damaged reply is no alarm; a side that never answers one of them keeps its timing and its data
  fresh(3); restart();
  {
    int left = 1;
    mag[0].damage = [&](char k, int v) { return k == 'm' && left-- > 0 ? v ^ 4 : v; };
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(tc.mark() == Mark::None && tc.sw().restKnown(0));
    land(tc);
  }
  fresh(3); restart();
  {
    mag[0].lose = [](const std::string& c) { return c == "/t"; };
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr); takeoff(); flight(tc, 40000);
    CHECK(tc.sw().known(0) && !tc.sw().restKnown(0) && tc.sw().restKnown(1) && tc.mark() == Mark::None);
    const size_t n = mag[0].sent.size();
    flight(tc, 15000);
    CHECK(mag[0].sent.size() == n && simMs - ign[0].lastFrameMs() < 1500);   // no more tries
    land(tc);
  }
  // On a preset, then one side silent: nobody saw a wrong timing
  auto named = [](TimingControl& tc, uint32_t ms, const char* a, const char* b = "") {   // no other names meanwhile
    for (const uint32_t t = simMs; simMs - t < ms;) {
      flight(tc, 50);
      if (tc.mark() == Mark::Bad) CHECK(!strcmp(tc.fault(), a) || !strcmp(tc.fault(), b) || (*b && !strcmp(tc.fault(), "Timing+RPM")));   // (max RPM is read after the timing)
    }
  };
  for (int m : {11, 5}) for (int side = 0; side < 2; side++) {
    fresh(3);
    CHECK(save(pre("CLIMB", 26, -3), pre("LEAN", 22, 1)));
    for (FakePMag& g : mag) { g.ram['n'] = 26; g.ram['c'] = Emag::shiftRaw(-3); }
    mag[side].ram['m'] = m;
    CHECK(until([&] { return poller->raw(side, ConfigPoller::MAX_ADV) == 26 && bothRead(); }, 30000)); loopFor(12000);
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr); takeoff();
    const char* rpm = m == 5 ? "Max RPM" : "";
    named(tc, 10000, rpm);
    CHECK(tc.mark() == (m == 5 ? Mark::Bad : Mark::Preset));
    mag[side].power(false);
    named(tc, 15000, m == 5 ? rpm : "Not read");
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), m == 5 ? rpm : "Not read") && tc.available());
    mag[side].power(true);                    // back on what is stored in it: BASE
    named(tc, 15000, m == 5 ? rpm : "Not read", "L/R differ");
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "L/R differ"));
    land(tc);
  }
  // Two known sets, found on the Config page: one name from the first moment on, also with a side silent
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), pre("LEAN", 22, 1)));
  run(0, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::BASE); }, 30000));
  {
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "L/R differ"));
    takeoff();
    named(tc, 10000, "L/R differ");
    CHECK(tc.mark() == Mark::Bad);
    mag[1].power(false);
    named(tc, 10000, "L/R differ");
    CHECK(tc.mark() == Mark::Bad);
    mag[1].power(true); flight(tc, 10000);
    land(tc);
  }
  // A wrong timing keeps its name while that side is silent
  fresh(3);
  mag[1].ram['n'] = 22; restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    mag[1].power(false);
    named(tc, 10000, "Timing");
    CHECK(tc.mark() == Mark::Bad);
    mag[1].power(true); flight(tc, 5000);
    land(tc);
  }
  // Not read since BASE was changed: no red tag once that was read, but the Config page still has to.
  // An unfinished write stays red.
  fresh(3);
  mag[1].power(false); loopFor(5000);
  CHECK(base->set({-1, 22, 11, 0, 2}, &why) && base->write(1, &why) && until(ended, 15000) && base->unread(1));
  mag[1].flash['n'] = 22; mag[1].power(true);
  { TimingControl tc(ign[0], ign[1], *base); CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Timing")); }   // what it had
  loopFor(5);
  restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    CHECK(tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Not read"));
    onIn(tc);
    CHECK(base->unread(1) && tc.mark() == Mark::None);
    land(tc);
    CHECK(until(bothRead, 12000)); loopFor(5);
    CHECK(!base->unread(1));
  }
  CHECK(until(bothRead, 12000) && base->set({-1, 23, 11, 0, 2}, &why) && base->write(3, &why));
  loopFor(300);
  {
    TimingControl tc(ign[0], ign[1], *base);
    for (FakePMag& m : mag) m.ram['n'] = 23;  // all sent, but not stored
    onIn(tc);
    CHECK(base->unsaved(0) && base->unsaved(1) && tc.mark() == Mark::Bad && !strcmp(tc.fault(), "Not stored"));
    land(tc);
  }
  // Without a BASE nothing is asked
  for (const char* k : {"b", "p", "m"}) Preferences().remove(k);
  restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(mag[0].count("/n") == 0 && mag[0].count("/m") == 0 && tc.mark() == Mark::None);
    land(tc);
  }
  // Only one fitted
  fresh(1);
  mag[0].flash['m'] = mag[0].ram['m'] = 5; restart();
  {
    TimingControl tc(ign[0], ign[1], *base);
    onIn(tc);
    CHECK(tc.mark() == Mark::Bad && mag[1].sent.empty());
    land(tc);
  }
  fresh(3);
}

void fresh(int fit) {                         // a new unit; both flashes BASE's values
  for (const char* k : {"b", "p", "m"}) Preferences().remove(k);
  for (FakePMag& m : mag) { m.power(false); m.rpm = 0; m.mode = 0; m.flash = {{'c', 0xFE}, {'n', 24}, {'m', 11}, {'d', 0}, {'t', 2}, {'l', 3}, {'u', 41}, {'p', 0x50}}; }
  for (int i = 0; i < 2; i++) { ign[i].setFitted(fit >> i & 1); mag[i].power(fit >> i & 1); }
  restart();
  const int one = fit & 1 ? 0 : 1;
  CHECK(until([&] { return base->sidesEqual(); }, 12000) && base->take(one, &why));
  CHECK(until([&] { return base->run(one) == PS::BASE; }, 100));
}

// What an ignition has stored, as far as it can be known: from what it was found with.
void stored() {
  const ConfigPoller::Settings a = {-1, 22, 11, 0, 2};
  auto good = [] { return both(PS::BASE, PS::BASE) && bothRead() && !base->toWrite() && !base->unsettled(); };
  // Ignition switches off, the ignitions report it: BASE and presets are stored, BASE is
  // written and kept, a preset runs and BASE comes back all the same
  fresh(3);
  for (FakePMag& m : mag) m.mode = 1;
  {
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    poller->stop(); streams(true); flight(tc, 10000);
    CHECK(ign[0].frame().switchedOff() && ign[1].frame().switchedOff());
    land(tc);
    CHECK(until(good, 12000));
    CHECK(base->set(a, &why) && base->write(3, &why) && until(ended, 20000) && until(good, 8000));
    CHECK(mag[0].flash['n'] == 22 && mag[1].flash['n'] == 22);
    CHECK(save(pre("CLIMB", 24, -1), {}));
    poller->stop(); streams(true); flight(tc, 10000);
    CHECK(tc.start(PS::PRESET1, &why)); flight(tc, 10000);
    CHECK(tc.sw().state() == PS::State::Done && runs(0, 24, -1) && runs(1, 24, -1) && mag[0].flash['n'] == 22);
    land(tc);
    CHECK(until([] { return both(PS::PRESET1, PS::PRESET1) && bothRead(); }, 12000));
    CHECK(base->backToBase(&why) && until(ended, 15000) && until(good, 8000) && runs(0, 22, -1) && runs(1, 22, -1));
    cycle(0); cycle(1);
    CHECK(until(good, 30000));
    mag[0].ram['n'] = mag[0].flash['n'] = 25;   // and its values as BASE
    CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 30000) && base->take(0, &why) && base->base().s.maxAdv == 25);
  }
  // BASE changed while the right is silent, and its old value becomes a preset: it isn't on that
  // preset, it has those values stored. BASE is offered for it.
  fresh(3);
  mag[1].power(false); loopFor(5000);
  CHECK(base->set(a, &why) && base->write(1, &why) && until(ended, 15000) && save(pre("CLIMB", 24, -1), {}));
  mag[1].power(true);
  CHECK(until([] { return both(PS::BASE, PS::PRESET1); }, 15000));
  CHECK(base->backToBase(&why) && until(ended, 15000) && until(good, 8000));
  cycle(1);                                   // it shows again, until BASE is written
  CHECK(until([] { return both(PS::BASE, PS::PRESET1) && bothRead(); }, 30000));
  CHECK(base->write(2, &why) && until(ended, 15000) && until(good, 8000));
  cycle(1);
  CHECK(until(good, 30000) && mag[1].flash['n'] == 22);
  // The same if the values were read first and made a preset then
  fresh(3);
  mag[1].ram['n'] = mag[1].flash['n'] = 26;
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 30000) && save(pre("CLIMB", 26, -1), {}));
  CHECK(until([] { return both(PS::BASE, PS::PRESET1); }, 5000));
  CHECK(base->write(2, &why) && until(ended, 15000) && until(good, 8000) && mag[1].flash['n'] == 24);
  // A preset that was switched to is only in the RAM: nothing to write
  {
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    takeoff(); flight(tc, 10000);
    CHECK(tc.start(PS::PRESET1, &why)); flight(tc, 10000); land(tc);
    CHECK(until([] { return both(PS::PRESET1, PS::PRESET1) && bothRead(); }, 12000) && !base->toWrite());
    CHECK(base->write(3, &why) && until(ended, 20000) && until(good, 8000));   // can be written all the same
  }

  // The values are there before the data comes, for the Timing page
  {
    fresh(3);
    CHECK(save(pre("CLIMB", 26, -3), {}));
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    tc.update(false);
    CHECK(tc.sw().timing(PS::PRESET1).maxAdv == 26 && !tc.sw().running());
    CHECK(save(pre("CLIMB", 25, -3), {}));
    tc.update(false);
    CHECK(tc.sw().timing(PS::PRESET1).maxAdv == 25);
  }

  // Found with other values, corrected in flight: shows again after its next power-off
  fresh(3);
  mag[1].ram['n'] = mag[1].flash['n'] = 27;
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 30000));
  {
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    takeoff(); flight(tc, 10000);
    CHECK(tc.mark() == Mark::Bad && tc.start(PS::BASE, &why));
    flight(tc, 12000);
    CHECK(runs(1, 24, -1) && tc.mark() == Mark::None && !tc.available());
    mag[1].power(false); flight(tc, 6000); mag[1].power(true); flight(tc, 12000);   // its power was off: back again
    CHECK(runs(1, 27, -1) && tc.mark() == Mark::Bad && tc.available() && tc.start(PS::BASE, &why));
    flight(tc, 12000); CHECK(tc.mark() == Mark::None);
    land(tc);
  }
  CHECK(until(good, 12000));
  restart();
  CHECK(until(good, 12000));
  cycle(1);
  CHECK(until([] { return both(PS::BASE, PS::OTHER) && bothRead(); }, 30000) && base->toWrite() == 2);
  restart();                                  // found not on BASE: known at once after a restart
  {
    TimingControl tc(ign[0], ign[1], *base);
    CHECK(tc.mark() == Mark::Bad);
  }
  CHECK(until([] { return both(PS::BASE, PS::OTHER) && bothRead(); }, 12000));
  CHECK(base->write(2, &why) && until(ended, 15000) && until(good, 8000) && mag[1].flash['n'] == 24);

  // This unit restarts while the engine is started: a side that wasn't on BASE still isn't
  for (const char k : {'n', 'm'}) {
    fresh(3);
    mag[0].ram[k] = mag[0].flash[k] = k == 'n' ? 27 : 2;
    CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 30000));
    restart(); takeoff();
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    CHECK(tc.mark() == Mark::Bad);
    flight(tc, 10000);
    CHECK(tc.mark() == Mark::Bad && tc.available() == (k == 'n'));
    if (k == 'n') { CHECK(tc.start(PS::BASE, &why)); flight(tc, 12000); CHECK(tc.mark() == Mark::None); }
    land(tc);
    if (k == 'n') { CHECK(until(good, 12000)); cycle(0); CHECK(until([] { return base->run(0) == PS::OTHER; }, 30000)); }
    CHECK(until(bothRead, 12000) && base->toWrite() == 1 && base->write(1, &why) && until(ended, 15000) && until(good, 8000));
    restart();                                // settled for good
    CHECK(TimingControl(ign[0], ign[1], *base).mark() == Mark::None);
  }
  // Put right otherwise (its power off and on): nothing to write
  fresh(3);
  mag[0].ram['n'] = 27;
  CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 30000));
  cycle(0);
  CHECK(until(good, 15000));

  // Presets stay as they are while a side that may run one hasn't been read
  CHECK(save(pre("CLIMB", 26, -3), {}));
  mag[1].lose = [](const std::string&) { return true; };
  run(1, 26, -3);
  loopFor(9000);
  CHECK(!save(pre("LEAN", 22, 1), {}) && strstr(why, "Right ignition not read") && !save({}, {}, false));
  restart();
  mag[1].lose = [](const std::string&) { return true; };
  loopFor(5000);
  CHECK(!save(pre("LEAN", 22, 1), {}) && !strcmp(base->preset(0).name, "CLIMB"));
  mag[1].lose = nullptr;
  CHECK(until([] { return both(PS::BASE, PS::PRESET1) && bothRead(); }, 15000) && !base->canTake(1) && !base->toWrite());
  CHECK(base->backToBase(&why) && until(ended, 15000) && until(good, 8000) && save(pre("LEAN", 22, 1), {}));
}

// A new BASE while presets run, a switch that failed halfway, "not fitted", unread sides.
void remembered2() {
  auto good = [] { return both(PS::BASE, PS::BASE) && bothRead() && !base->toWrite() && !base->unsettled(); };
  auto fly = [&](TimingControl& tc) { tc.begin(logFn, nullptr); takeoff(); flight(tc, 10000); };
  // The left is taken as BASE while the right runs a preset: the right has the old BASE stored
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), {}));
  run(1, 26, -3); mag[0].ram['n'] = mag[0].flash['n'] = 25;
  CHECK(until([] { return both(PS::OTHER, PS::PRESET1) && bothRead(); }, 30000) && base->take(0, &why));
  CHECK(until([] { return both(PS::BASE, PS::PRESET1); }, 9000) && !base->toWrite());
  cycle(1);                                   // the old BASE is what it has stored
  CHECK(until([] { return both(PS::BASE, PS::OTHER) && bothRead(); }, 30000) && base->toWrite() == 2);
  CHECK(base->write(2, &why) && until(ended, 15000) && until(good, 9000) && mag[1].flash['n'] == 25);
  // The preset's values become BASE while the right, running it, is silent
  CHECK(save(pre("CLIMB", 26, -3), {}));
  run(0, 26, -3); run(1, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1) && bothRead(); }, 30000));
  mag[1].lose = [](const std::string&) { return true; };
  loopFor(5000);
  CHECK(base->set({-3, 26, 11, 0, 2}, &why) && base->write(1, &why) && until(ended, 15000) && base->unread(1));
  mag[1].lose = nullptr;
  CHECK(until(good, 15000));                  // runs BASE now, until its power is off
  cycle(1);
  CHECK(until([] { return both(PS::BASE, PS::OTHER) && bothRead(); }, 30000) && base->toWrite() == 2);
  CHECK(base->write(2, &why) && until(ended, 15000) && until(good, 9000) && mag[1].flash['n'] == 26);

  // BASE no longer fits the preset that may run: the reset still warns
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), {}) && until(good, 9000) && !base->mayRunPreset());
  mag[1].lose = [](const std::string&) { return true; };
  loopFor(5000);
  CHECK(base->set({-1, 18, 11, 0, 2}, &why) && !base->any() && base->mayRunPreset());

  // A switch of this unit that fails halfway leaves a mix: not on BASE, and back on it
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), {}));
  {
    TimingControl tc(ign[0], ign[1], *base); fly(tc);
    mag[0].lose = [](const std::string& c) { return c == "/N26"; };
    CHECK(tc.start(PS::PRESET1, &why)); flight(tc, 15000);
    mag[0].lose = nullptr;
    mag[0].ram['n'] = 24; mag[0].ram['c'] = 0xFC;
    flight(tc, 15000); land(tc);
  }
  CHECK(until([] { return base->run(0) == PS::OTHER && bothRead(); }, 20000) && base->toWrite() & 1);
  CHECK(base->backToBase(&why) || base->write(1, &why)); CHECK(until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE); }, 9000));

  // "Not fitted" by mistake: an unfinished write counts again when the side is back, also after a restart
  for (int again = 0; again < 2; again++) {
    fresh(3);
    CHECK(base->set({-1, 22, 11, 0, 2}, &why));
    mag[0].lose = [](const std::string& c) { return c == "/W"; };
    CHECK(base->write(3, &why) && until(ended, 30000) && base->unsaved(0));
    mag[0].lose = nullptr;
    mag[0].flash['n'] = 24;
    CHECK(base->write(2, &why) && until(ended, 15000));
    loopFor(5);
    CHECK(base->setFitted(2) && !base->unsettled() && !base->toWrite());
    if (again) restart();
    loopFor(3000);
    CHECK(!base->unsettled() && base->setFitted(3));
    CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 15000) && base->unsaved(0) && base->toWrite() == 1);
    CHECK(base->write(1, &why) && until(ended, 15000) && until(good, 9000) && mag[0].flash['n'] == 22);
  }

  // Another tool stored a preset's very values: shown as that preset, again after each power-off
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), {}) && until(good, 9000));
  flashIs(0, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::BASE) && bothRead(); }, 30000) && !base->canTake(0));
  CHECK(base->backToBase(&why) && until(ended, 15000) && until(good, 15000));
  cycle(0);
  CHECK(until([] { return both(PS::PRESET1, PS::BASE) && bothRead(); }, 30000));
  CHECK(base->write(1, &why) && until(ended, 15000) && until(good, 9000));
  cycle(0);
  CHECK(until(good, 30000));

  // Fitted again and switched to a preset before the Config page has read it: only running
  fresh(3);
  CHECK(save(pre("CLIMB", 26, -3), {}));
  CHECK(until(good, 9000));
  poller->stop();
  CHECK(base->setFitted(1) && base->setFitted(3));
  { TimingControl tc(ign[0], ign[1], *base); fly(tc); CHECK(tc.start(PS::PRESET1, &why)); flight(tc, 12000); land(tc); }
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1) && bothRead(); }, 15000) && !base->toWrite());

  // Never read, but fitted: not known to be on BASE, and corrected in flight without presets
  for (int known = 0; known < 2; known++) {
    fresh(3);
    if (!known) { for (const char* k : {"b", "p", "m"}) Preferences().remove(k); mag[1].flash['n'] = 20; }
    mag[1].power(false);
    restart();
    CHECK(until([] { return poller->complete(0); }, 12000));
    if (known) CHECK(base->set({-1, 28, 11, 0, 2}, &why) && base->write(1, &why) && until(ended, 15000));
    else       CHECK(base->take(0, &why) && save(pre("CLIMB", 26, -3), {}) && !save({}, {}, false));
    CHECK(base->unread(1));
    mag[1].power(true); poller->stop();
    TimingControl tc(ign[0], ign[1], *base); fly(tc);
    CHECK(tc.mark() == Mark::Bad && tc.available() && tc.start(PS::BASE, &why));
    flight(tc, 12000);
    CHECK(runs(0, known ? 28 : 24, -1) && runs(1, known ? 28 : 24, -1));
    land(tc);
    CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 15000) && !base->toWrite() && !base->unread(1));
  }

  // No BASE, a setting out of range: not BASE as it is, but it can be entered
  fresh(3);
  Preferences().remove("b");
  for (FakePMag& m : mag) m.ram['t'] = m.flash['t'] = 0;
  restart();
  CHECK(until(bothRead, 12000) && !base->take(0, &why) && !base->set({-1, 25, 0, 0, 0}, &why, bit(ConfigPoller::MAX_ADV)) && strstr(why, "ppr out of range"));
  CHECK(base->set({0, 0, 0, 0, 2}, &why, bit(ConfigPoller::PPR)) && base->base().s.maxAdv == 24 && base->write(3, &why));
  CHECK(until(ended, 15000) && until(good, 9000) && mag[0].flash['t'] == 2);

  // An unfinished write, then another aircraft: its values can be taken, and still have to be written
  mag[0].lose = [](const std::string& c) { return c == "/W"; };
  CHECK(base->write(1, &why) && until(ended, 20000));
  mag[0].lose = nullptr;
  for (FakePMag& m : mag) { m.power(false); m.flash['n'] = 18; m.flash['c'] = 3; m.power(true); }
  restart();
  CHECK(until([] { return both(PS::OTHER, PS::OTHER) && bothRead(); }, 15000) && base->canTake(0));
  CHECK(base->take(0, &why) && base->base().s.maxAdv == 18 && until([] { return both(PS::BASE, PS::BASE); }, 9000));
  restart();
  CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 15000) && base->unsaved(0) && base->toWrite() == 1);
  CHECK(base->write(1, &why) && until(ended, 15000) && until(good, 9000) && mag[0].flash['n'] == 18);
  restart();
  CHECK(until(good, 12000));
}

// Only one ignition fitted (either side): the other one is left alone and missed nowhere.
void single(int s) {
  const uint8_t fit = 1 << s;
  const int no = 1 - s;
  fresh(fit);
  auto runsSet = [&](PS::Set x) { return base->run(s) == x && base->run(no) == PS::UNKNOWN && poller->complete(s); };
  auto quiet = [&] { CHECK(mag[no].port.tx.empty() && mag[no].sent.empty()); };
  CHECK(!base->toWrite() && !base->mayRunPreset());
  CHECK(base->set({-1, 23, 11, 0, 2}, &why) && base->write(fit, &why) && until(ended, 15000));
  loopFor(5);
  CHECK(!strcmp(poller->writeMessage(), "Written and read back") && mag[s].flash['n'] == 23 && !base->unsettled());
  CHECK(save(pre("CLIMB", 26, -3), pre("LEAN", 21, 1)) && until([&] { return runsSet(PS::BASE); }, 5000) && !base->mayRunPreset());
  loopFor(20000);
  {
    TimingControl tc(ign[0], ign[1], *base);
    tc.begin(logFn, nullptr);
    takeoff(); flight(tc, 10000);
    CHECK(tc.mark() == Mark::None && tc.sw().active() == PS::BASE && !strcmp(tc.sideName(no), "not fitted"));
    CHECK(tc.start(PS::PRESET1, &why));
    flight(tc, 10000);
    CHECK(tc.sw().state() == PS::State::Done && tc.sw().active() == PS::PRESET1 && tc.mark() == Mark::Preset && runs(s, 26, -3));
    CHECK(logged("Timing switch BASE -> CLIMB") && logged("Timing now CLIMB\n"));
    mag[s].lose = [](const std::string& c) { return c[1] == 'N' || c[1] == 'C'; };
    CHECK(tc.start(PS::PRESET2, &why));
    flight(tc, 20000);
    CHECK(tc.sw().state() == PS::State::Failed && !strstr(tc.sw().message(), "right not switched") && tc.mark() == Mark::Preset);
    mag[s].lose = nullptr;
    mag[s].mode = 1; flight(tc, 3000);
    CHECK(ign[s].frame().switchedOff() && tc.allowed(PS::PRESET2, &why));
    mag[s].mode = 0; flight(tc, 3000);
    CHECK(tc.start(PS::BASE, &why));
    flight(tc, 10000);
    CHECK(tc.sw().state() == PS::State::Done && tc.mark() == Mark::None && runs(s, 23, -1));
    mag[s].power(false); flight(tc, 5000);
    CHECK(!tc.allowed(PS::PRESET1, &why) && !strcmp(why, s ? "No data from right" : "No data from left"));
    mag[s].power(true); flight(tc, 10000);
    land(tc);
  }
  run(s, 26, -3);
  CHECK(until([&] { return runsSet(PS::PRESET1); }, 30000) && base->backToBase(&why) && until(ended, 15000));
  CHECK(!strcmp(poller->writeMessage(), "Back on BASE") && until([&] { return runsSet(PS::BASE); }, 8000));
  quiet();
  // The other one is fitted: not on BASE until it was read, then it is like any other
  mag[no].power(true);
  CHECK(base->setFitted(3) && base->unread(no));
  { TimingControl tc(ign[0], ign[1], *base); CHECK(tc.mark() == Mark::Bad); }
  CHECK(until([&] { return base->run(no) == PS::OTHER && base->toWrite() == 1 << no; }, 15000));
  // ... and taken away again: nothing is left of it, also after a restart
  CHECK(base->write(1 << no, &why) && !base->setFitted(fit));   // not in the middle of a write
  mag[no].power(false);
  CHECK(until(ended, 15000) && base->unsaved(no) && base->setFitted(fit) && !base->unsettled() && !base->toWrite());
  mag[no].sent.clear();
  loopFor(8000);
  restart();
  CHECK(!base->unsettled() && TimingControl(ign[0], ign[1], *base).mark() == Mark::None);
  CHECK(until([&] { return runsSet(PS::BASE); }, 12000) && base->sidesEqual() && save(pre("CLIMB", 25, -3), {}));
  quiet();
}

int main() {
  const BaseConfig::Preset none;
  const ConfigPoller::Settings b = {-1, 24, 11, 0, 2};

  // New unit: no BASE, no alarm, no presets, nothing to write
  flashIs(0, 24, -1); flashIs(1, 25, -1);
  restart();
  CHECK(!base->canTake(0, &why) && strstr(why, "not read"));
  CHECK(until(bothRead, 6000));
  CHECK(!base->have() && both(PS::UNKNOWN, PS::UNKNOWN) && !base->toWrite() && !base->sidesEqual());
  CHECK(!base->write(3, &why) && strstr(why, "No BASE") && !base->backToBase(&why));
  CHECK(!save(pre("CLIMB", 26, -1), none) && strstr(why, "BASE"));
  // The sides differ: one is chosen, the other is wrong then. Nothing is written.
  for (FakePMag& m : mag) m.sent.clear();
  CHECK(base->take(0, &why) && base->have() && base->number() == 1 && base->baseTiming() == (BaseConfig::Timing{24, -1}));
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 15000) && base->diffMask(1) == bit(ConfigPoller::MAX_ADV) && base->toWrite() == 2);
  CHECK(logged("Right not on BASE: Max ADV 35.0 (BASE 33.6)"));
  for (FakePMag& m : mag) for (auto& c : m.sent) CHECK(c[1] >= 'a' || c == "/*" || c == "/I0");
  // Write BASE: the wrong side only, all of it
  CHECK(base->write(base->toWrite(), &why) && until(ended, 15000) && poller->writeState() == WS::Done);
  CHECK(mag[1].flash['n'] == 24 && mag[0].count("/W") == 0 && until([] { return both(PS::BASE, PS::BASE); }, 5000));
  restart();                                  // kept
  CHECK(base->have() && base->base().s.maxAdv == 24 && base->base().led == 3 && base->number() == 1);
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 12000) && base->sidesEqual() && !base->toWrite());

  // Each setting is compared; one damaged reply counts for nothing, either way
  for (const char k : {'c', 'n', 'm', 'd', 't', 'l'}) {
    restart();
    CHECK(until([] { return both(PS::BASE, PS::BASE); }, 12000));
    int once = 1;
    mag[0].damage = [&](char l, int v) { return l == k && once-- > 0 ? v ^ 1 : v; };
    for (int i = 0; i < 25000; i++) { loopFor(1); CHECK(both(PS::BASE, PS::BASE)); }
    CHECK(once < 1);
    mag[0].damage = nullptr;
    const int was = mag[0].ram[k];
    mag[0].ram[k] = k == 'c' ? 0xF9 : was ^ 1;
    CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 15000) && base->toWrite() == 1);
    const uint8_t mask = base->diffMask(0);
    CHECK(mask && !(mask & (mask - 1)));      // that one only
    once = 1;
    mag[0].damage = [&](char l, int) { return l == k && once-- > 0 ? was : mag[0].ram[l]; };
    for (int i = 0; i < 25000; i++) { loopFor(1); CHECK(both(PS::OTHER, PS::BASE)); }
    mag[0].damage = nullptr;
    CHECK(base->write(1, &why) && until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE); }, 5000) && mag[0].flash[k] == was);
  }
  mag[0].ram['c'] = 0xFF;                     // 00 and FF are both 0
  CHECK(base->set({0, 24, 11, 0, 2}, &why) && base->number() == 2);
  mag[1].ram['c'] = 0;
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 15000));
  CHECK(base->set(b, &why) && base->write(3, &why) && until(ended, 15000));

  // A silent side: not compared, no alarm; compared again when it is back
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 5000));
  mag[0].flash['n'] = 28;                     // its last write didn't last
  mag[0].power(false);
  loopFor(5000);
  CHECK(both(PS::UNKNOWN, PS::BASE) && !base->toWrite());
  mag[0].power(true);
  CHECK(until([] { return both(PS::OTHER, PS::BASE); }, 12000));
  CHECK(base->take(0, &why) && base->base().s.maxAdv == 28);        // meant like that: the right is wrong now
  CHECK(until([] { return both(PS::BASE, PS::OTHER); }, 12000));
  CHECK(base->set(b, &why) && base->write(3, &why) && until(ended, 15000));

  // BASE is stored before it is written: a write cut off shows, also after a restart
  CHECK(until(bothRead, 6000));
  const ConfigPoller::Settings other = {-1, 22, 11, 0, 2};
  CHECK(base->set(other, &why) && base->write(3, &why));
  loopFor(500);
  poller->stop();                             // the engine is started: known on the E-Mag page
  CHECK(poller->writeState() == WS::Failed && base->run(1) == PS::OTHER);
  restart();
  CHECK(until([] { return base->run(1) == PS::OTHER; }, 12000) && base->toWrite() & 2);
  CHECK(base->write(3, &why) && until(ended, 15000) && mag[0].flash['n'] == 22 && mag[1].flash['n'] == 22);
  // /W never confirmed: both run BASE, but the left still has to be written
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 5000) && !base->toWrite());
  CHECK(base->set(b, &why));
  mag[0].lose = [](const std::string& c) { return c == "/W"; };
  CHECK(base->write(1, &why) && until(ended, 20000) && poller->writeState() == WS::Failed);
  CHECK(until([] { return base->run(0) == PS::BASE && base->toWrite() == 3; }, 15000));   // the right has the old one
  mag[0].lose = nullptr;
  CHECK(until(bothRead, 12000) && base->write(3, &why) && until(ended, 15000) && until([] { return !base->toWrite(); }, 100));
  // Out of range, page not shown
  CHECK(!base->set({-1, 40, 11, 0, 2}, &why) && base->base().s.maxAdv == 24);
  poller->stop();
  CHECK(!base->set(b, &why) && !base->take(0, &why) && !base->write(3, &why) && strstr(why, "Config page"));
  poller->start(); CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 12000));

  // Names and values of the presets
  CHECK(!save(pre("", 22, -1), none) && strstr(why, "needs a name"));
  CHECK(!save(pre("   ", 22, -1), none));
  CHECK(!save(pre("A_B", 22, -1), none) && !save(pre("A\"B", 22, -1), none) && !save(pre("\xC3\x84", 22, -1), none));
  CHECK(!save(pre("base", 22, -1), none) && !save(pre("Off", 22, -1), none));
  CHECK(!save(pre("CLIMB", 22, -1), pre("climb ", 21, -1)) && strstr(why, "same name"));
  CHECK(!save(pre("CLIMB", 22, -1), pre("LEAN", 22, -1)) && strstr(why, "same values"));
  CHECK(!save(pre("CLIMB", 24, -1), none) && strstr(why, "BASE"));
  CHECK(!save(pre("CLIMB", 19, -1), none) && !save(pre("CLIMB", 29, -1), none) && !save(pre("CLIMB", 24, 4), none));
  CHECK(!save(none, none, true) && !base->any() && !base->enabled());
  {
    BaseConfig::Preset c = pre("CLIMB", 22, -2);
    c.color = BaseConfig::COLORS;
    CHECK(!save(c, none) && strstr(why, "colour"));
  }
  BaseConfig::Preset lean = pre("LEAN", 28, 3);
  lean.color = BaseConfig::PURPLE;
  poller->stop();
  CHECK(!save(pre("CLIMB", 22, -2), lean) && strstr(why, "Config page"));
  poller->start(); CHECK(until(bothRead, 6000));
  CHECK(save(pre("climb 1", 20, -5), lean));  // both limits, name in capitals
  restart();
  CHECK(base->enabled() && !strcmp(base->preset(0).name, "CLIMB 1") && base->preset(1).timing.maxAdv == 28);
  CHECK(base->preset(0).color == BaseConfig::YELLOW && base->preset(1).color == BaseConfig::PURPLE && base->mayRunPreset());
  CHECK(until([] { return both(PS::BASE, PS::BASE) && bothRead(); }, 12000) && !base->mayRunPreset());
  CHECK(save(pre("CLIMB", 26, -3), pre("LEAN", 22, 1)));

  // A preset left running, this unit restarted: named, not wrong, and it can't become BASE
  run(0, 26, -3); run(1, 26, -3);
  restart();
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1) && bothRead(); }, 12000) && !base->toWrite() && logged("Left runs CLIMB"));
  CHECK(!base->take(0, &why) && strstr(why, "preset"));
  auto back = [&](uint32_t ms = 15000) {
    for (int i = 0; i < 2; i++) { worstAdv[i] = -99; mag[i].sent.clear(); }
    CHECK(base->backToBase(&why));
    CHECK(until(ended, ms));
  };
  back();                                     // the two values only, never /W
  CHECK(poller->writeState() == WS::Done && runs(0, 24, -1) && runs(1, 24, -1));
  for (FakePMag& m : mag) for (auto& c : m.sent) CHECK(!strchr("MDLTW", c[1]));
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 8000));
  // Different presets: each from its own place, the value that goes down first
  run(0, 26, -3); run(1, 22, 1);
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET2); }, 30000) && !base->toWrite());
  back();
  CHECK(runs(0, 24, -1) && runs(1, 24, -1) && worstAdv[0] == 23 && worstAdv[1] == 23);
  // A preset's timing with another setting changed is no preset; the other side's goes too
  run(0, 26, -3); run(1, 26, -3); mag[0].ram['d'] = 1;
  CHECK(until([] { return both(PS::OTHER, PS::PRESET1); }, 30000) && base->toWrite() == 3);
  CHECK(base->write(3, &why) && until(ended, 15000) && until([] { return both(PS::BASE, PS::BASE); }, 8000));
  CHECK(runs(1, 24, -1) && mag[0].ram['d'] == 0);
  // A side that doesn't take it: said so, the next try works
  run(0, 26, -3); run(1, 26, -3);
  CHECK(until([] { return both(PS::PRESET1, PS::PRESET1); }, 30000));
  mag[1].lose = [](const std::string& c) { return c[1] == 'c' || c[1] == 'n'; };
  back(20000);
  CHECK(poller->writeState() == WS::Failed && strstr(poller->writeMessage(), "not back on BASE") && !base->toWrite());
  mag[1].lose = nullptr;
  run(1, 26, -3);
  CHECK(until([] { return base->run(1) == PS::PRESET1 && poller->live(1); }, 15000));
  back();
  CHECK(runs(1, 24, -1) && until([] { return both(PS::BASE, PS::BASE); }, 12000));

  control();
  cutOff();
  remembered();

  // Another BASE: a preset that doesn't fit it any more, or equals it, isn't used
  CHECK(base->set({-1, 27, 11, 0, 2}, &why) && base->usable(0) && !base->usable(1) && base->preset(1).used);
  CHECK(base->set({-3, 26, 11, 0, 2}, &why) && !base->usable(0) && base->usable(1) == true);
  run(0, 26, -3); run(1, 26, -3);
  CHECK(until([] { return both(PS::BASE, PS::BASE); }, 15000));

  // No BASE and typed in on the web page: the LED mode has to come from the ignitions
  {
    Preferences().remove("b");
    mag[1].ram['l'] = 1;
    restart();
    CHECK(until(bothRead, 12000) && !base->have() && !base->any());
    CHECK(!base->set(b, &why) && strstr(why, "LED modes differ") && !base->have());
    // Only some values given: the rest as the ignitions have them, read twice, both the same
    mag[1].ram['l'] = 3; mag[1].ram['m'] = 10;
    CHECK(until([] { return bothRead() && poller->raw(1, ConfigPoller::MAX_RPM) == 10; }, 30000));
    constexpr uint8_t ADV = bit(ConfigPoller::MAX_ADV);
    CHECK(!base->set({0, 25, 0, 0, 0}, &why, ADV) && strstr(why, "Left and right differ") && !base->have());
    mag[1].ram['m'] = 11;
    CHECK(until([] { return bothRead() && base->sidesEqual(); }, 30000));
    int once = 1;
    mag[0].damage = [&](char l, int v) { return l == 'm' && once-- > 0 ? 3 : v; };
    CHECK(until([] { return poller->raw(0, ConfigPoller::MAX_RPM) == 3; }, 30000));
    CHECK(!base->set({0, 25, 0, 0, 0}, &why, ADV) && !base->have());   // a damaged reading isn't taken
    mag[0].damage = nullptr;
    CHECK(until([] { return bothRead() && base->sidesEqual(); }, 30000) && base->set({0, 25, 0, 0, 0}, &why, ADV));
    CHECK(base->base().s.maxAdv == 25 && base->base().s.maxRpm == 11 && base->base().s.shift == -3 && base->base().s.ppr == 2);
    CHECK(base->set({0, 26, 0, 0, 0}, &why, ADV) && base->base().s.maxRpm == 11 && base->base().s.maxAdv == 26);
    Preferences().remove("b"); mag[1].ram['l'] = 1; restart();
    CHECK(until(bothRead, 12000) && !base->have());
    mag[1].ram['l'] = 3;
    CHECK(until([] { return bothRead() && base->sidesEqual(); }, 15000) && base->set(b, &why));
    CHECK(base->base().led == 3 && base->write(3, &why) && until(ended, 15000) && mag[1].flash['n'] == 24);
    // One ignition only: its values can be taken, the other is never asked for
    Preferences().remove("b");
    restart();
    mag[1].power(false);
    CHECK(until([] { return poller->complete(0); }, 12000) && !base->sidesEqual() && base->take(0, &why));
    CHECK(until([] { return both(PS::BASE, PS::UNKNOWN); }, 5000) && !base->toWrite());
    CHECK(!base->write(3, &why) && base->write(1, &why) && until(ended, 15000) && poller->writeState() == WS::Done);
  }
  stored();
  inFlight();
  remembered2();
  single(0);
  single(1);
  printf("BASE and timing presets: all tests passed\n");
}
