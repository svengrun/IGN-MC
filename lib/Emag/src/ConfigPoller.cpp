// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ConfigPoller.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr Emag::Request REQUEST[ConfigPoller::FIELDS] = {
  Emag::Request::ConstellationShift, Emag::Request::MaxAdvance, Emag::Request::MaxRpm,
  Emag::Request::CycleDelay, Emag::Request::TachPpr, Emag::Request::AngularPosition,
  Emag::Request::FirmwareRev, Emag::Request::LedMode,
};
// Asked for in each sweep, both sides: the settings, then the firmware rev
// (web page only). The firmware rev never changes: once a side has answered
// it, it is kept until power-off and not asked again.
constexpr ConfigPoller::Field SWEEP[] = {
  ConfigPoller::SHIFT, ConfigPoller::MAX_ADV, ConfigPoller::MAX_RPM, ConfigPoller::DELAY,
  ConfigPoller::PPR, ConfigPoller::FW, ConfigPoller::LED,
  ConfigPoller::LED,   // twice: the LED mode can become BASE, so one damaged reply must not count
  // Second round, only for what two readings in a row don't agree on yet.
  ConfigPoller::SHIFT, ConfigPoller::MAX_ADV, ConfigPoller::MAX_RPM, ConfigPoller::DELAY,
  ConfigPoller::PPR, ConfigPoller::LED,
};
constexpr int SECOND_ROUND = 8 * 2;        // its first step (each entry: left, right)
constexpr const char* NAME[ConfigPoller::SETTINGS] = {"ADV shift", "max ADV", "max RPM", "start delay", "ppr"};
const char* NAME_OF(int f) { return f == ConfigPoller::LED ? "LED mode" : NAME[f]; }
// The settings in write order.
constexpr ConfigPoller::Field WRITE_ORDER[] = {
  ConfigPoller::MAX_RPM, ConfigPoller::MAX_ADV, ConfigPoller::SHIFT,
  ConfigPoller::DELAY, ConfigPoller::LED, ConfigPoller::PPR,
};
constexpr int SWEEP_LEN = sizeof(SWEEP) / sizeof(SWEEP[0]) * 2;

int fieldOf(char letter) {
  for (int f = 0; f < ConfigPoller::FIELDS; f++)
    if ((char)REQUEST[f] == letter) return f;
  return -1;
}

uint8_t rawOf(const ConfigPoller::Settings& s, int f) {
  switch (f) {
    case ConfigPoller::SHIFT:   return Emag::shiftRaw(s.shift);
    case ConfigPoller::MAX_ADV: return s.maxAdv;
    case ConfigPoller::MAX_RPM: return s.maxRpm;
    case ConfigPoller::DELAY:   return s.delay;
    default:                    return s.ppr;
  }
}
}  // namespace

void ConfigPoller::start() {
  for (Side& s : _sides) {
    for (int f = 0; f < FIELDS; f++)
      if (f != FW) s.have[f] = false;           // the firmware rev is kept
    s.lastReply = 0;
    s.ign->port().flushInput();
  }
  _running = true;
  _step = 0;
  _enterMs = millis();
  _cfgIndex = 0;
  _cfgAt = 0;
  _propSide = 0;
  _fastProps = 0;
  _pending = false;
  _sentMs = 0;
  _retryI0 = -1;
  _changes++;
}

void ConfigPoller::stop() {
  if (writing()) failWrite("Stopped, Config page left (engine turning?)");
  _running = false;
  _changes++;
}

void ConfigPoller::setFitted(int side, bool on) {
  Side& s = _sides[side];
  if (on == fitted(side)) return;
  s.ign->setFitted(on);
  for (bool& h : s.have) h = false;
  s.lastReply = 0;
  s.toStore = false;
  _cfgSoon = true;
  _changes++;
}

bool ConfigPoller::live(int side) const {
  const uint32_t last = _sides[side].lastReply;
  return _running && last != 0 && millis() - last < NO_DATA_MS;
}

bool ConfigPoller::settings(int side, Settings& out, uint32_t maxAgeMs) const {
  const Side& s = _sides[side];
  const uint32_t now = millis();
  for (int f = 0; f < SETTINGS; f++)
    if (!s.have[f] || now - s.readMs[f] > maxAgeMs) return false;
  out.shift  = Emag::shiftSteps(s.raw[SHIFT]);
  out.maxAdv = s.raw[MAX_ADV];
  out.maxRpm = s.raw[MAX_RPM];
  out.delay  = s.raw[DELAY];
  out.ppr    = s.raw[PPR];
  return true;
}

bool ConfigPoller::complete(int side) const {
  const Side& s = _sides[side];
  Settings cur;
  for (int f = 0; f < SETTINGS; f++)
    if (!s.twice[f]) return false;
  return live(side) && settings(side, cur) && s.have[LED] && s.twice[LED] && millis() - s.readMs[LED] <= FRESH_MS;
}

bool ConfigPoller::valid(const Settings& s, const char** why) {
  if (s.shift < SHIFT_MIN || s.shift > SHIFT_MAX)   { *why = "ADV shift out of range"; return false; }
  if (s.maxAdv < ADV_MIN || s.maxAdv > ADV_MAX)     { *why = "Max ADV out of range"; return false; }
  if (s.maxRpm > RPM_MAX)                           { *why = "Max RPM out of range"; return false; }
  if (s.delay > DELAY_MAX)                          { *why = "Start delay out of range"; return false; }
  if (s.ppr < PPR_MIN || s.ppr > PPR_MAX)           { *why = "Tach ppr out of range"; return false; }
  return true;
}

bool ConfigPoller::write(const Settings& v, uint8_t led, uint8_t sides, const char** why) {
  if (!_running) { *why = "Config page not shown on the device"; return false; }
  if (writing()) { *why = "A write is running"; return false; }
  if (!(sides & 3)) { *why = "Nothing to write"; return false; }
  if (!valid(v, why)) return false;
  if (led > LED_MAX) { *why = "LED mode invalid"; return false; }
  for (int i = 0; i < 2; i++)
    if ((sides >> i & 1) && !live(i)) {
      *why = i ? "Right ignition not answering" : "Left ignition not answering";
      return false;
    }
  _wVal = v;
  _wLed = led;
  for (int i = 0; i < 2; i++) {
    _wSide[i] = sides >> i & 1;
    if (_wSide[i]) _sides[i].toStore = true;
  }
  _wTiming = false;
  _wItems = sizeof(WRITE_ORDER) / sizeof(WRITE_ORDER[0]);
  for (int i = 0; i < _wItems; i++) _wOrder[i] = WRITE_ORDER[i];
  beginWrite("Writing");
  return true;
}

bool ConfigPoller::restoreTiming(int8_t shift, uint8_t maxAdv, const char** why) {
  if (!_running) { *why = "Config page not shown on the device"; return false; }
  if (writing()) { *why = "A write is running"; return false; }
  bool any = false;
  for (int i = 0; i < 2; i++) {
    const Side& s = _sides[i];
    _wSide[i] = false;
    if (!live(i) || !s.have[SHIFT] || !s.have[MAX_ADV]) continue;
    if (Emag::shiftSteps(s.raw[SHIFT]) == shift && s.raw[MAX_ADV] == maxAdv) continue;
    _wSide[i] = any = true;
  }
  if (!any) { *why = "No ignition to set back"; return false; }
  _wVal.shift = shift;
  _wVal.maxAdv = maxAdv;
  _wTiming = true;
  _wItems = 2;                             // their order: stepWrite(), per side
  beginWrite("Going back to BASE");
  return true;
}

void ConfigPoller::beginWrite(const char* msg) {
  _wCur = _wSide[0] ? 0 : 1;
  _wAbsent = (live(0) || !fitted(0) ? 0 : 1) | (live(1) || !fitted(1) ? 0 : 2);
  _wStep = 0;
  _wItem = 0;                    // a failed or stopped write can leave these behind
  _wTry = 0;
  _wPhase = 0;
  _wAt = millis() + GAP_MS;
  _pending = false;
  _wCount++;
  _wState = WriteState::Writing;
  _wMsg = msg;
  _changes++;
}

void ConfigPoller::finishWrite(WriteState s, const char* msg) {
  for (int i = 0; i < 2; i++)                // what was read before or during it no longer counts
    if (s == WriteState::Failed && _wSide[i]) for (bool& t : _sides[i].twice) t = false;
  _wState = s;
  _wMsg = msg;
  _wEndMs = millis();
  _cfgIndex = 0;                           // read everything again
  // The side that wasn't being written wasn't asked for anything meanwhile: not its silence.
  Side& other = _sides[1 - _wCur];
  if (other.lastReply) other.lastReply = _wEndMs;
  _changes++;
}

Emag::Command ConfigPoller::writeCommand(int f) const {
  const Settings& v = _wVal;
  switch (f) {
    case MAX_RPM: return Emag::maxRpmIndex(v.maxRpm);
    case MAX_ADV: return Emag::maxAdvance(v.maxAdv);
    case SHIFT:   return Emag::constellationShift(v.shift);
    case DELAY:   return Emag::cycleDelay(v.delay);
    case LED:     return Emag::ledMode((Emag::LedMode)_wLed);
    default:      return Emag::tachPpr(v.ppr);
  }
}

bool ConfigPoller::matches(int side, int f) const {
  const uint8_t raw = _sides[side].raw[f];
  if (f == SHIFT) return Emag::shiftSteps(raw) == _wVal.shift;   // 00 and FF both mean 0
  if (f == LED)   return raw == _wLed;
  return raw == rawOf(_wVal, f);
}

// Ends the write where it is, and says what was stored. Values sent without /W count in the
// P-Mag until its power-off.
void ConfigPoller::failWrite(const char* why) {
  if (_wTiming) {
    snprintf(_wBuf, sizeof(_wBuf), "%s: not back on BASE", why);
    finishWrite(WriteState::Failed, _wBuf);
    return;
  }
  const bool flashSent = _wStep == 2 && _wItem == 2 * _wItems && (_wPhase == 3 || _wTry > 0);
  snprintf(_wBuf, sizeof(_wBuf), "%s: %s%s %s%s", why, _wCur == 1 && _wSide[0] ? "left stored, " : "",
           _wCur ? "right" : "left", flashSent ? "may not be stored" : "not stored",
           _wCur == 0 && _wSide[1] ? ", right not written" : "");
  finishWrite(WriteState::Failed, _wBuf);
}

// One step per call when due. Per side: "/*", "/I0", then each setting is sent,
// read back and compared (up to WRITE_TRIES sends); /W only once all of them
// matched, and still did when asked for once more. A setting that never matches stops the write without /W.
void ConfigPoller::stepWrite() {
  // First every setting is sent and read back; then all are asked for once more, as an
  // ignition that restarted meanwhile has dropped the first ones.
  const bool recheck = _wItem >= _wItems;
  const int f = _wItem < 2 * _wItems ? _wOrder[_wItem % _wItems] : -1;
  if (_wPhase == 3) {                      // waiting for the "/W" echo
    if (!_wEchoSeen && millis() - _wAskMs <= REPLY_MS) return;
    if (_wEchoSeen) { afterFlash(); return; }
    if (++_wTry < WRITE_TRIES) {           // send /W again
      _wPhase = 0;
      _wAt = millis() + WRITE_GAP_MS;
      return;
    }
    failWrite(_wCur ? "Right /W not confirmed" : "Left /W not confirmed");
    return;
  }
  if (_wPhase == 2) {                      // waiting for the read-back
    const Side& s = _sides[_wCur];
    const bool got = s.have[f] && (int32_t)(s.readMs[f] - _wAskMs) >= 0;
    if (!got && millis() - _wAskMs <= REPLY_MS) return;
    _pending = false;
    if (got && matches(_wCur, f)) {
      _wItem++;
      _wTry = 0;
      _wPhase = 0;
    } else if (++_wTry < WRITE_TRIES) {
      _wPhase = 0;                         // send it again
    } else {
      char why[40];
      snprintf(why, sizeof(why), "%s %s not confirmed", _wCur ? "Right" : "Left", NAME_OF(f));
      failWrite(why);
      return;
    }
    _wAt = millis() + WRITE_GAP_MS;
    return;
  }
  if ((int32_t)(millis() - _wAt) < 0) return;
  EmagIgnition* ign = _sides[_wCur].ign;
  _sentMs = millis();
  if (_wStep == 0) { ign->send(Emag::bypassSetup()); _wStep = 1; _wAt = millis() + GAP_MS; return; }
  if (_wStep == 1) {
    ign->setStreamMode(Emag::StreamMode::Off);
    _wStep = 2; _wItem = 0; _wTry = 0; _wPhase = 0;
    if (_wTiming) {                        // the value that goes down first
      const bool shiftDown = _wVal.shift < Emag::shiftSteps(_sides[_wCur].raw[SHIFT]);
      _wOrder[0] = shiftDown ? SHIFT : MAX_ADV;
      _wOrder[1] = shiftDown ? MAX_ADV : SHIFT;
    }
    _wAt = millis() + GAP_MS;
    return;
  }
  if (f >= 0) {
    if (_wPhase == 0 && !recheck) {        // set
      ign->send(writeCommand(f));
      _wPhase = 1;
      _wAt = millis() + WRITE_GAP_MS;
    } else {                               // ask for it back
      ign->send(Emag::request(REQUEST[f]));
      _pending = true;
      _pendingSide = _wCur;
      _pendingLetter = (char)REQUEST[f];
      _wAskMs = millis();
      _wPhase = 2;
    }
    return;
  }
  if (_wTiming) { sideDone(); return; }    // RAM only: never /W
  ign->send(Emag::writeFlash());           // all confirmed; counts once echoed
  _wAskMs = millis();
  _wEchoSeen = false;
  _wPhase = 3;
}

void ConfigPoller::afterFlash() {
  _sides[_wCur].toStore = false;
  sideDone();
}

void ConfigPoller::sideDone() {
  _wTry = 0;
  _wPhase = 0;
  if (_wCur == 0 && _wSide[1]) {           // other side after the /W engine miss
    _wCur = 1;
    _wStep = 0;
    _wAt = millis() + SIDE_GAP_MS;
    return;
  }
  // Read back twice before /W. Only one side: said so.
  const char* msg = _wTiming ? "Back on BASE" : "Written and read back";
  if (_wTiming && _wAbsent) msg = _wAbsent == 1 ? "Right back on BASE, left didn't answer" : "Left back on BASE, right didn't answer";
  else if (!_wTiming && !((_wSide[0] || !fitted(0)) && (_wSide[1] || !fitted(1)))) msg = _wSide[0] ? "Left written and read back" : "Right written and read back";
  finishWrite(WriteState::Done, msg);
}

void ConfigPoller::runStartup() {
  static constexpr uint32_t AT[4] = {GAP_MS, 2 * GAP_MS, 3 * GAP_MS, 4 * GAP_MS};
  while (_step < 4 && millis() - _enterMs >= AT[_step]) {
    Side& s = _sides[_step / 2];
    if (_step % 2 == 0) { s.ign->send(Emag::bypassSetup()); s.bypassMs = millis(); }
    else                s.ign->setStreamMode(Emag::StreamMode::Off);
    _step++;
    _sentMs = millis();
  }
}

void ConfigPoller::readReplies(int side) {
  Side& s = _sides[side];
  for (int i = 0; i < 20; i++) {   // bounded so one chatty port can't stall the UI
    EmagIgnition::Event e = s.ign->poll();
    if (e == EmagIgnition::Event::None) break;
    if (e != EmagIgnition::Event::Line) continue;
    const char* l = s.ign->line();
    while (*l == ' ') l++;
    if (l[0] == '/' && l[1] == 'W' && (l[2] == 0 || l[2] == ' ')) {   // the /W echo
      if (_wState == WriteState::Writing && _wPhase == 3 && side == _wCur) _wEchoSeen = true;
      continue;
    }
    char letter;
    uint8_t value;
    if (!Emag::parseReply(s.ign->line(), letter, value)) continue;
    if (!_pending || side != _pendingSide || letter != _pendingLetter) continue;
    _pending = false;
    const int f = fieldOf(letter);
    if (f < 0) continue;
    if (!s.have[f] || s.raw[f] != value) _changes++;
    if (f != PROP) {
      s.twice[f] = s.have[f] && s.raw[f] == value;
      if (s.have[f] && !s.twice[f]) _cfgSoon = true;   // changed or damaged: don't wait for the next sweep
    }
    s.raw[f] = value;
    s.have[f] = true;
    s.readMs[f] = millis();
    heard(s);
    if (f == PPR && value >= PPR_MIN && value <= PPR_MAX && _pprCb) _pprCb(_pprCtx, side, value);
  }
}

void ConfigPoller::heard(Side& s) {
  const uint32_t now = millis();
  if (s.lastReply == 0 || now - s.lastReply >= NO_DATA_MS) {   // came back
    _changes++;
    _cfgSoon = true;                                           // read everything again soon
  }
  s.lastReply = now;
}

// A silent ignition may have been switched off: what was read before doesn't count when it
// comes back (its firmware doesn't change). (Not called during a write, when one side isn't asked.)
void ConfigPoller::dropSilent() {
  for (int i = 0; i < 2; i++) {
    Side& s = _sides[i];
    if (s.lastReply == 0 || millis() - s.lastReply < NO_DATA_MS) continue;
    s.lastReply = 0;
    for (int f = 0; f < FIELDS; f++)
      if (f != FW) s.have[f] = false;
    _changes++;
  }
}

// Sweep (L ADV shift, R ADV shift, L max ADV, ..., the second round), then prop angle
// alternating sides; the sweep repeats every REFRESH_MS.
void ConfigPoller::sendNext() {
  int side;
  Emag::Request r;
  while (_cfgIndex < SWEEP_LEN) {          // already known, or nobody there: don't ask
    const Field f = SWEEP[_cfgIndex / 2];
    if (fitted(_cfgIndex % 2) && !(f == FW ? _sides[_cfgIndex % 2].have[FW] : _cfgIndex >= SECOND_ROUND && twice(_cfgIndex % 2, f))) break;
    _cfgIndex++;
  }
  if (_cfgIndex < SWEEP_LEN) {
    if (_cfgIndex == (fitted(0) ? 0 : 1)) { _cfgAt = millis(); _cfgSoon = false; _fastProps = 2; }
    side = _cfgIndex % 2;
    r = REQUEST[SWEEP[_cfgIndex / 2]];
    _cfgIndex++;
  } else {
    side = fitted(_propSide) ? _propSide : _propSide ^ 1;
    r = Emag::Request::AngularPosition;
    _propSide ^= 1;
    if (_fastProps > 0) _fastProps--;
    if (millis() - _cfgAt >= (_cfgSoon ? RESWEEP_MS : REFRESH_MS)) _cfgIndex = 0;
  }
  _sides[side].ign->send(Emag::request(r));
  _pending = true;
  _pendingSide = side;
  _pendingLetter = (char)r;
  _sentMs = millis();
}

void ConfigPoller::update() {
  if (!_running) return;
  runStartup();
  readReplies(0);
  readReplies(1);
  if (_step < 4) return;

  if (_retryI0 >= 0) {          // finish a retry's "/*" + "/I0" pair first, also before a write
    if (millis() - _sentMs >= GAP_MS) retrySilent();
    return;
  }
  if (writing()) {
    stepWrite();
    return;
  }
  dropSilent();
  if (_pending && millis() - _sentMs > REPLY_MS) _pending = false;   // no answer: move on
  const uint32_t gap = (_cfgIndex < SWEEP_LEN || _fastProps > 0) ? GAP_MS : PROP_GAP_MS;
  if (_pending || millis() - _sentMs < GAP_MS) return;
  if (retrySilent()) return;
  if (millis() - _sentMs >= gap) sendNext();
}

// A P-Mag that isn't talking yet ignores requests until it gets "/*". A side
// without a reply for NO_DATA_MS gets "/*" and "/I0" again, at most every
// RETRY_MS, in place of the next request.
bool ConfigPoller::retrySilent() {
  if (_retryI0 >= 0) {                     // second half: "/I0", GAP_MS after "/*"
    _sides[_retryI0].ign->setStreamMode(Emag::StreamMode::Off);
    _retryI0 = -1;
    _sentMs = millis();
    return true;
  }
  for (int k = 0; k < 2; k++) {
    const int i = _retrySide;
    _retrySide ^= 1;                       // alternate, so one side can't starve the other
    Side& s = _sides[i];
    if (!fitted(i) || live(i) || millis() - s.bypassMs < RETRY_MS) continue;
    s.ign->send(Emag::bypassSetup());
    s.bypassMs = millis();
    _retryI0 = i;
    _sentMs = millis();
    return true;
  }
  return false;
}
