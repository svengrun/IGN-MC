// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BaseConfig.h"
#include <Arduino.h>
#include <Preferences.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr const char* NS = "base";
constexpr const char* KEY = "b";
constexpr const char* KEY_PRESETS = "p";
constexpr const char* KEY_MARKS = "m";
constexpr uint8_t VERSION = 1;
constexpr uint16_t ALL_MARKS = 0x55;      // the left's; << 1 = the right's
constexpr const char* SIDE[2] = {"Left", "Right"};
constexpr int FIELD[] = {ConfigPoller::SHIFT, ConfigPoller::MAX_ADV, ConfigPoller::MAX_RPM,
                         ConfigPoller::DELAY, ConfigPoller::PPR, ConfigPoller::LED};

struct BaseBlob {                            // as kept in NVS
  uint8_t  version;
  int8_t   shift;
  uint8_t  maxAdv, maxRpm, delay, ppr, led, spare;
  uint16_t number;
};
struct PresetBlob {
  uint8_t version, on;
  struct { uint8_t used, adv; int8_t shift; uint8_t color; char name[BaseConfig::NAME_LEN + 1]; } p[2];
};

bool refuse(const char** why, const char* text) { if (why) *why = text; return false; }
float deg(int steps) { return Emag::stepsToDeg(steps); }

int fieldOf(const BaseConfig::Values& v, int field) {
  switch (field) {
    case ConfigPoller::SHIFT:   return v.s.shift;
    case ConfigPoller::MAX_ADV: return v.s.maxAdv;
    case ConfigPoller::MAX_RPM: return v.s.maxRpm;
    case ConfigPoller::DELAY:   return v.s.delay;
    case ConfigPoller::PPR:     return v.s.ppr;
    default:                    return v.led;
  }
}

bool same(const BaseConfig::Values& a, const BaseConfig::Values& b) {
  for (int f : FIELD) if (fieldOf(a, f) != fieldOf(b, f)) return false;
  return true;
}

void describe(char* out, size_t n, const BaseConfig::Values& v) {
  snprintf(out, n, "shift %.1f, max ADV %.1f deg, max RPM %u, delay %u, ppr %u, LED %u", deg(v.s.shift),
           deg(v.s.maxAdv), Emag::rpmLimit(v.s.maxRpm), v.s.delay, v.s.ppr, v.led);
}

// Upper case, without blanks at the ends. False + why if it isn't a name.
bool cleanName(char out[BaseConfig::NAME_LEN + 1], const char* in, const char** why) {
  while (*in == ' ') in++;
  size_t n = strlen(in);
  while (n && in[n - 1] == ' ') n--;
  if (n == 0) return refuse(why, "A preset needs a name");
  if (n > BaseConfig::NAME_LEN) return refuse(why, "Name too long: 8 characters at most");
  for (size_t i = 0; i < n; i++) {
    const unsigned char c = (unsigned char)in[i];
    if (c > 126 || !(isalnum(c) || c == ' ' || c == '-')) return refuse(why, "Names: letters, digits, space and hyphen only");
    out[i] = (char)toupper(c);
  }
  out[n] = 0;
  if (!strcmp(out, "BASE") || !strcmp(out, "OFF")) return refuse(why, "BASE and OFF can't be preset names");
  return true;
}
}  // namespace

const char* BaseConfig::colorName(uint8_t c) {
  static const char* const NAMES[COLORS] = {"yellow", "green", "orange", "purple", "cyan", "white"};
  return c < COLORS ? NAMES[c] : "?";
}

const char* BaseConfig::fieldName(int f) {
  switch (f) {
    case ConfigPoller::SHIFT:   return "ADV shift";
    case ConfigPoller::MAX_ADV: return "Max ADV";
    case ConfigPoller::MAX_RPM: return "Max RPM";
    case ConfigPoller::DELAY:   return "Start delay";
    case ConfigPoller::PPR:     return "Tach ppr";
    default:                    return "LED mode";
  }
}

void BaseConfig::valueText(char* out, size_t len, int f, const Values& v) {
  static const char* const LED[] = {"Kill", "Mode", "Diag", "Sens"};
  const int x = fieldOf(v, f);
  if (f == ConfigPoller::SHIFT || f == ConfigPoller::MAX_ADV) snprintf(out, len, "%.1f", deg(x));
  else if (f == ConfigPoller::MAX_RPM) snprintf(out, len, "%u", Emag::rpmLimit(v.s.maxRpm));
  else if (f == ConfigPoller::LED && x <= ConfigPoller::LED_MAX) snprintf(out, len, "%s", LED[x]);
  else snprintf(out, len, "%d", x);
}

void BaseConfig::begin(ConfigPoller& poller, LogFn log, void* ctx) {
  _poller = &poller;
  _log = log;
  _ctx = ctx;
  Preferences nvs;
  nvs.begin(NS, true);
  BaseBlob b;
  if (nvs.getBytesLength(KEY) == sizeof(b) && nvs.getBytes(KEY, &b, sizeof(b)) == sizeof(b) && b.version == VERSION) {
    const char* why;
    _base = {{b.shift, b.maxAdv, b.maxRpm, b.delay, b.ppr}, b.led};
    _number = b.number;
    _have = ConfigPoller::valid(_base.s, &why) && _base.led <= ConfigPoller::LED_MAX;
  }
  PresetBlob p;
  if (nvs.getBytesLength(KEY_PRESETS) == sizeof(p) && nvs.getBytes(KEY_PRESETS, &p, sizeof(p)) == sizeof(p) &&
      p.version == VERSION) {
    _on = p.on;
    for (int i = 0; i < 2; i++) {
      p.p[i].name[NAME_LEN] = 0;
      _p[i].color = p.p[i].color < COLORS ? p.p[i].color : (uint8_t)YELLOW;
      _p[i].used = p.p[i].used && cleanName(_p[i].name, p.p[i].name, nullptr);
      _p[i].timing = {p.p[i].adv, p.p[i].shift};
    }
  }
  uint16_t m;
  if (nvs.getBytesLength(KEY_MARKS) == sizeof(m) && nvs.getBytes(KEY_MARKS, &m, sizeof(m)) == sizeof(m)) _marks = _have ? m : 0;
  nvs.end();
  for (int i = 0; i < 2; i++) {
    if (unsaved(i)) _poller->setToStore(i);
    if (!(marks() & OFF_TIMING << i)) continue;   // may run another timing: until it is read
    _side[i].set = PresetSwitch::OTHER;
    _side[i].mask = TIMING_BITS;
  }
  char d[112];
  describe(d, sizeof(d), _base);
  if (_have) this->log("BASE %u: %s", _number, d);
  else       this->log("No BASE stored");
  if (!fitted(0) || !fitted(1)) this->log("Only the %s ignition is fitted", fitted(0) ? "left" : "right");
  for (int i = 0; i < 2; i++)
    if (marks() & ALL_MARKS << i) this->log("%s: not known to have BASE", SIDE[i]);
  if (switchCut()) this->log("The restart cut off a timing switch");
}

bool BaseConfig::setFitted(uint8_t sides) {
  if (_poller->writing()) return false;
  uint16_t m = _marks;
  bool changed = false;
  for (int i = 0; i < 2; i++) {
    const bool on = sides >> i & 1;
    if (on == fitted(i)) continue;
    changed = true;
    _poller->setFitted(i, on);
    _side[i] = Side();
    m &= ~((ALL_MARKS & ~UNSAVED) << i);   // an unfinished write counts again when it is back
    if (on && _have) m |= UNREAD << i;
    if (on && m & UNSAVED << i) _poller->setToStore(i);
  }
  setMarks(m);
  if (changed) log("Ignitions fitted: %s", sides == 3 ? "both" : sides == 1 ? "left only" : "right only");
  return true;
}

// ---- BASE ---------------------------------------------------------------------

bool BaseConfig::readValues(int side, Values& out) const {
  if (!_poller->live(side) || !_poller->have(side, ConfigPoller::LED) ||
      !_poller->settings(side, out.s, UINT32_MAX)) return false;
  out.led = _poller->raw(side, ConfigPoller::LED);
  return true;
}

bool BaseConfig::readTwice(int side) const {
  for (int f : FIELD) if (!_poller->twice(side, (ConfigPoller::Field)f)) return false;
  return _poller->live(side);
}

// Complete, read twice, and not a preset's.
bool BaseConfig::readable(int side, Values& v, const char** why) const {
  if (!_poller->running()) return refuse(why, "Config page not shown on the device");
  if (_poller->writing()) return refuse(why, "A write is running");
  if (!_poller->complete(side) || !readValues(side, v))
    return refuse(why, side ? "Right settings not read recently" : "Left settings not read recently");
  if (v.led > ConfigPoller::LED_MAX) return refuse(why, side ? "Right LED mode invalid" : "Left LED mode invalid");
  if (presetTiming({v.s.maxAdv, v.s.shift})) return refuse(why, "A preset's timing is running");
  return true;
}

bool BaseConfig::canTake(int side, const char** why) const {
  Values v;
  const char* no = "";
  if (!readable(side, v, why)) return false;
  return ConfigPoller::valid(v.s, &no) || refuse(why, no);
}

bool BaseConfig::sidesEqual() const {
  if (!fitted(0) || !fitted(1)) return canTake(fitted(0) ? 0 : 1);
  Values l, r;
  return canTake(0) && canTake(1) && readValues(0, l) && readValues(1, r) && same(l, r);
}

bool BaseConfig::take(int side, const char** why) {
  Values v;
  if (!canTake(side, why) || !readValues(side, v)) return false;
  return store(v, fitted(0) && fitted(1) && sidesEqual() ? "from both ignitions" : side ? "from the right ignition" : "from the left ignition", why);
}

bool BaseConfig::presetTiming(const Timing& t) const {
  if (!_have || t == baseTiming()) return false;
  for (const Preset& p : _p) if (p.used && p.timing == t) return true;
  return false;
}

uint16_t BaseConfig::marks() const {
  return _marks & ((fitted(0) ? ALL_MARKS : 0) | (fitted(1) ? ALL_MARKS << 1 : 0));   // without SWITCHING
}

void BaseConfig::setMarks(uint16_t m) {
  if (m == _marks) return;
  _marks = m;
  Preferences nvs;
  nvs.begin(NS, false);
  nvs.putBytes(KEY_MARKS, &m, sizeof(m));
  nvs.end();
}

bool BaseConfig::set(const ConfigPoller::Settings& s, const char** why, uint8_t given) {
  if (!_poller->running()) return refuse(why, "Config page not shown on the device");
  if (_poller->writing()) return refuse(why, "A write is running");
  Values v = _base;
  if (!_have) {                              // the rest: only what the ignitions agree on
    int found = -1;
    for (int i = 0; i < 2; i++) {
      if (!_poller->live(i)) continue;
      Values now;
      if (!readable(i, now, why)) return false;   // a value out of range can be corrected
      if (found >= 0)
        for (int f : FIELD) {
          if (given >> f & 1 || fieldOf(now, f) == fieldOf(v, f)) continue;
          return refuse(why, f == ConfigPoller::LED ? "LED modes differ: use left or right as BASE first"
                                                    : "Left and right differ: use one of them as BASE first");
        }
      v = now;
      found = i;
    }
    if (found < 0) return refuse(why, "No answer from the ignitions");
  }
  if (given >> ConfigPoller::SHIFT & 1)   v.s.shift = s.shift;
  if (given >> ConfigPoller::MAX_ADV & 1) v.s.maxAdv = s.maxAdv;
  if (given >> ConfigPoller::MAX_RPM & 1) v.s.maxRpm = s.maxRpm;
  if (given >> ConfigPoller::DELAY & 1)   v.s.delay = s.delay;
  if (given >> ConfigPoller::PPR & 1)     v.s.ppr = s.ppr;
  if (!ConfigPoller::valid(v.s, why)) return false;
  return (_have && same(v, _base)) || store(v, "from the web page", why);
}

bool BaseConfig::store(const Values& v, const char* from, const char** why) {
  BaseBlob b;
  memset(&b, 0, sizeof(b));
  b.version = VERSION;
  b.shift = v.s.shift;
  b.maxAdv = v.s.maxAdv;
  b.maxRpm = v.s.maxRpm;
  b.delay = v.s.delay;
  b.ppr = v.s.ppr;
  b.led = v.led;
  b.number = _number + 1;
  Preferences nvs;
  nvs.begin(NS, false);
  const bool ok = nvs.putBytes(KEY, &b, sizeof(b)) == sizeof(b);
  nvs.end();
  if (!ok) {                                 // the old one stays, here too
    log("BASE could not be stored on this unit");
    return refuse(why, "BASE could not be stored on this unit");
  }
  _base = v;
  _have = true;
  _number++;
  char d[112];
  describe(d, sizeof(d), v);
  log("BASE %u stored on this unit %s: %s", _number, from, d);
  for (int i = 0; i < 2; i++) {              // compared with the new one from now on
    if (!fitted(i)) continue;
    Side& s = _side[i];                      // (now: a write starting next holds update() back)
    Values now;
    s.haveLogged = false;
    if (readTwice(i) && readValues(i, now)) { find(i, now); continue; }
    s.fresh = false;                         // silent or not read yet: by what it had
    s.mask = s.haveVals ? compare(s.vals) : 0;
    s.set = s.haveVals ? setOf(s.mask, {s.vals.s.maxAdv, s.vals.s.shift}) : (Set)PresetSwitch::UNKNOWN;
    setMarks(_marks | UNREAD << i);
  }
  return true;
}

bool BaseConfig::write(uint8_t sides, const char** why) {
  if (!_have) return refuse(why, "No BASE stored");
  if (!_poller->write(_base.s, _base.led, sides, why)) return false;
  setMarks(_marks | UNSAVED * (sides & 3));            // before the first setting is sent (ConfigPoller::update())
  return true;
}

bool BaseConfig::backToBase(const char** why) {
  if (!_have) return refuse(why, "No BASE stored");
  const char* no = "";
  if (!_poller->restoreTiming(_base.s.shift, _base.s.maxAdv, &no)) return refuse(why, no);
  log("Going back to BASE (max ADV %.1f, shift %.1f deg), nothing stored", deg(_base.s.maxAdv), deg(_base.s.shift));
  return true;
}

// ---- what the ignitions run -------------------------------------------------------

uint8_t BaseConfig::compare(const Values& v) const {
  uint8_t mask = 0;
  for (int f : FIELD) if (fieldOf(v, f) != fieldOf(_base, f)) mask |= 1 << f;
  return mask;
}

BaseConfig::Set BaseConfig::setOf(uint8_t mask, const Timing& t) const {
  if (!mask) return PresetSwitch::BASE;
  if (!(mask & ~TIMING_BITS))
    for (int i = 0; i < 2; i++) if (usable(i) && _p[i].timing == t) return (Set)(PresetSwitch::PRESET1 + i);
  return PresetSwitch::OTHER;
}

void BaseConfig::find(int side, const Values& v) {
  Side& s = _side[side];
  s.vals = v;
  s.haveVals = true;
  uint16_t m = _marks & ~((UNREAD | OFF_TIMING | OFF_SETTING) << side);
  if (!_have) { setMarks(m); return; }
  s.fresh = true;
  s.mask = compare(v);
  s.set = setOf(s.mask, {v.s.maxAdv, v.s.shift});
  if (s.set == PresetSwitch::OTHER) {
    if (s.mask & TIMING_BITS)  m |= OFF_TIMING << side;
    if (s.mask & ~TIMING_BITS) m |= OFF_SETTING << side;
  }
  setMarks(m);
  if (s.haveLogged && same(s.logged, v)) return;
  s.haveLogged = true;
  s.logged = v;
  if (s.set != PresetSwitch::OTHER) {
    log("%s runs %s", SIDE[side], name(s.set));
    return;
  }
  logDiff(side, s.mask, v);
}

void BaseConfig::logDiff(int side, uint8_t mask, const Values& v) {
  char d[160] = "";
  for (int f : FIELD) {
    if (!(mask >> f & 1)) continue;
    char now[8], want[8];
    valueText(now, sizeof(now), f, v);
    valueText(want, sizeof(want), f, _base);
    const size_t n = strlen(d);
    snprintf(d + n, sizeof(d) - n, "%s%s %s (BASE %s)", n ? ", " : "", fieldName(f), now, want);
  }
  log("%s not on BASE: %s", SIDE[side], d);
}

void BaseConfig::update() {
  if (!_poller) return;
  for (int i = 0; i < 2; i++)
    if (unsaved(i) && !_poller->toStore(i)) {  // all six confirmed twice and stored
      setMarks(_marks & ~(ALL_MARKS << i));
      find(i, _base);
    }
  if (!_poller->running()) return;
  for (int i = 0; i < 2; i++) {
    Values v;
    // Page just opened, or silent; during a write the readings are a mix of old and new.
    if (_poller->writing() || !readValues(i, v)) _side[i].fresh = false;
    else if (readTwice(i)) find(i, v);       // a lost or damaged reply keeps the last result
  }
  if (switchCut() && (_side[0].fresh || !fitted(0)) && (_side[1].fresh || !fitted(1))) setSwitching(false);   // the Config page says it all
}

BaseConfig::Set BaseConfig::run(int side) const {
  Values v;
  if (_poller->running() && (!_side[side].fresh || _poller->writing() || !readValues(side, v))) return PresetSwitch::UNKNOWN;
  return _side[side].set;
}

uint8_t BaseConfig::toWrite() const {
  uint8_t sides = 0;
  for (int i = 0; _have && i < 2; i++)
    if (run(i) == PresetSwitch::OTHER || (_poller->toStore(i) && _poller->live(i))) sides |= 1 << i;
  if (!sides) return 0;
  for (int i = 0; i < 2; i++)                // then a preset on the other side goes too
    if (run(i) == PresetSwitch::PRESET1 || run(i) == PresetSwitch::PRESET2) sides |= 1 << i;
  return sides;
}

void BaseConfig::note(int side, const Timing& t) {
  if (!_have || !fitted(side)) return;
  Side& s = _side[side];
  const Timing b = baseTiming();
  s.mask &= ~TIMING_BITS;                    // the other settings: as last read on the Config page
  if (t.shift != b.shift)   s.mask |= 1 << ConfigPoller::SHIFT;
  if (t.maxAdv != b.maxAdv) s.mask |= 1 << ConfigPoller::MAX_ADV;
  s.set = setOf(s.mask, t);
  s.haveLogged = false;
  s.vals.s.maxAdv = t.maxAdv;                // (counts only with haveVals)
  s.vals.s.shift = t.shift;
  const bool off = s.set == PresetSwitch::OTHER && s.mask & TIMING_BITS;
  setMarks(off ? _marks | OFF_TIMING << side : _marks & ~(OFF_TIMING << side));
}

void BaseConfig::found(int side, uint8_t maxRpm, uint8_t ppr) {
  if (!_have || !fitted(side)) return;
  Side& s = _side[side];
  constexpr uint8_t BITS = 1 << ConfigPoller::MAX_RPM | 1 << ConfigPoller::PPR;
  s.vals.s.maxRpm = maxRpm;                  // (counts only with haveVals)
  s.vals.s.ppr = ppr;
  s.mask &= ~BITS;
  if (maxRpm != _base.s.maxRpm) s.mask |= 1 << ConfigPoller::MAX_RPM;
  if (ppr != _base.s.ppr)       s.mask |= 1 << ConfigPoller::PPR;
  s.set = setOf(s.mask, {s.vals.s.maxAdv, s.vals.s.shift});
  s.haveLogged = false;
  if (s.mask & ~TIMING_BITS) setMarks(_marks | OFF_SETTING << side);
  else if (s.haveVals)       setMarks(_marks & ~(OFF_SETTING << side));   // else it may be the start delay or LED mode
  if (s.mask & BITS) logDiff(side, s.mask & BITS, s.vals);
  else log("%s: max RPM and tach ppr as BASE", SIDE[side]);
}

BaseConfig::Set BaseConfig::lastRunning(int side) const {
  const Side& s = _side[side];
  const uint8_t m = s.mask & RUNNING;
  return m == s.mask ? s.set : setOf(m, {s.vals.s.maxAdv, s.vals.s.shift});
}

BaseConfig::Set BaseConfig::lastTiming(int side) const {
  const Side& s = _side[side];
  if (s.set == PresetSwitch::UNKNOWN) return s.set;
  if (s.vals.s.maxAdv) return setOf(s.mask & TIMING_BITS, {s.vals.s.maxAdv, s.vals.s.shift});
  return marks() & OFF_TIMING << side ? PresetSwitch::OTHER : PresetSwitch::UNKNOWN;   // no values since this unit restarted
}

void BaseConfig::doubt(int side) {
  Side& s = _side[side];
  if (!_have || s.set != PresetSwitch::UNKNOWN) return;
  s.set = PresetSwitch::OTHER;
  s.mask = TIMING_BITS;
}

// ---- the presets ----------------------------------------------------------------

bool BaseConfig::usable(int i) const {
  return _have && _p[i].used && _p[i].timing != baseTiming() && PresetSwitch::fits(_p[i].timing, baseTiming());
}

bool BaseConfig::mayRunPreset() const {
  for (int i = 0; i < 2; i++) if (fitted(i) && run(i) != PresetSwitch::BASE) return _p[0].used || _p[1].used;
  return false;
}

const char* BaseConfig::name(Set s) const {
  if (s == PresetSwitch::BASE) return "BASE";
  if (s == PresetSwitch::PRESET1 || s == PresetSwitch::PRESET2) return _p[s - PresetSwitch::PRESET1].name;
  return s == PresetSwitch::OTHER ? "other settings" : "not read";
}

bool BaseConfig::savePresets(const Preset in[2], bool on, const char** why) {
  if (!_have) return refuse(why, "No BASE stored yet");
  // Like the settings: changed only while someone opened the Config page on the unit itself.
  if (!_poller->running()) return refuse(why, "Config page not shown on the device");
  if (_poller->writing()) return refuse(why, "A settings write is running: try again");
  // Changed under a running preset, its values would no longer be known as one.
  for (int i = 0; i < 2; i++) {
    Values v;
    if (readValues(i, v) && presetTiming({v.s.maxAdv, v.s.shift}))
      return refuse(why, "A timing preset is running: go back to BASE first");
    // A side that doesn't answer may run one.
    if ((_p[0].used || _p[1].used) && fitted(i) && !readTwice(i))
      return refuse(why, i ? "Right ignition not read: it may run a preset (not fitted? See Configuration)"
                           : "Left ignition not read: it may run a preset (not fitted? See Configuration)");
  }
  const Timing b = baseTiming();
  Preset p[2];
  for (int i = 0; i < 2; i++) {
    if (in[i].color >= COLORS) return refuse(why, "Unknown colour");
    p[i].color = in[i].color;
    if (!in[i].used) continue;
    p[i] = in[i];
    if (!cleanName(p[i].name, in[i].name, why) || !PresetSwitch::fits(in[i].timing, b, why)) return false;
    if (in[i].timing == b) return refuse(why, "A preset has the same values as BASE");
  }
  if (p[0].used && p[1].used) {
    if (!strcmp(p[0].name, p[1].name)) return refuse(why, "Both presets have the same name");
    if (p[0].timing == p[1].timing) return refuse(why, "Both presets have the same values");
  }
  if (on && !p[0].used && !p[1].used) return refuse(why, "No preset to switch to");
  PresetBlob out;                            // stored first: kept as they were if that fails
  memset(&out, 0, sizeof(out));
  out.version = VERSION;
  out.on = on;
  for (int i = 0; i < 2; i++) {
    out.p[i].used = p[i].used;
    out.p[i].adv = p[i].timing.maxAdv;
    out.p[i].shift = p[i].timing.shift;
    out.p[i].color = p[i].color;
    strcpy(out.p[i].name, p[i].name);
  }
  Preferences nvs;
  nvs.begin(NS, false);
  const bool ok = nvs.putBytes(KEY_PRESETS, &out, sizeof(out)) == sizeof(out);
  nvs.end();
  if (!ok) return refuse(why, "The presets could not be stored on this unit");
  for (int i = 0; i < 2; i++) {
    _p[i] = p[i];
    if (p[i].used) log("Timing preset %d: %s, max ADV %.1f, shift %.1f deg, %s", i + 1, p[i].name,
                       deg(p[i].timing.maxAdv), deg(p[i].timing.shift), colorName(p[i].color));
    else           log("Timing preset %d: none", i + 1);
  }
  _on = on;
  log("Timing presets saved, switching %s", on ? "allowed" : "off");
  for (Side& s : _side) s.haveLogged = false;   // named by the new ones from now on
  return true;
}

void BaseConfig::log(const char* fmt, ...) {
  if (!_log) return;
  char buf[240];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  _log(_ctx, buf);
}
