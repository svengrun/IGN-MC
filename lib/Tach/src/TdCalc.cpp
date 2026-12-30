// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TdCalc.h"
#include <math.h>

namespace {
// Signed distance a - b on the free-running 32-bit tick counter.
inline int32_t diff(uint32_t a, uint32_t b) { return (int32_t)(a - b); }
}  // namespace

const char* TdCalc::stateName(State s) {
  switch (s) {
    case State::NoSignal:    return "NoSignal";
    case State::LeftLost:    return "LeftLost";
    case State::RightLost:   return "RightLost";
    case State::Low:         return "Low";
    case State::RpmDiffer:   return "RpmDiffer";
    case State::PprMismatch: return "PprMismatch";
    case State::Settling:    return "Settling";
    case State::Ok:          return "Ok";
    case State::Alarm:       return "Alarm";
  }
  return "?";
}

void TdCalc::note(Side& s, uint32_t tick, uint32_t nowMs) {
  s.prev = s.last;
  s.last = tick;
  if (s.n < 2) s.n++;
  s.lastMs = nowMs;
  s.any = true;
}

float TdCalc::rpmFromTicks(uint32_t ticks, uint8_t ppr) const {
  if (ticks == 0 || ppr == 0) return 0;
  return 60.0f * (float)_c.ticksPerSec / ((float)ppr * (float)ticks);
}

float TdCalc::rpmOf(const Side& s, uint8_t ppr) const {
  return s.n < 2 ? 0.0f : rpmFromTicks(s.last - s.prev, ppr);
}

void TdCalc::setPpr(uint8_t left, uint8_t right) {
  if (left == _pprL && right == _pprR) return;
  _pprL = left;
  _pprR = right;
  dropped();
  _haveAvg = false;
}

void TdCalc::addLeft(uint32_t tick, uint32_t nowMs) {
  note(_left, tick, nowMs);
  if (_lCount == LEFT_KEEP) {
    for (int i = 1; i < LEFT_KEEP; i++) _l[i - 1] = _l[i];
    _lCount--;
  }
  _l[_lCount++] = tick;
}

void TdCalc::addRight(uint32_t tick, uint32_t nowMs) {
  note(_right, tick, nowMs);
  if (_rCount == RIGHT_QUEUE) {     // left side not keeping up: drop the oldest
    for (int i = 1; i < RIGHT_QUEUE; i++) _r[i - 1] = _r[i];
    _rCount--;
    _haveRPrev = false;
  }
  _r[_rCount++] = tick;
}

void TdCalc::dropped() {
  _lCount = 0;
  _rCount = 0;
  _haveRPrev = false;
  _left.n = 0;
  _right.n = 0;
}

// Pair every queued right edge that has a left edge on both sides of it.
void TdCalc::pair(uint32_t nowMs) {
  while (_rCount > 0 && _lCount > 0) {
    const uint32_t r = _r[0];
    int k = 0;                                   // first left edge after r
    while (k < _lCount && diff(_l[k], r) <= 0) k++;
    if (k == _lCount) break;                     // wait for the next left edge
    if (k > 0) sample(r, k, nowMs);
    for (int i = 1; i < _rCount; i++) _r[i - 1] = _r[i];
    _rCount--;
    _rPrev = r;
    _haveRPrev = true;
  }
}

// One right edge r with Lp = _l[k-1] <= r < Ln = _l[k]. Returns true if the
// sample was used.
bool TdCalc::sample(uint32_t r, int k, uint32_t nowMs) {
  if (k < 2 || !_haveRPrev) return false;        // need Lpp and the previous right edge
  const uint32_t lpp = _l[k - 2], lp = _l[k - 1], ln = _l[k];

  const float p     = (float)(ln - lp);          // left period around r
  const float pPrev = (float)(lp - lpp);
  const float pR    = (float)(r - _rPrev);       // right period ending at r
  if (fabsf(p - pPrev) > _c.periodJump * pPrev) return false;   // missed / extra pulse
  if (fabsf(pR - p) > _c.rpmMatch * p) {                        // sides disagree
    if (rpmFromTicks(ln - lp, _pprL) >= _c.armRpm && rpmFromTicks(r - _rPrev, _pprR) >= _c.armRpm) {
      _differMs = nowMs;
      _haveDiffer = true;
    }
    return false;
  }
  if (rpmFromTicks(ln - lp, _pprL) < _c.armRpm) return false;

  float phase = (float)(r - lp) / p;             // 0..1
  if (phase >= 0.5f) phase -= 1.0f;              // -0.5..0.5
  const float deg = phase * 360.0f / _pprL;   // only used with _pprL == _pprR
  _sample = deg;

  if (!_haveAvg || nowMs - _validMs > _c.gapMs) {
    _avg = deg;
    _haveAvg = true;
    _settleStartMs = nowMs;
  } else {
    // Time-based average: the same response time at every rpm.
    const float dtMs  = (float)(r - _avgTick) * 1000.0f / (float)_c.ticksPerSec;
    const float alpha = 1.0f - expf(-dtMs / (float)_c.avgMs);
    _avg += alpha * (deg - _avg);
  }
  _avgTick = r;
  _validMs = nowMs;
  return true;
}

void TdCalc::disarm(State s) {
  _state = s;
  _alarm = false;
  _over = false;
}

void TdCalc::setSideOff(bool left, bool right, uint32_t nowMs) {
  _offNow = (left ? 1 : 0) | (right ? 2 : 0);
  if (_offNow) {
    _offShown = _offNow;
    _offLastMs = nowMs;
  }
}

void TdCalc::update(uint32_t nowMs) {
  pair(nowMs);
  // Hold after the side is back on: until the reading is under clearDeg (or not
  // armed, e.g. the engine stopped), at most offHoldMs.
  if (_offShown && !_offNow &&
      (nowMs - _offLastMs >= _c.offHoldMs || !_haveAvg || fabsf(_avg) < _c.clearDeg))
    _offShown = 0;
  if (_switchHold && !_switching &&
      (nowMs - _switchMs >= _c.offHoldMs || !_haveAvg || fabsf(_avg) < _c.clearDeg))
    _switchHold = false;

  const bool lAct = _left.any && nowMs - _left.lastMs < _c.lostMs;
  const bool rAct = _right.any && nowMs - _right.lastMs < _c.lostMs;

  if (!lAct && !rAct) {
    _haveAvg = false;
    disarm(State::NoSignal);
    return;
  }
  if (_hold) {          // below the Hybrid switchover: tach lost, rpm differ etc. don't count either
    _haveAvg = false;
    disarm(State::Low);
    return;
  }
  if (lAct != rAct) {   // one side silent: tach lost if the other is running
    _haveAvg = false;
    const float rpm = lAct ? rpmLeft() : rpmRight();
    disarm(rpm >= _c.armRpm ? (lAct ? State::RightLost : State::LeftLost) : State::Low);
    return;
  }
  if (_pprL != _pprR) {   // edges don't line up one to one
    _haveAvg = false;
    _rCount = 0;
    disarm(State::PprMismatch);
    return;
  }
  if (!_haveAvg || nowMs - _validMs > _c.gapMs) {
    _haveAvg = false;
    disarm(_haveDiffer && nowMs - _differMs < _c.gapMs ? State::RpmDiffer : State::Low);
    return;
  }
  if (nowMs - _settleStartMs < _c.settleMs) {
    disarm(State::Settling);
    return;
  }

  const float a = fabsf(_avg);
  if (_offShown || _switchHold) {   // ignition check or timing switch: the divergence is expected
    _over = false;
    _alarm = false;
    _state = State::Ok;
    return;
  }
  if (a > _c.limitDeg) {
    if (!_over) { _over = true; _overSinceMs = nowMs; }
    if (nowMs - _overSinceMs >= _c.alarmMs) _alarm = true;
  } else {
    _over = false;
  }
  if (_alarm && a < _c.clearDeg) _alarm = false;
  _state = _alarm ? State::Alarm : State::Ok;
}
