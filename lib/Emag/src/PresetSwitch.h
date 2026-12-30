// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Switches both ignitions between timing sets while the engine runs, non-blocking.
// A set is max ADV + ADV shift, the same for both sides:
//  - BASE: the settings both should have stored permanently (BaseConfig);
//  - two presets, at most MAX_DIFF steps from BASE per value.
// Only /N and /C are sent, NEVER /W: a set other than BASE lives in the ignition's RAM and is
// gone when that ignition loses power; it then runs on BASE again.
//
// A switch, left side first:
//  - stream off, both values read, then each value that differs is sent and read back; if
//    that fails both are read again and what still differs is sent (TRIES unconfirmed sends
//    per side); at the end both are read once more (it may have restarted), stream on;
//  - values that go down are sent before values that go up, so on the way the timing is never
//    more advanced than the set it came from or the one it goes to;
//  - the right side follows SIDE_GAP_MS later, for a preset only once the left is confirmed
//    and streams again; if its stream had to be restarted (it may have been without power),
//    the left is read and, if needed, switched once more first. For BASE it follows in any
//    case: one silent side must not keep the other from going back.
// A preset needs data from both sides and their values known, engine running or stopped (nobody
// can tap while starting). A side whose ignition switch is off takes part like any other: it has
// power and answers, and what it took is read back. BASE needs nothing but a known BASE.
//
// What a side runs is always read from it, never assumed: after begin(), after a failed
// switch (every RECHECK_MS until it answers) and after its stream stalled (it may have
// restarted, which puts it back on BASE).
// In the same pause of the stream max RPM and tach ppr are read too, for the comparison with
// BASE: after the timing, and never as part of a switch. Start delay and LED mode aren't: they
// don't matter while the engine runs. Later changes by someone else, with the
// stream going on, aren't noticed.
//
// The owner of the ports (the E-Mag page) keeps calling EmagIgnition::poll() and hands every
// text line to line(); frames are looked up in the EmagIgnitions.
// With only one ignition fitted (EmagIgnition::fitted) the other side doesn't take part.
// No UI code in here.

#include <stdint.h>
#include "EmagIgnition.h"

class PresetSwitch {
public:
  struct Timing {
    uint8_t maxAdv;                          // steps of 1.4 deg, 14..35
    int8_t  shift;                           // steps of 1.4 deg, -9..9
    bool operator==(const Timing& o) const { return maxAdv == o.maxAdv && shift == o.shift; }
    bool operator!=(const Timing& o) const { return !(*this == o); }
  };
  // Other settings that matter with the engine running, only ever read here.
  struct Rest {
    uint8_t maxRpm, ppr;
    bool operator==(const Rest& o) const { return maxRpm == o.maxRpm && ppr == o.ppr; }
  };
  // OTHER = values read, but no set (or the two sides differ); UNKNOWN = not read.
  enum Set : uint8_t { BASE, PRESET1, PRESET2, OTHER, UNKNOWN };
  enum class State : uint8_t { Idle, Switching, Done, Failed };

  static constexpr int      SETS        = 3;
  static constexpr int      MAX_DIFF    = 4;       // steps from BASE, per value
  static constexpr uint32_t OFF_GAP_MS  = 100;     // after "/I0" (and "/*"), before the next command
  static constexpr uint32_t CMD_GAP_MS  = 50;      // between the other commands
  static constexpr uint32_t REPLY_MS    = 300;
  static constexpr uint8_t  TRIES       = 3;       // of one request; unconfirmed sends per side
  static constexpr uint8_t  ROUNDS      = 3;       // of reading, sending, reading again
  static constexpr uint8_t  DOUBTS      = 3;       // readings that are no set and differ from the one before
  static constexpr uint32_t SIDE_GAP_MS = 1000;    // between the two sides
  static constexpr uint32_t BACK_MS     = 5000;    // the left has to stream again within this (a lost
                                                   // "/I1" is sent again after 3.1 s, then up to 1 s to a frame)
  static constexpr uint32_t LIVE_MS     = 3000;    // a frame this recent: live
  static constexpr uint32_t RECHECK_MS  = 3000;
  static constexpr uint8_t  REST_TRIES  = 3;       // readings of these that failed, then no more
                                                   // until that side's stream was restarted

  PresetSwitch(EmagIgnition& left, EmagIgnition& right) : _sides{Side(&left), Side(&right)} {}

  // In range and at most MAX_DIFF steps from BASE.
  static bool fits(const Timing& t, const Timing& base, const char** why = nullptr);

  // The sets. Refused (false, *why) while busy, out of range, too far from BASE or equal to
  // another set. setBase() drops the presets.
  bool setBase(const Timing& t, const char** why = nullptr);
  void clearBase();                          // nothing can be switched
  bool setPreset(Set preset, const Timing& t, const char** why = nullptr);
  bool clearPreset(Set preset);
  bool have(Set s) const { return s < SETS && _have[s]; }
  const Timing& timing(Set s) const { return _set[s]; }

  void setRest(const Rest& r) { _wantRest = r; }   // BASE's: read twice if a side has others

  void begin();                              // the streams run: read what both sides run on
  // The ports go to someone else (settings page). Ends a running switch as failed. The
  // streams are left as they are.
  void end();
  bool running() const { return _running; }
  void update();                             // every loop while running
  void line(int side, const char* text);     // every text line received from a side

  // A switch can start now. false + why it can't.
  bool allowed(Set target, const char** why = nullptr) const;
  bool start(Set target, const char** why = nullptr);

  // What a side runs, and both together.
  Set  running(int side) const;
  Set  active() const;
  bool fitted(int side) const { return _sides[side].ign->fitted(); }
  bool known(int side) const { return _sides[side].known; }
  const Timing& now(int side) const { return _sides[side].now; }   // valid if known()

  bool        restKnown(int side) const { return _sides[side].restKnown; }
  const Rest& rest(int side) const { return _sides[side].rest; }   // valid if restKnown()
  uint32_t    restReads(int side) const { return _sides[side].restReads; }   // bumps each time it was read

  State       state() const { return _state; }
  // Where a running switch is: 0 not begun (a side still being read), 1 left, 2 right
  // (also the gap before it); -1 = no switch running.
  int         step() const;
  Set         target() const { return _target; }          // of the running or last switch
  const char* message() const { return _msg; }            // why the last switch failed
  bool        busy() const { return _stage != Stage::Idle || _state == State::Switching; }
  uint32_t    changes() const { return _changes; }        // bumps on every change of the above

private:
  enum class Stage : uint8_t { Idle, Off, Read, Rest, Send, Final, Between };
  enum Value : uint8_t { ADV, SHIFT, MAX_RPM, PPR, VALUES };
  struct Side {
    explicit Side(EmagIgnition* i) : ign(i) {}
    EmagIgnition* ign;
    bool     known = false;
    Timing   now = {};
    uint32_t readAt = 0;                     // not read again before this
    bool     restKnown = false;
    Rest     rest = {};
    uint8_t  restFails = 0;
    uint32_t restReads = 0;
    uint32_t restarts = 0;                   // EmagIgnition::streamRestarts() last seen
  };

  bool live(int side) const;
  bool ready(const char** why) const;        // data from both, for a preset
  Set  setOf(const Timing& t) const;
  bool fromSets(const Timing& t) const;      // each value belongs to one of the sets
  void watch();                              // restarted ignitions
  void startSide(int side);
  void send(const Emag::Command& c, uint32_t gapMs);
  void act();                                // the next command is due
  void ask();
  void answered(bool got);
  void pairRead();                           // both values read
  void restAnswered(bool got, uint8_t raw);
  void endRest(bool ok);
  void planSends(const Timing& from);
  void endSide(const char* failure);         // nullptr = fine
  void finish();
  void forget(int side);

  Side     _sides[2];
  Timing   _set[SETS] = {};
  bool     _have[SETS] = {};
  bool     _running = false;
  uint32_t _changes = 0;

  State    _state = State::Idle;
  Set      _target = BASE;
  char     _msg[112] = "";

  // The side being read or switched
  Stage    _stage = Stage::Idle;
  int      _side = 0;
  bool     _switching = false;               // false: only reading what it runs
  uint8_t  _value = ADV;                     // being read (Read, Final) or sent (Send)
  uint8_t  _order[2] = {};                   // values to send
  uint8_t  _orderLen = 0, _orderPos = 0;
  uint8_t  _tries = 0, _fails = 0, _rounds = 0, _doubts = 0;
  bool     _again = false;                   // the left was done a second time
  bool     _wake = false;                    // "/*" before the next request
  bool     _sent = false;                    // Send: sent, to be read back
  bool     _wait = false, _got = false;
  uint8_t  _raw = 0;                         // the answer
  uint32_t _askMs = 0;
  Timing   _read = {}, _before = {};
  bool     _haveBefore = false;
  Rest     _wantRest = {}, _readRest = {}, _beforeRest = {};
  uint32_t _at = 0;                          // next command due
  uint32_t _resumeMs = 0;                    // stream of the side switched on again
  uint32_t _quietUntil = 0;                  // nothing to the other side before this
};
