// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Switching timing sets while the engine runs: connects the sets the user saved
// (BaseConfig) with the switching itself (PresetSwitch).
//  - Works while both streams run (the E-Mag page owns them). With a BASE stored, the
//    timing, max RPM and tach ppr of each ignition are read once then, and again after its stream was restarted,
//    whether switching is allowed or not: so a preset left running, or settings changed by
//    someone else, show also if this unit was switched on with the engine running.
//  - Switching not allowed, but a side was found with another timing than BASE: it can go back
//    to BASE, nothing else.
//  - Tells BaseConfig what runs.
//  - Logs every switch, and every set found running.
// No UI code in here.

#include "PresetSwitch.h"
#include "BaseConfig.h"
#include <stddef.h>

class TimingControl {
public:
  using Set = PresetSwitch::Set;
  TimingControl(EmagIgnition& left, EmagIgnition& right, BaseConfig& base)
      : _sw(left, right), _base(base) {}

  void begin(BaseConfig::LogFn log, void* ctx) { _log = log; _ctx = ctx; }
  void update(bool streaming);               // every loop
  void line(int side, const char* text) { _sw.line(side, text); }

  bool ready() const;                        // allowed by the user, a preset to switch to
  bool available() const;                    // ready(), or a side still has to go back to BASE
  bool allowed(Set target, const char** why = nullptr) const;   // start() would work now
  bool start(Set target, const char** why = nullptr);
  const PresetSwitch& sw() const { return _sw; }
  bool switching() const { return _sw.state() == PresetSwitch::State::Switching; }
  // This unit restarted in the middle of a switch, and the sides weren't found on the same set
  // since (nor switched, nor read on the Config page).
  bool interrupted() const { return !switching() && !_wasSwitching && _base.switchCut(); }
  const char* name(Set s) const;             // "BASE", the preset's name, "?" for the rest
  int         color(Set s) const;            // a preset's BaseConfig::Color, -1 for BASE / the rest
  const char* sideName(int side) const;      // what a side runs: a set's name, "other", "not read" or "not fitted"

  // For the E-Mag page. Nothing on BASE, or without one.
  enum class Mark : uint8_t { None, Switching, Preset, Bad };
  Mark mark() const;                         // Bad: the sides differ, or one isn't on a known set
  bool differ() const;                       // both read here, and not on the same set
  // For Mark::Bad, what is wrong: "Max RPM", "Timing+PPR", "L/R differ"... Valid until the next call.
  const char* fault() const;
  bool timingBad() const;                    // for Mark::Bad: it is the timing, so the Timing page can settle it
  Set  shown(int side) const;                // what it goes by: read here, else on the Config page

private:
  static constexpr uint32_t UNKNOWN_MS = 6000;   // not read for this long: Bad if it wasn't on BASE
  bool timingOff() const;                    // a side wasn't on BASE's timing
  bool read(int side) const { return _sw.running() && _sw.known(side) && _sw.restKnown(side); }
  uint8_t settingsBad() const;               // bits: ConfigPoller::Field, without the timing
  void sync();                               // the saved sets into PresetSwitch
  void follow();                             // what runs, into BaseConfig and the log
  void log(const char* fmt, ...);
  void from(char* out, size_t len) const;    // what both sides run, for the log

  PresetSwitch   _sw;
  BaseConfig&    _base;
  BaseConfig::LogFn _log = nullptr;
  void*    _ctx = nullptr;
  uint32_t _seen = 0;                        // PresetSwitch::changes()
  uint32_t _restSeen[2] = {};                // PresetSwitch::restReads()
  bool     _wasSwitching = false;
  bool     _wasOff = false;                  // a side wasn't on BASE's timing when it began, or may not have been
  uint32_t _beginMs = 0;
  PresetSwitch::Timing _logged[2] = {};
  bool     _haveLogged[2] = {};
};
