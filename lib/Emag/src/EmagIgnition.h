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
//  - The stream is paused (/I0) around commands, frames corrupt replies
//  - Settings: set, read back, retry, and only then /W
//
// With two ignitions (from experience):
//  - /W causes a brief engine miss: wait >= 1 s before configuring the other one.
//  - Space queries to left and right by >= 500 ms while the engine runs, and
//    never send to both at the same moment.
//  - Only polls settings with the engine stopped (rpm < 50).
//
// poll() and the blocking calls consume the port's input, so only one user
// (the visible page) should drive an ignition at a time.

#include "EmagProtocol.h"
#include "Rs232Port.h"

class EmagIgnition {
public:
  using Event = Emag::Parser::Event;

  static constexpr uint32_t CMD_GAP_MS       = 25;     // between the leading CR and the command
  static constexpr uint32_t SETUP_GAP_MS     = 100;    // after "/*" 
  static constexpr uint32_t REPLY_TIMEOUT_MS = 300;
  static constexpr uint32_t STREAM_DRAIN_MS  = 100;    // after /I0, before flushing input
  static constexpr uint32_t STREAM_STALL_MS  = 3000;   // no frame this long: "/*" and the stream command again
  static constexpr int      QUERY_TRIES      = 2;
  static constexpr int      VERIFY_TRIES     = 3;
  static constexpr int      CONNECT_TRIES    = 3;

  explicit EmagIgnition(Rs232Port& port) : _port(port) {}

  Rs232Port& port() { return _port; }

  // ---- Non-blocking (send() blocks for CMD_GAP_MS) ----
  bool send(const Emag::Command& c);                  // false if the port is not open
  bool setStreamMode(Emag::StreamMode m);             // also restarts the stream if it stalls
  Emag::StreamMode streamMode() const { return _stream; }

  // Call every loop. Reads pending bytes until a frame or line completes,
  // and restarts a stalled stream ("/*", then the stream command).
  Event poll();

  const Emag::StreamFrame& frame() const { return _parser.frame(); }
  const char*              line() const { return _parser.line(); }
  uint32_t                 lastFrameMs() const { return _lastFrameMs; }   // 0 = none yet
  uint32_t                 streamRestarts() const { return _restarts; }

  // ---- Blocking (pause the stream; about 0.1..0.4 s per exchange) ----
  // Start sequence: "/*", pause, "/I0", then "/u". True once the
  // firmware revision came back.
  bool connect(uint8_t& firmwareRev);
  // Sends a request and waits for its "<letter>XX" reply.
  bool query(Emag::Request r, uint8_t& value);
  // Sends a command and waits REPLY_TIMEOUT_MS. The last reply line, if any, is in line().
  bool exchange(const Emag::Command& c);
  // Set, read back, compare, retry up to VERIFY_TRIES times. Stores with /W
  // only after a confirmed readback (when commit is true).
  bool setVerified(const Emag::Command& set, Emag::Request readback, uint8_t expected,
                   bool commit = true);

  bool readMaxAdvance(uint8_t& steps)    { return query(Emag::Request::MaxAdvance, steps); }
  bool readMaxRpmIndex(uint8_t& index)   { return query(Emag::Request::MaxRpm, index); }
  bool readLedMode(uint8_t& mode)        { return query(Emag::Request::LedMode, mode); }
  bool readFirmwareRev(uint8_t& rev)     { return query(Emag::Request::FirmwareRev, rev); }
  bool readShift(int8_t& steps);
  bool readPMagVolts(float& volts);
  bool readPropAngle(float& deg);

  bool setMaxAdvanceVerified(uint8_t steps, bool commit = true) {
    return setVerified(Emag::maxAdvance(steps), Emag::Request::MaxAdvance, steps, commit);
  }
  bool setMaxRpmVerified(uint8_t index, bool commit = true) {
    return setVerified(Emag::maxRpmIndex(index), Emag::Request::MaxRpm, index, commit);
  }
  bool setLedModeVerified(Emag::LedMode m, bool commit = true) {
    return setVerified(Emag::ledMode(m), Emag::Request::LedMode, (uint8_t)m, commit);
  }
  bool setShiftVerified(int8_t steps, bool commit = true) {
    return setVerified(Emag::constellationShift(steps), Emag::Request::ConstellationShift,
                       Emag::shiftRaw(steps), commit);
  }
  bool setCycleDelayVerified(uint8_t value, bool commit = true) {
    return setVerified(Emag::cycleDelay(value), Emag::Request::CycleDelay, value, commit);
  }
  bool setTachPprVerified(uint8_t ppr, bool commit = true) {
    return setVerified(Emag::tachPpr(ppr), Emag::Request::TachPpr, ppr, commit);
  }

private:
  bool waitReply(char letter, uint8_t* value);
  void drainReplies();
  void pauseStream();
  void resumeStream();

  Rs232Port&       _port;
  Emag::Parser     _parser;
  Emag::StreamMode _stream = Emag::StreamMode::Off;
  int              _paused = 0;
  uint32_t         _lastFrameMs = 0;
  uint32_t         _lastStartMs = 0;
  uint32_t         _restarts = 0;
  uint32_t         _restartAt = 0;   // stream command due (after the restart's "/*"); 0 = none
};
