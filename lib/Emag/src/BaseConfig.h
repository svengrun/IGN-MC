// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The settings both ignitions should have (BASE), kept in this unit, and whether they have them.
//
//  - BASE: all six settings, one set for both ignitions, in NVS (namespace "base"). It comes
//    from an ignition (take(): what it runs now) or from the web page (set()). Neither sends
//    anything; write() sends BASE to an ignition and stores it there. Values read back from
//    an ignition are never written.
//  - Two presets that change only max ADV and ADV shift, a name and a button colour. A preset
//    counts only while it fits BASE (usable()).
//  - Each ignition is compared with them: BASE, a preset, or none of them (OTHER). Counts once
//    every value was read twice the same (replies have no checksum). A side that doesn't answer
//    isn't compared. What was found stays known (last()) until it is read again: also while the
//    Config page starts over or the side is silent, for the E-Mag page.
//  - Marks per side are kept in NVS until they are settled: BASE was sent but its storing
//    never confirmed (unsaved()), not read since BASE was changed (unread()), found on none of
//    the sets (also after a restart of this unit: last() is OTHER then).
//  - With only one ignition fitted (setFitted()) the other side is left out of all this.
//  - An ignition shows what it runs, not what it has stored: that a write lasted shows at the
//    first reading after its next power-off.
//  - toWrite(): sides to write BASE to. backToBase() undoes a preset, without storing anything.
// Switching while the engine runs is PresetSwitch. No UI code in here.

#include <stddef.h>
#include <stdint.h>
#include "ConfigPoller.h"
#include "PresetSwitch.h"

class BaseConfig {
public:
  using LogFn = void (*)(void* ctx, const char* text);
  using Timing = PresetSwitch::Timing;
  using Set = PresetSwitch::Set;             // BASE, PRESET1, PRESET2, OTHER, UNKNOWN = not compared
  struct Values {
    ConfigPoller::Settings s;
    uint8_t led;
  };
  static constexpr int NAME_LEN = 8;
  // Button colours a preset can have (no red: that means a fault; no blue: BASE).
  enum Color : uint8_t { YELLOW, GREEN, ORANGE, PURPLE, CYAN, WHITE, COLORS };
  static const char* colorName(uint8_t c);
  struct Preset {
    bool    used = false;
    Timing  timing = {};
    char    name[NAME_LEN + 1] = "";
    uint8_t color = YELLOW;                  // kept also while the preset isn't used
  };

  void begin(ConfigPoller& poller, LogFn log, void* ctx);
  // Bit 0 left, 1 right (DisplaySettings::fitted). A side taken away is ignored; one
  // that is back counts as not on BASE until it was read. False while a write runs. Before begin():
  // EmagIgnition::setFitted().
  bool setFitted(uint8_t sides);
  bool fitted(int side) const { return _poller->fitted(side); }
  void update();                             // every loop

  // ---- BASE
  bool have() const { return _have; }
  const Values& base() const { return _base; }
  Timing   baseTiming() const { return {_base.s.maxAdv, _base.s.shift}; }
  uint16_t number() const { return _number; }          // counts the BASEs stored
  // What this side runs now is complete, valid and could become BASE. After an unfinished write
  // too: the side then still has to be written (unsaved).
  bool canTake(int side, const char** why = nullptr) const;
  bool sidesEqual() const;                   // both can be taken and are the same (one fitted: that one can be)
  bool take(int side, const char** why);
  // given: the fields to take from s (bits: ConfigPoller::Field). The rest and the LED mode:
  // BASE's, or without one what the ignitions that answer have (read twice, both the same).
  static constexpr uint8_t ALL = (1 << ConfigPoller::SETTINGS) - 1;
  bool set(const ConfigPoller::Settings& s, const char** why, uint8_t given = ALL);
  // Sends BASE to these sides (bit 0 left, 1 right) and stores it there.
  bool write(uint8_t sides, const char** why);
  bool backToBase(const char** why);         // max ADV + shift only, never stored

  // ---- the ignitions
  // While the Config page is shown: as read since it was opened, UNKNOWN during a write.
  Set     run(int side) const;
  uint8_t diffMask(int side) const { return run(side) == PresetSwitch::UNKNOWN ? 0 : _side[side].mask; }   // bits: ConfigPoller::Field that aren't BASE
  Set     last(int side) const { return _side[side].set; }   // last known, however long ago
  bool    unsaved(int side) const { return marks() & UNSAVED << side; }
  bool    unread(int side) const { return marks() & UNREAD << side; }
  bool    unsettled() const { return marks() & (UNSAVED | UNREAD) * 3; }   // any of these
  uint8_t toWrite() const;                   // sides that run no known set, or whose last write wasn't finished
  bool    timingOff(int side) const { return _side[side].mask & TIMING_BITS; }
  // The timing a side was switched to or found running outside the Config page (TimingControl).
  void    note(int side, const Timing& t);
  // Max RPM and ppr as read there, after note(). Start delay and LED mode stay as last known.
  void    found(int side, uint8_t maxRpm, uint8_t ppr);
  // The settings that matter with the engine running: the timing, max RPM and ppr.
  static constexpr uint8_t RUNNING = 1 << ConfigPoller::SHIFT | 1 << ConfigPoller::MAX_ADV |
                                     1 << ConfigPoller::MAX_RPM | 1 << ConfigPoller::PPR;
  uint8_t lastDiff(int side) const { return _side[side].mask; }   // of last(), bits: ConfigPoller::Field
  Set     lastRunning(int side) const;       // last(), start delay and LED mode left out
  // The set by the timing alone, as last known; UNKNOWN also if the side only may run another one (doubt()).
  Set     lastTiming(int side) const;
  // Not on BASE in something else than the timing, but not known in what (this unit restarted since).
  bool    offUnknown(int side) const { return marks() & OFF_SETTING << side && !(_side[side].mask & ~TIMING_BITS); }
  // A timing switch runs (TimingControl). Kept over a restart of this unit, which cuts it off: then
  // the sides may differ, until both were read.
  void    setSwitching(bool on) { setMarks(on ? _marks | SWITCHING : _marks & ~SWITCHING); }
  bool    switchCut() const { return _have && _marks & SWITCHING; }
  // Should have gone back to BASE, but doesn't answer: not on BASE until it is read.
  void    doubt(int side);

  // ---- the presets
  const Preset& preset(int i) const { return _p[i]; }
  bool usable(int i) const;                  // used, in reach of BASE and not equal to it
  bool any() const { return usable(0) || usable(1); }
  bool enabled() const { return _on; }       // switching allowed (the user's switch)
  bool mayRunPreset() const;                 // presets are stored, and not both sides are known to run BASE
  const char* name(Set s) const;             // "BASE", a preset's name, "other settings", "not read"
  // Names: 1..NAME_LEN of A-Z 0-9 space hyphen, not BASE or OFF, not twice (made upper case).
  bool savePresets(const Preset p[2], bool on, const char** why);

  // "max ADV 26.6 (BASE 28.0)" for a field that differs, as text and value alone.
  static const char* fieldName(int field);
  static void valueText(char* out, size_t len, int field, const Values& v);
  bool readValues(int side, Values& out) const;        // what the poller has now, false = not all

private:
  static constexpr uint8_t TIMING_BITS = 1 << ConfigPoller::SHIFT | 1 << ConfigPoller::MAX_ADV;
  struct Side {
    Set     set = PresetSwitch::UNKNOWN;     // last known, with its mask
    uint8_t mask = 0;
    bool    fresh = false;                   // read since the Config page was opened
    Values  vals = {};                       // what it was found with
    bool    haveVals = false;
    Values  logged = {};                     // last found, for the log
    bool    haveLogged = false;
  };
  bool readTwice(int side) const;
  uint8_t compare(const Values& v) const;
  Set  setOf(uint8_t mask, const Timing& t) const;
  bool store(const Values& v, const char* from, const char** why);
  bool presetTiming(const Timing& t) const;  // a preset's, also of one that doesn't fit BASE any more
  bool readable(int side, Values& v, const char** why) const;
  uint16_t marks() const;                    // of the sides fitted
  void setMarks(uint16_t m);
  void find(int side, const Values& v);
  void logDiff(int side, uint8_t mask, const Values& v);
  void log(const char* fmt, ...);

  ConfigPoller* _poller = nullptr;
  LogFn    _log = nullptr;
  void*    _ctx = nullptr;
  bool     _have = false;
  Values   _base = {};
  uint16_t _number = 0;
  Preset   _p[2];
  bool     _on = false;
  Side     _side[2];
  // Marks: each is the left's bit, the right's is the next one.
  enum : uint16_t { UNSAVED = 1, UNREAD = 4, OFF_TIMING = 16, OFF_SETTING = 64,
                    SWITCHING = 256 };       // (this one is for both sides)
  uint16_t _marks = 0;
};
