// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TimingControl.h"
#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

bool TimingControl::ready() const { return _base.enabled() && _base.any(); }

bool TimingControl::timingOff() const { return _base.have() && (_base.timingOff(0) || _base.timingOff(1)); }

bool TimingControl::available() const { return ready() || timingOff() || switching() || interrupted(); }

bool TimingControl::allowed(Set target, const char** why) const {
  if (target != PresetSwitch::BASE && !ready()) {
    if (why) *why = "Presets are off: only back to BASE";
    return false;
  }
  if (target != PresetSwitch::BASE && (_base.unsaved(0) || _base.unsaved(1))) {
    if (why) *why = "BASE isn't stored yet: Config page";
    return false;
  }
  return _sw.allowed(target, why);
}

const char* TimingControl::name(Set s) const { return s < PresetSwitch::SETS ? _base.name(s) : "?"; }

int TimingControl::color(Set s) const {
  if (s != PresetSwitch::PRESET1 && s != PresetSwitch::PRESET2) return -1;
  return _base.preset(s - PresetSwitch::PRESET1).color;
}

const char* TimingControl::sideName(int side) const {
  if (!_sw.fitted(side)) return "not fitted";
  const Set s = _sw.running(side);
  return s == PresetSwitch::UNKNOWN ? "not read" : s == PresetSwitch::OTHER ? "other" : name(s);
}

// "BASE" when both run the same set, else "L CLIMB / R not read".
void TimingControl::from(char* out, size_t len) const {
  const Set l = _sw.running(_sw.fitted(0) ? 0 : 1), r = _sw.running(_sw.fitted(1) ? 1 : 0);
  if (l == r && l < PresetSwitch::SETS) snprintf(out, len, "%s", name(l));
  else snprintf(out, len, "L %s / R %s", sideName(0), sideName(1));
}

void TimingControl::sync() {
  const ConfigPoller::Settings& b = _base.base().s;
  _sw.setRest({b.maxRpm, b.ppr});
  const PresetSwitch::Timing base = _base.baseTiming();
  bool same = _sw.have(PresetSwitch::BASE) && _sw.timing(PresetSwitch::BASE) == base;
  for (int i = 0; i < 2; i++) {
    const Set s = (Set)(PresetSwitch::PRESET1 + i);
    same &= _sw.have(s) == _base.usable(i) && (!_base.usable(i) || _sw.timing(s) == _base.preset(i).timing);
  }
  if (same) return;
  _sw.clearBase();                           // all at once: two presets may have swapped values
  _sw.setBase(base);
  for (int i = 0; i < 2; i++)
    if (_base.usable(i)) _sw.setPreset((Set)(PresetSwitch::PRESET1 + i), _base.preset(i).timing);
}

void TimingControl::update(bool streaming) {
  if (!streaming) {                          // the ports go to the settings page
    if (_sw.running()) { _sw.end(); follow(); }
    if (_base.have() && !_sw.busy()) sync();   // the Timing page shows the values before the data comes
    return;
  }
  if (!_sw.busy()) {                         // never in the middle: that side's stream is off then
    if (!_base.have()) { if (_sw.running()) _sw.end(); return; }   // nothing to compare with
    sync();
    if (!_sw.running()) { _sw.begin(); _beginMs = millis(); }
  }
  _sw.update();
  follow();
}

bool TimingControl::start(Set target, const char** why) {
  char was[40];
  from(was, sizeof(was));
  const bool off = timingOff() || interrupted();   // (after the restart only the mark says so)
  if (!allowed(target, why) || !_sw.start(target, why)) return false;
  const PresetSwitch::Timing& t = _sw.timing(target);
  log("Timing switch %s -> %s (max ADV %.1f, shift %.1f deg)", was, name(target),
      Emag::stepsToDeg(t.maxAdv), Emag::stepsToDeg(t.shift));
  _base.setSwitching(true);                  // before the first command goes out (update())
  // From here on a side may run it, also if it never answers again.
  if (target != PresetSwitch::BASE) for (int i = 0; i < 2; i++) _base.note(i, t);
  _wasSwitching = true;
  _wasOff = off;
  return true;
}

void TimingControl::follow() {
  if (_sw.changes() == _seen) return;
  _seen = _sw.changes();
  if (switching()) return;
  if (_wasSwitching) {
    _wasSwitching = false;
    _base.setSwitching(false);
    if (_sw.state() == PresetSwitch::State::Done) log("Timing now %s%s", name(_sw.target()), _sw.fitted(0) && _sw.fitted(1) ? " on both sides" : "");
    else log("Timing switch to %s failed: %s", name(_sw.target()), _sw.message());
    // One ran a preset, so a side that didn't answer may still do: BASE stays offered.
    if (_sw.state() == PresetSwitch::State::Failed && _wasOff)
      for (int i = 0; i < 2; i++) if (_sw.fitted(i) && !_sw.known(i)) _base.doubt(i);
  }
  for (int i = 0; i < 2; i++) {
    if (!_sw.known(i)) continue;
    const PresetSwitch::Timing& t = _sw.now(i);
    _base.note(i, t);
    if (!_haveLogged[i] || _logged[i] != t) {
      _haveLogged[i] = true;
      _logged[i] = t;
      const Set s = _sw.running(i);
      log("%s runs %s (max ADV %.1f, shift %.1f deg)", i ? "Right" : "Left", s < PresetSwitch::SETS ? name(s) : "no known set",
          Emag::stepsToDeg(t.maxAdv), Emag::stepsToDeg(t.shift));
    }
    if (!_sw.restKnown(i) || _restSeen[i] == _sw.restReads(i)) continue;
    _restSeen[i] = _sw.restReads(i);
    const PresetSwitch::Rest& r = _sw.rest(i);
    _base.found(i, r.maxRpm, r.ppr);
  }
  if (interrupted() && _sw.active() < PresetSwitch::SETS) _base.setSwitching(false);   // the same on both sides after all
}

bool TimingControl::differ() const {
  const Set l = _sw.running(0), r = _sw.running(1);
  return _sw.running() && l != PresetSwitch::UNKNOWN && r != PresetSwitch::UNKNOWN && l != r;
}

bool TimingControl::timingBad() const {
  if (interrupted() || differ()) return true;
  bool read = _sw.running();
  for (int i = 0; i < 2; i++) {
    if (!_sw.fitted(i)) continue;
    if (_sw.running() && _sw.running(i) == PresetSwitch::OTHER) return true;
    read &= _sw.running(i) != PresetSwitch::UNKNOWN;
  }
  return !read && timingOff();
}

TimingControl::Set TimingControl::shown(int side) const {
  if (!_sw.running()) return _base.last(side);
  return _sw.running(side) != PresetSwitch::UNKNOWN ? _sw.running(side) : _base.lastRunning(side);
}

// While the streams run (engine turning, or the E-Mag page): what matters then. Else all of them.
uint8_t TimingControl::settingsBad() const {
  static_assert(ConfigPoller::FIELDS <= 8, "bits");
  uint8_t bits = 0;
  for (int i = 0; i < 2; i++) {
    if (!_sw.fitted(i)) continue;
    bits |= _base.lastDiff(i) & (_sw.running() ? BaseConfig::RUNNING : 0xFF);
  }
  return bits & ~(1 << ConfigPoller::SHIFT | 1 << ConfigPoller::MAX_ADV);
}

const char* TimingControl::fault() const {
  static char text[20];
  const uint8_t m = settingsBad();
  const bool rpm = m >> ConfigPoller::MAX_RPM & 1, ppr = m >> ConfigPoller::PPR & 1;
  // By the timing read here, else as last known: the name of a fault doesn't change while a side
  // is being read or silent.
  Set set[2];
  bool noTiming = false;
  for (int i = 0; i < 2; i++) {
    const bool known = _sw.running() && _sw.known(i);
    set[i] = !_sw.fitted(i) ? PresetSwitch::UNKNOWN : known ? _sw.running(i) : _base.lastTiming(i);
    noTiming |= _sw.fitted(i) && !known;
  }
  const bool other = set[0] == PresetSwitch::OTHER || set[1] == PresetSwitch::OTHER;
  const bool apart = set[0] != PresetSwitch::UNKNOWN && set[1] != PresetSwitch::UNKNOWN && set[0] != set[1];
  const bool timing = other || apart;
  if (timing + rpm + ppr > 1) {
    snprintf(text, sizeof(text), "%s%s%s%s%s", timing ? "Timing" : "", timing ? "+" : "", rpm ? "RPM" : "", rpm && ppr ? "+" : "", ppr ? "PPR" : "");
    return text;
  }
  if (rpm) return "Max RPM";
  if (ppr) return "Tach PPR";
  if (timing) return other ? "Timing" : "L/R differ";   // two known sets: an unfinished switch
  if (_base.unsaved(0) || _base.unsaved(1)) return "Not stored";
  for (int i = 0; i < 2; i++) if (_base.unread(i) && !read(i)) return "Not read";
  if (noTiming && timingBad()) return "Not read";   // silent, and it may run a preset
  return "Not on BASE";
}

TimingControl::Mark TimingControl::mark() const {
  if (!_base.have()) return Mark::None;
  if (switching()) return Mark::Switching;
  if (_base.unsaved(0) || _base.unsaved(1) || settingsBad()) return Mark::Bad;
  for (int i = 0; i < 2; i++)                // not read since BASE was changed, or off in something: until it is read
    if (_sw.fitted(i) && (_base.unread(i) || _base.offUnknown(i)) && !read(i)) return Mark::Bad;
  const Set l = shown(0), r = shown(1);
  const Set U = PresetSwitch::UNKNOWN;
  if (l == PresetSwitch::OTHER || r == PresetSwitch::OTHER) return Mark::Bad;
  if (_sw.running() && ((_sw.fitted(0) && _sw.running(0) == U) || (_sw.fitted(1) && _sw.running(1) == U))) {
    // A side that doesn't say: fine while it was last seen on BASE, or just not read yet.
    return (timingOff() || interrupted()) && millis() - _beginMs > UNKNOWN_MS ? Mark::Bad : Mark::None;
  }
  if (l != U && r != U && l != r) return Mark::Bad;
  const Set s = l != U ? l : r;
  return s == U || s == PresetSwitch::BASE ? Mark::None : Mark::Preset;
}

void TimingControl::log(const char* fmt, ...) {
  if (!_log) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  _log(_ctx, buf);
}
