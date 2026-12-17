// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Engine turning or not, from the tach inputs and the ignitions' stream rpm.
// Pages that talk to the ignitions' settings or flash firmware (Config, Setup,
// Wi-Fi, the web page's settings / uploads / downloads) are unavailable while
// it is locked.
//
//  - turning(): a tach above the limit, or a stream frame from the last
//    FRESH_MS above it (both sides are on one crankshaft: one side is enough).
//  - Stream needed (RPM source Hybrid or no tach wires, setNeedStream()): the
//    tach alone can't say the engine is stopped (no wires, or pulses lost at
//    idle). Then it stays locked until a fresh stream frame says below the limit
//    (the Config page asks for one every few seconds: ConfigPoller stream check)
//    or someone taps "Engine is stopped" (override()). That "stopped" is kept
//    until turning() (sticky), except for settings writes, which need it fresh:
//    settingsLocked().
// The stream source is a hook (main.cpp: the two EmagIgnitions), so this library
// doesn't depend on the protocol one. update() every loop.
#include "TachInput.h"

class EngineLock {
public:
  static constexpr uint32_t FRESH_MS = 5000;   // a stream frame counts this long
  // Settings writes: "stopped" may be this old. Longer than FRESH_MS because the Config
  // page's stream checks pause during a write (5..7 s), so a second write right after
  // one isn't refused.
  static constexpr uint32_t SETTINGS_FRESH_MS = 10000;

  // Side 0 / 1: the last stream frame's time (0 = none) and its rpm.
  using StreamFn = void (*)(int side, uint32_t& frameMs, float& rpm);

  EngineLock(TachInput& left, TachInput& right, float rpm)
      : _left(left), _right(right), _rpm(rpm) {}

  void setStream(StreamFn f) { _stream = f; }
  void setNeedStream(bool on) { _needStream = on; }
  bool needStream() const { return _needStream; }

  void update();

  bool  turning() const { return tachTurning() || streamTurning(); }
  // Pages, uploads, downloads, Wi-Fi: turning, or (stream needed) not yet known stopped.
  bool  locked() const { return turning() || (_needStream && !_stopped); }
  // Settings writes: as locked(), but "stopped" must be fresh (or the override).
  bool  settingsLocked() const { return turning() || (_needStream && !_override && !streamStopped(SETTINGS_FRESH_MS)); }
  // Stream needed, nothing turning, but not known stopped: the Config page waits.
  bool  waiting() const { return _needStream && !turning() && !_stopped; }
  bool  tachTurning() const { return _left.rpm() > _rpm || _right.rpm() > _rpm; }
  // "Engine is stopped" tapped on the device: until restart or turning().
  void  override();
  bool  overridden() const { return _override; }
  float rpm() const { return _rpm; }

private:
  // Fresh stream frames: any at all, and the highest rpm among them.
  bool  streamFresh(float& maxRpm, uint32_t maxAgeMs = FRESH_MS) const;
  bool  streamTurning() const { float r; return streamFresh(r) && r > _rpm; }
  bool  streamStopped(uint32_t maxAgeMs = FRESH_MS) const { float r; return streamFresh(r, maxAgeMs) && r <= _rpm; }

  TachInput& _left;
  TachInput& _right;
  float      _rpm;
  StreamFn   _stream = nullptr;
  bool       _needStream = false;
  bool       _stopped = false;    // known stopped (stream or override) since the last turning()
  bool       _override = false;
};
