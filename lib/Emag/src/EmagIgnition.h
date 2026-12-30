// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// One P-Mag ignition on an Rs232Port: send commands, parse stream data,
// and replies. No UI code in here.
//
// How it talks (see EmagProtocol.h for the sources):
//  - CR, 25 ms gap, then the command in one burst
//  - Replies come 60..90 ms after the command (live capture); the ignition
//    also echoes each command ("/u"), which is not a reply
//  - The stream is off (/I0) while settings are read or written (frames would
//    corrupt the replies); ConfigPoller does the set / read back / retry / /W
//
// With two ignitions (from experience):
//  - /W causes a brief engine miss: wait >= 1 s before configuring the other one.
//  - Space queries to left and right by >= 500 ms while the engine runs, and
//    never send to both at the same moment.
//  - Only polls settings with the engine stopped (rpm < 50).
//
// poll() consumes the port's input, so only one user
// (the visible page) should drive an ignition at a time.

#include "CoilWatch.h"
#include "EmagProtocol.h"
#include "RpmFilter.h"
#include "Rs232Port.h"

class EmagIgnition {
public:
  using Event = Emag::Parser::Event;

  static constexpr uint32_t CMD_GAP_MS       = 25;     // between the leading CR and the command
  static constexpr uint32_t SETUP_GAP_MS     = 100;    // after "/*" 
  static constexpr uint32_t STREAM_STALL_MS  = 3000;   // no frame this long: "/*" and the stream command again

  explicit EmagIgnition(Rs232Port& port) : _port(port) {}

  Rs232Port& port() { return _port; }

  // No ignition on this port (DisplaySettings::fitted): nothing is sent and what comes in is
  // dropped. The stream mode asked for is remembered: fitted again, the stall restart starts it.
  void setFitted(bool on);
  bool fitted() const { return _fitted; }

  // send() blocks for CMD_GAP_MS; everything else returns at once.
  bool send(const Emag::Command& c);                  // false if the port is not open
  bool setStreamMode(Emag::StreamMode m);             // also restarts the stream if it stalls
  Emag::StreamMode streamMode() const { return _stream; }

  // Call every loop. Reads pending bytes until a frame or line completes,
  // and restarts a stalled stream ("/*", then the stream command).
  Event poll();

  const Emag::StreamFrame& frame() const { return _parser.frame(); }
  // The stream's rpm without single wrong values (RpmFilter): for display and calculations.
  // frame().rpm is as received (engine lock).
  uint16_t                 rpm() const { return _rpm.rpm(); }
  // Coil data that stopped changing with the engine turning (CoilWatch).
  const CoilWatch&         coils() const { return _coils; }
  const char*              line() const { return _parser.line(); }
  uint32_t                 lastFrameMs() const { return _lastFrameMs; }   // 0 = none yet
  uint32_t                 streamRestarts() const { return _restarts; }

private:
  Rs232Port&       _port;
  bool             _fitted = true;
  Emag::Parser     _parser;
  Emag::StreamMode _stream = Emag::StreamMode::Off;
  uint32_t         _lastFrameMs = 0;
  uint32_t         _lastStartMs = 0;
  RpmFilter        _rpm;
  CoilWatch        _coils;
  // Both ignitions: never two restarts close together (500 ms between the sides' commands).
  static constexpr uint32_t RESTART_GAP_MS = 650;
  inline static uint32_t _restartMs = 0;
  uint32_t         _restarts = 0;
  uint32_t         _restartAt = 0;   // stream command due (after the restart's "/*"); 0 = none
};
