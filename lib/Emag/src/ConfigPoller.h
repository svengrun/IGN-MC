// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Reads (and on request writes) the settings of both ignitions, non-blocking.
// Shared by the Config page (display) and the web page (display + edit).
// The values shown are always the ones last read from the ignitions.
//
// Runs only while start()ed (the Config page is shown, engine stopped):
//  - Startup: L "/*", L "/I0", R "/*", R "/I0", GAP_MS apart. A side that
//    stays silent gets them again every RETRY_MS (it ignores requests until
//    it has had a "/*").
//  - Sweep: c n m d t u l, alternating sides (u = firmware rev: only until each
//    side has answered once; kept until power-off, also across stop()/start()),
//    one request at a time, GAP_MS apart.
//    Then prop angle alternating every PROP_GAP_MS; the sweep repeats every
//    REFRESH_MS. A reply counts only if it matches the letter asked for; no
//    answer within REPLY_MS moves on. A side is live while it answered in the
//    last NO_DATA_MS.
//  - Write: "/*", "/I0", then /M /N /C /D /L /T, each one read back and
//    compared before the next (sent again up to WRITE_TRIES times; a lost
//    command would otherwise be stored unnoticed by /W). /W only once all of
//    a side's values matched, else the write stops there without /W. /W itself
//    counts only once the ignition echoes it ("/W"; it echoes every command),
//    sent again up to WRITE_TRIES times: the read-back can't tell, it reads RAM.
//    The second side 1 s after the first /W (/W causes a brief engine miss).
//    /L is not editable: it sends the LED mode read from
//    that side, which must be fresh and valid (0..3) like the other settings,
//    or the write is refused. Then a sweep reads everything back and compares.
//  - Stream check (setStreamCheck(true): RPM source Hybrid or no tach wires,
//    tach not turning): every CHECK_EVERY_MS one side's stream is switched on
//    ("/I1") until its first frame (at most CHECK_WAIT_MS), then off ("/I0"),
//    so EngineLock gets a fresh rpm while this page is shown. The side that
//    answered last is asked again; one that didn't answer hands over to the
//    other. Not during a write.
//  - setSweep(false): no settings requests (the Config page waits for the
//    engine to be known stopped); startup, retries and stream checks go on.
// No UI code in here.

#include <stdint.h>
#include "EmagIgnition.h"

class ConfigPoller {
public:
  // FW = firmware rev (/u), LED = LED mode (/l, 0 Kill 1 Mode 2 Diag 3 Sens; shown, not editable)
  enum Field : uint8_t { SHIFT, MAX_ADV, MAX_RPM, DELAY, PPR, PROP, FW, LED, FIELDS };
  static constexpr uint8_t LED_MAX = 3;
  static constexpr int SETTINGS = 5;           // fields before PROP; these can be written

  struct Settings {                            // what a write sends (steps / indexes)
    int8_t  shift;                             // -9..9 steps of 1.4 deg
    uint8_t maxAdv;                            // 14..35 steps
    uint8_t maxRpm;                            // 0..16 x 256 rpm
    uint8_t delay;                             // start delay 0..8
    uint8_t ppr;                               // tach pulses per rev 1..2
  };
  static constexpr int8_t  SHIFT_MIN = -9, SHIFT_MAX = 9;
  static constexpr uint8_t ADV_MIN = 14, ADV_MAX = 35;
  static constexpr uint8_t RPM_MIN = 0, RPM_MAX = 16;
  static constexpr uint8_t DELAY_MIN = 0, DELAY_MAX = 8;
  static constexpr uint8_t PPR_MIN = 1, PPR_MAX = 2;

  static constexpr uint32_t GAP_MS       = 100;
  static constexpr uint32_t PROP_GAP_MS  = 500;
  static constexpr uint32_t REPLY_MS     = 300;
  static constexpr uint32_t NO_DATA_MS   = 3000;
  static constexpr uint32_t REFRESH_MS   = 10000;
  static constexpr uint32_t WRITE_GAP_MS = 50;     // between the write commands
  static constexpr uint8_t  WRITE_TRIES  = 3;      // sends of one setting before giving up
  static constexpr uint32_t SIDE_GAP_MS  = 1000;   // after /W, before the other side
  static constexpr uint32_t FRESH_MS     = 15000;  // a write needs all settings read this recently
  static constexpr uint32_t RETRY_MS     = 3000;   // silent side: "/*" + "/I0" again at most this often
  static constexpr uint32_t CHECK_EVERY_MS = 3000; // stream check: one side this often
  static constexpr uint32_t CHECK_WAIT_MS  = 1200; // stream check: wait this long for a frame (P-Mags send one a second)

  enum class WriteState : uint8_t { Idle, Writing, Verifying, Done, Failed };

  // Called when a side reports a valid tach ppr (1..2).
  using PprListener = void (*)(void* ctx, int side, uint8_t ppr);
  // Called when a side's /W was echoed, after all its values were read back:
  // the values (and LED mode) that went into the ignition's flash.
  using FlashListener = void (*)(void* ctx, int side, const Settings& s, uint8_t led);

  ConfigPoller(EmagIgnition& left, EmagIgnition& right) : _sides{Side(&left), Side(&right)} {}

  void start();
  void stop();                       // also aborts a write
  bool running() const { return _running; }
  void update();                     // every loop while running

  bool     live(int side) const;
  bool     have(int side, Field f) const { return _sides[side].have[f]; }
  uint8_t  raw(int side, Field f) const { return _sides[side].raw[f]; }
  uint32_t changes() const { return _changes; }    // bumps on every new value / state change
  // All settings of a side, read within maxAgeMs. False if one is missing or older.
  bool settings(int side, Settings& out, uint32_t maxAgeMs = FRESH_MS) const;
  // The side is live and everything a write needs (the settings and the LED mode)
  // was read in the last FRESH_MS: the freshness check write() applies.
  bool writable(int side) const;

  static bool valid(const Settings& s, const char** why);
  // Starts a write of one or both sides (nullptr = leave that side alone).
  // False (with *why) if not running, a write is busy, values are out of range,
  // or the side's settings weren't all read in the last FRESH_MS.
  bool write(const Settings* left, const Settings* right, const char** why);
  WriteState  writeState() const { return _wState; }
  const char* writeMessage() const { return _wMsg; }
  uint32_t    writeEndMs() const { return _wEndMs; }   // when Done / Failed was set

  void setStreamCheck(bool on) { _checkOn = on; }
  void setSweep(bool on) { _sweepOn = on; }

  void setPprListener(PprListener f, void* ctx) { _pprCb = f; _pprCtx = ctx; }
  void setFlashListener(FlashListener f, void* ctx) { _flashCb = f; _flashCtx = ctx; }

private:
  struct Side {
    explicit Side(EmagIgnition* i) : ign(i) {}
    EmagIgnition* ign;
    bool     have[FIELDS] = {};
    uint8_t  raw[FIELDS] = {};
    uint32_t readMs[FIELDS] = {};
    uint32_t lastReply = 0;
    uint32_t bypassMs = 0;             // last "/*" sent
  };

  void runStartup();
  void readReplies(int side);
  void sendNext();
  void stepWrite();
  void finishWrite(WriteState s, const char* msg);
  void afterFlash();                   // /W confirmed: other side, or read back
  void verify();
  bool retrySilent();                  // true if it sent something
  bool stepCheck();                    // stream check; true while it holds the ports
  Emag::Command writeCommand(int f) const;
  bool matches(int side, int f) const;   // read value equals the one being written

  Side     _sides[2];
  bool     _running = false;
  uint32_t _changes = 0;
  uint8_t  _step = 0;
  uint32_t _enterMs = 0;
  int      _cfgIndex = 0;
  uint32_t _cfgAt = 0;
  int      _propSide = 0;
  uint8_t  _fastProps = 0;
  bool     _pending = false;
  int      _pendingSide = 0;
  char     _pendingLetter = 0;
  uint32_t _sentMs = 0;
  int      _retrySide = 0;             // side checked first for a "/*" retry
  int      _retryI0 = -1;              // side due its "/I0" after a retry "/*"

  // Stream check
  bool     _checkOn = false;
  bool     _sweepOn = true;
  bool     _checking = false;          // "/I1" sent, waiting for a frame
  int      _checkSide = 0;
  uint32_t _checkMs = 0;               // last check started

  // Write
  WriteState _wState = WriteState::Idle;
  const char* _wMsg = "";
  Settings _wVal[2] = {};
  uint8_t  _wLed[2] = {};            // LED mode sent with the write
  bool     _wSide[2] = {};
  int      _wCur = 0;                // side being written
  uint8_t  _wStep = 0;               // 0 "/*", 1 "/I0", 2 settings
  uint8_t  _wItem = 0;               // setting being written (WRITE_ORDER)
  uint8_t  _wPhase = 0;              // 0 set, 1 ask, 2 wait for the reply, 3 wait for the /W echo
  bool     _wEchoSeen = false;       // "/W" echo from the side being written
  uint8_t  _wTry = 0;                // sends of this setting so far
  uint32_t _wAskMs = 0;              // read-back request sent
  uint32_t _wAt = 0;                 // when the next step is due
  uint32_t _wDoneMs = 0;             // last /W sent
  uint32_t _wEndMs = 0;
  char     _wBuf[64] = "";

  PprListener _pprCb = nullptr;
  void*       _pprCtx = nullptr;
  FlashListener _flashCb = nullptr;
  void*         _flashCtx = nullptr;
};
