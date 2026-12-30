// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Timing divergence (TD) math: phase between the left and right P-Mag tach
// pulses in crank degrees. No Arduino dependencies (host-testable, see
// lib/Tach/test/host_test.cpp).
//
// Each right edge R is placed between the left edges around it (Lp <= R < Ln):
//   phase = (R - Lp) / (Ln - Lp), folded into -0.5..0.5, x 360 / ppr degrees.
// Normalising by the local left period makes the result independent of rpm
// and of acceleration. At 2 ppr pairing is unambiguous up to +-90 deg.
// Positive = right fires later = LEFT leads.

#include <stdint.h>

class TdCalc {
public:
  struct Config {
    uint32_t ticksPerSec = 80000000;   // MCPWM capture clock
    uint8_t  ppr         = 2;          // both sides at start; setPpr() changes it
    float    armRpm      = 450;        // armed at or above this rpm (both sides)
    float    limitDeg    = 6.0f;       // alarm above this ...
    float    clearDeg    = 4.0f;       // ... until it drops below this
    uint32_t alarmMs     = 2000;       // above the limit this long = alarm
    uint32_t settleMs    = 1000;       // valid samples this long before arming
    uint32_t avgMs       = 1000;       // averaging time constant
    uint32_t lostMs      = 1000;       // no pulses this long = tach lost
    uint32_t gapMs       = 500;        // no valid sample this long = start over
    uint32_t offHoldMs   = 5000;       // after an ignition is back on: no alarm for at most this long
    float    rpmMatch    = 0.10f;      // left / right period may differ this much
    float    periodJump  = 0.25f;      // period vs the previous one (missed pulse)
  };

  enum class State : uint8_t {
    NoSignal,    // no pulses on either side
    LeftLost,    // right running, no left pulses
    RightLost,   // left running, no right pulses
    Low,         // below armRpm, or samples rejected (rpm unsteady)
    RpmDiffer,   // both above armRpm, but left and right rpm differ > rpmMatch
    PprMismatch, // left and right tach ppr differ: no phase comparison
    Settling,    // valid, but not yet for settleMs
    Ok,
    Alarm,
  };

  TdCalc() : TdCalc(Config()) {}
  explicit TdCalc(const Config& c) : _c(c), _pprL(c.ppr), _pprR(c.ppr) {}

  // Pulses per revolution of each side (1 or 2). A change starts over.
  void setPpr(uint8_t left, uint8_t right);
  uint8_t pprLeft() const { return _pprL; }
  uint8_t pprRight() const { return _pprR; }

  // Edge times in capture ticks; nowMs only marks when the edge was seen.
  void addLeft(uint32_t tick, uint32_t nowMs);
  void addRight(uint32_t tick, uint32_t nowMs);
  void dropped();               // edges were lost: start pairing over

  // Ignition switched off (the P-Mag's stream mode byte, EmagPage): a mag check, so a
  // divergence is expected. No alarm while a side is off, and after it is back on
  // until the reading is under clearDeg again (at most offHoldMs). Call whenever the
  // ignition data changes; false, false when no data comes (page left, no stream).
  void setSideOff(bool left, bool right, uint32_t nowMs);
  // Sides shown as off: bit 0 left, bit 1 right. Kept through the hold after the
  // side is back on, so the screen says why there is no alarm.
  uint8_t offMask() const { return _offShown; }
  // The timing of both sides is being changed one after the other (TimingControl): no alarm
  // meanwhile, and after it until the reading is under clearDeg (at most offHoldMs).
  void setSwitching(bool on, uint32_t nowMs) { _switching = on; if (on) { _switchHold = true; _switchMs = nowMs; } }
  // Not allowed to arm (RPM source Hybrid below its switchover rpm, EmagPage): state
  // Low, no reading and no alarm; the average starts over (settles again) when released.
  void setHold(bool hold) { _hold = hold; }
  void update(uint32_t nowMs);  // pair new edges, run the arm / alarm timers

  State state() const { return _state; }
  static const char* stateName(State s);
  bool  armed() const { return _state == State::Ok || _state == State::Alarm; }
  float divergenceDeg() const { return _avg; }          // averaged; + = LEFT leads
  float lastSample() const { return _sample; }    // newest single pair
  float rpmLeft() const { return rpmOf(_left, _pprL); }
  float rpmRight() const { return rpmOf(_right, _pprR); }
  const Config& config() const { return _c; }

private:
  struct Side {
    uint32_t prev = 0, last = 0;
    uint8_t  n = 0;              // edges seen (saturates at 2)
    uint32_t lastMs = 0;
    bool     any = false;
  };
  static constexpr int LEFT_KEEP = 8;
  static constexpr int RIGHT_QUEUE = 16;

  void  note(Side& s, uint32_t tick, uint32_t nowMs);
  float rpmOf(const Side& s, uint8_t ppr) const;
  float rpmFromTicks(uint32_t ticks, uint8_t ppr) const;
  void  pair(uint32_t nowMs);
  bool  sample(uint32_t r, int k, uint32_t nowMs);
  void  disarm(State s);

  Config  _c;
  uint8_t _pprL, _pprR;
  Side   _left, _right;

  uint32_t _l[LEFT_KEEP];  int _lCount = 0;      // newest left edges, oldest first
  uint32_t _r[RIGHT_QUEUE]; int _rCount = 0;     // right edges not yet paired
  uint32_t _rPrev = 0;     bool _haveRPrev = false;   // last right edge handled

  float    _avg = 0, _sample = 0;
  bool     _haveAvg = false;
  uint32_t _avgTick = 0;          // tick of the last averaged sample
  uint32_t _validMs = 0;          // last valid sample
  uint32_t _differMs = 0;         // last pair rejected as RpmDiffer
  bool     _haveDiffer = false;
  uint32_t _settleStartMs = 0;
  uint32_t _overSinceMs = 0;
  bool     _over = false;
  bool     _alarm = false;
  bool     _hold = false;          // setHold
  bool     _switching = false, _switchHold = false;   // setSwitching
  uint32_t _switchMs = 0;
  uint8_t  _offNow = 0;           // sides reported off now (setSideOff)
  uint8_t  _offShown = 0;         // offMask(): _offNow, or the last one during the hold
  uint32_t _offLastMs = 0;        // last time a side was reported off
  State    _state = State::NoSignal;
};
