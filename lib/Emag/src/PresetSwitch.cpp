// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PresetSwitch.h"
#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include "ConfigPoller.h"   // the settings' ranges

namespace {
constexpr const char* SIDE[2] = {"Left", "Right"};
constexpr const char* VALUE[2] = {"max ADV", "ADV shift"};
constexpr char LETTER[] = {(char)Emag::Request::MaxAdvance, (char)Emag::Request::ConstellationShift,
                           (char)Emag::Request::MaxRpm, (char)Emag::Request::TachPpr};

bool due(uint32_t at) { return (int32_t)(millis() - at) >= 0; }
int  get(const PresetSwitch::Timing& t, uint8_t value) { return value ? t.shift : t.maxAdv; }
bool refuse(const char** why, const char* text) { if (why) *why = text; return false; }

bool inRange(const PresetSwitch::Timing& t) {
  return t.maxAdv >= ConfigPoller::ADV_MIN && t.maxAdv <= ConfigPoller::ADV_MAX &&
         t.shift >= ConfigPoller::SHIFT_MIN && t.shift <= ConfigPoller::SHIFT_MAX;
}
}  // namespace

// ---- the sets ---------------------------------------------------------------

bool PresetSwitch::setBase(const Timing& t, const char** why) {
  if (busy()) return refuse(why, "Timing switch running");
  if (!inRange(t)) return refuse(why, "BASE out of range");
  if (_have[BASE] && _set[BASE] == t) return true;
  clearBase();
  _set[BASE] = t;
  _have[BASE] = true;
  return true;
}

void PresetSwitch::clearBase() {
  if (busy()) return;
  for (bool& h : _have) h = false;
  _changes++;
}

bool PresetSwitch::fits(const Timing& t, const Timing& base, const char** why) {
  if (!inRange(t)) return refuse(why, "Out of range");
  if (abs(t.maxAdv - base.maxAdv) > MAX_DIFF || abs(t.shift - base.shift) > MAX_DIFF)
    return refuse(why, "Too far from BASE");
  return true;
}

bool PresetSwitch::setPreset(Set p, const Timing& t, const char** why) {
  if (p != PRESET1 && p != PRESET2) return refuse(why, "No such preset");
  if (busy()) return refuse(why, "Timing switch running");
  if (!_have[BASE]) return refuse(why, "No BASE stored");
  if (!fits(t, _set[BASE], why)) return false;
  for (int i = 0; i < SETS; i++)
    if (i != p && _have[i] && _set[i] == t) return refuse(why, i == BASE ? "Same as BASE" : "Same as the other preset");
  _set[p] = t;
  _have[p] = true;
  _changes++;
  return true;
}

bool PresetSwitch::clearPreset(Set p) {
  if (busy() || (p != PRESET1 && p != PRESET2)) return false;
  _have[p] = false;
  _changes++;
  return true;
}

PresetSwitch::Set PresetSwitch::setOf(const Timing& t) const {
  for (int i = 0; i < SETS; i++) if (_have[i] && _set[i] == t) return (Set)i;
  return OTHER;
}

// Also true halfway between two sets, as a failed switch leaves it.
bool PresetSwitch::fromSets(const Timing& t) const {
  bool adv = false, shift = false;
  for (int i = 0; i < SETS; i++) {
    if (!_have[i]) continue;
    adv |= _set[i].maxAdv == t.maxAdv;
    shift |= _set[i].shift == t.shift;
  }
  return adv && shift;
}

PresetSwitch::Set PresetSwitch::running(int side) const {
  return _sides[side].known ? setOf(_sides[side].now) : UNKNOWN;
}

PresetSwitch::Set PresetSwitch::active() const {
  const Set l = running(fitted(0) ? 0 : 1), r = running(fitted(1) ? 1 : 0);
  if (l == UNKNOWN || r == UNKNOWN) return UNKNOWN;
  return l == r ? l : OTHER;
}

// ---- may it switch ------------------------------------------------------------

bool PresetSwitch::live(int side) const {
  const uint32_t f = _sides[side].ign->lastFrameMs();
  return f != 0 && millis() - f <= LIVE_MS;
}

bool PresetSwitch::ready(const char** why) const {
  const bool noL = fitted(0) && !live(0), noR = fitted(1) && !live(1);
  if (noL && noR) return refuse(why, "No data from both");
  if (noL) return refuse(why, "No data from left");
  if (noR) return refuse(why, "No data from right");
  return true;
}

bool PresetSwitch::allowed(Set t, const char** why) const {
  if (!_running) return refuse(why, "Ignition data not running");
  if (_state == State::Switching) return refuse(why, "Timing switch running");
  if (!_have[BASE]) return refuse(why, "No BASE stored");
  if (!have(t)) return refuse(why, "Preset not set");
  if (t == BASE) return true;
  if (!ready(why)) return false;
  if (fitted(0) && fitted(1) && !_sides[0].known && !_sides[1].known) return refuse(why, "Reading timing");
  for (int i = 0; i < 2; i++) {
    if (!fitted(i)) continue;
    if (!_sides[i].known) return refuse(why, i ? "Reading right timing" : "Reading left timing");
    if (!fromSets(_sides[i].now)) return refuse(why, i ? "Right timing is no known set: BASE first" : "Left timing is no known set: BASE first");
  }
  return true;
}

bool PresetSwitch::start(Set t, const char** why) {
  if (!allowed(t, why)) return false;
  _target = t;
  _state = State::Switching;                 // begins once a side being read is done
  _msg[0] = 0;
  _changes++;
  return true;
}

int PresetSwitch::step() const {
  if (_state != State::Switching) return -1;
  if (_stage == Stage::Idle || !_switching) return 0;
  return _side == 1 || _stage == Stage::Between ? 2 : 1;
}

// ---- running ------------------------------------------------------------------

void PresetSwitch::begin() {
  _running = true;
  _stage = Stage::Idle;
  _state = State::Idle;
  _wait = false;
  _quietUntil = millis();
  for (Side& s : _sides) {
    s.known = s.restKnown = false;
    s.restFails = 0;
    s.readAt = millis();
    s.restarts = s.ign->streamRestarts();
  }
  _changes++;
}

void PresetSwitch::end() {
  if (!_running) return;
  if (_state == State::Switching) {
    snprintf(_msg, sizeof(_msg), "Stopped before it was done");
    _state = State::Failed;
  }
  _stage = Stage::Idle;
  _wait = false;
  _running = false;
  for (Side& s : _sides) s.known = s.restKnown = false;
  _changes++;
}

void PresetSwitch::forget(int side) {
  if (_sides[side].known) _changes++;
  _sides[side].known = false;
}

void PresetSwitch::watch() {
  for (int i = 0; i < 2; i++) {
    Side& s = _sides[i];
    if (!fitted(i)) { forget(i); s.restKnown = false; }
    if (s.ign->streamRestarts() != s.restarts) {   // silent for a while: maybe without power
      s.restarts = s.ign->streamRestarts();
      forget(i);
      s.restKnown = false;
      s.restFails = 0;
    }
  }
}

void PresetSwitch::update() {
  if (!_running) return;
  watch();
  if (_stage == Stage::Idle) {
    if (!due(_quietUntil)) return;
    if (_state == State::Switching) { _switching = true; _again = false; startSide(fitted(0) ? 0 : 1); return; }
    for (int i = 0; i < 2; i++)
      if ((!_sides[i].known || (!_sides[i].restKnown && _sides[i].restFails < REST_TRIES)) && live(i) && due(_sides[i].readAt)) { _switching = false; startSide(i); return; }
    return;
  }
  if (_stage == Stage::Between) {
    if (!due(_at)) return;
    if (_target != BASE) {
      const char* why = "";
      const bool back = (int32_t)(_sides[0].ign->lastFrameMs() - _resumeMs) >= 0 &&
                        (_sides[0].known || !_again);   // restarted twice: no more tries
      if (!back || !ready(&why)) {
        if (!due(_resumeMs + BACK_MS)) return;
        if (!back) why = "No data from left";
        snprintf(_msg, sizeof(_msg), "%s: right not switched", why);
        finish();
        return;
      }
      if (!_sides[0].known) { _again = true; startSide(0); return; }   // its stream was restarted
    }
    startSide(1);
    return;
  }
  if (_wait) {
    if (!_got && millis() - _askMs <= REPLY_MS) return;
    _wait = false;
    answered(_got);
    return;
  }
  if (due(_at)) act();
}

void PresetSwitch::startSide(int side) {
  _side = side;
  _stage = Stage::Off;
  _tries = _fails = _rounds = _doubts = 0;
  _value = ADV;
  _wake = _sent = _wait = _haveBefore = false;
  _at = millis();
}

void PresetSwitch::send(const Emag::Command& c, uint32_t gapMs) {
  _sides[_side].ign->send(c);
  _at = millis() + gapMs;
}

void PresetSwitch::ask() {
  _got = false;
  send(Emag::request((Emag::Request)LETTER[_value]), 0);
  _askMs = millis();
  _wait = true;
}

void PresetSwitch::act() {
  if (_stage == Stage::Off) {
    _sides[_side].ign->setStreamMode(Emag::StreamMode::Off);
    _at = millis() + OFF_GAP_MS;
    _stage = Stage::Read;
    return;
  }
  if (_wake) { _wake = false; send(Emag::bypassSetup(), OFF_GAP_MS); return; }
  if (_stage == Stage::Send && !_sent) {
    _sent = true;
    forget(_side);                           // until it is read back
    const int v = get(_set[_target], _value);
    send(_value == ADV ? Emag::maxAdvance((uint8_t)v) : Emag::constellationShift((int8_t)v), CMD_GAP_MS);
    return;
  }
  ask();
}

void PresetSwitch::line(int side, const char* text) {
  char letter;
  uint8_t raw;
  if (!_wait || side != _side || !Emag::parseReply(text, letter, raw) || letter != LETTER[_value]) return;
  _raw = raw;
  _got = true;
}

void PresetSwitch::answered(bool got) {
  _at = millis() + CMD_GAP_MS;
  if (_stage == Stage::Rest) { restAnswered(got, _raw); return; }
  const int v = _value == ADV ? _raw : Emag::shiftSteps(_raw);
  char why[48];

  if (_stage == Stage::Send) {
    _sent = false;
    if (got && v == get(_set[_target], _value)) {
      if (++_orderPos < _orderLen) _value = _order[_orderPos];
      else { _stage = Stage::Final; _value = ADV; }
    } else if (++_fails >= TRIES) {
      snprintf(why, sizeof(why), "%s %s not confirmed", SIDE[_side], VALUE[_value]);
      endSide(why);
    } else {
      // Not just sent again: if it restarted, the value that went down is back up, and this
      // one would come on top of it. Both are read, and what differs is planned anew.
      _stage = Stage::Read;
      _value = ADV;
      _wake = !got;
    }
    return;
  }

  if (!got) {
    if (++_tries < TRIES) {                  // it may have restarted: "/*" first, and both values again
      _wake = true;
      _value = ADV;
      _haveBefore = false;
      return;
    }
    forget(_side);
    snprintf(why, sizeof(why), "%s ignition doesn't answer", SIDE[_side]);
    endSide(why);
    return;
  }
  if (_value == ADV) { _read.maxAdv = (uint8_t)v; _value = SHIFT; return; }
  _tries = 0;                                // only with both read: a lost reply starts with max ADV again
  _read.shift = (int8_t)v;
  _value = ADV;
  pairRead();
}

void PresetSwitch::pairRead() {
  Side& s = _sides[_side];
  char why[48];
  if (_stage == Stage::Final && _read == _set[_target]) {
    s.known = true;
    s.now = _read;
    _changes++;
    endSide(nullptr);
    return;
  }
  if (_stage == Stage::Final) {              // not what was confirmed a moment ago
    _stage = Stage::Read;
    if (++_rounds >= ROUNDS) {
      forget(_side);
      snprintf(why, sizeof(why), "%s timing didn't stay", SIDE[_side]);
      endSide(why);
      return;
    }
  }
  // Replies have no checksum: values that are no set count only once read twice.
  if (setOf(_read) == OTHER && !(_haveBefore && _before == _read)) {
    _before = _read;
    _haveBefore = true;
    if (++_doubts > DOUBTS) {
      forget(_side);
      snprintf(why, sizeof(why), "%s timing reads differently each time", SIDE[_side]);
      endSide(why);
    }
    return;
  }
  _haveBefore = false;
  if (!s.known || s.now != _read) _changes++;
  s.known = true;
  s.now = _read;
  if (!_switching) {
    if (s.restKnown || s.restFails >= REST_TRIES) { endSide(nullptr); return; }
    _stage = Stage::Rest;                    // the stream is off anyway
    _value = MAX_RPM;
    _doubts = 0;
    return;
  }
  planSends(_read);
}

// Max RPM and ppr of the side being read. A failure leaves the timing as read.
void PresetSwitch::restAnswered(bool got, uint8_t raw) {
  if (!got) {
    if (++_tries >= TRIES) { endRest(false); return; }
    _wake = true;                            // it may have restarted: both again
    _value = MAX_RPM;
    _haveBefore = false;
    return;
  }
  (_value == MAX_RPM ? _readRest.maxRpm : _readRest.ppr) = raw;
  if (++_value < VALUES) return;
  _value = MAX_RPM;
  // As above: other values than BASE's count only once read twice.
  if (!(_readRest == _wantRest) && !(_haveBefore && _beforeRest == _readRest)) {
    _beforeRest = _readRest;
    _haveBefore = true;
    if (++_doubts > DOUBTS) endRest(false);
    return;
  }
  endRest(true);
}

void PresetSwitch::endRest(bool ok) {
  Side& s = _sides[_side];
  if (ok) {
    s.rest = _readRest;
    s.restKnown = true;
    s.restReads++;
    _changes++;
  } else {
    s.restFails++;
  }
  endSide(nullptr);
  if (!ok) s.readAt = _resumeMs + RECHECK_MS;
}

// What differs from the target: values that go down first.
void PresetSwitch::planSends(const Timing& from) {
  _orderLen = _orderPos = 0;
  for (int up = 0; up < 2; up++)
    for (uint8_t v : {ADV, SHIFT}) {
      const int d = get(_set[_target], v) - get(from, v);
      if (up ? d > 0 : d < 0) _order[_orderLen++] = v;
    }
  _sent = false;
  if (_orderLen) { _stage = Stage::Send; _value = _order[0]; }
  else           { _stage = Stage::Final; _value = ADV; }
}

void PresetSwitch::endSide(const char* failure) {
  Side& s = _sides[_side];
  s.ign->setStreamMode(Emag::StreamMode::Hex);
  _resumeMs = millis();
  _quietUntil = _resumeMs + SIDE_GAP_MS;
  _wait = false;
  if (failure) s.readAt = _resumeMs + RECHECK_MS;
  if (!_switching) { _stage = Stage::Idle; return; }
  if (failure) {
    const size_t n = strlen(_msg);
    snprintf(_msg + n, sizeof(_msg) - n, "%s%s", n ? "; " : "", failure);
  }
  if (_side == 1 || !fitted(1)) { finish(); return; }
  if (failure && _target != BASE) {
    const size_t n = strlen(_msg);
    snprintf(_msg + n, sizeof(_msg) - n, ": right not switched");
    finish();
    return;
  }
  _stage = Stage::Between;
  _at = _quietUntil;
}

void PresetSwitch::finish() {
  _stage = Stage::Idle;
  _state = _msg[0] ? State::Failed : State::Done;
  _changes++;
}
