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
//  - Sweep: c n m d t u l l, alternating sides (u = firmware rev: only until each
//    side has answered once; kept until power-off, also across stop()/start()),
//    one request at a time, GAP_MS apart.
//    Then prop angle alternating every PROP_GAP_MS; the sweep repeats every
//    REFRESH_MS. A reply counts only if it matches the letter asked for; no
//    answer within REPLY_MS moves on. Replies have no checksum, so a setting counts for a
//    comparison (BaseConfig) only once two readings in a row are equal (twice()): a second round asks again
//    for what isn't yet. A side is live while it answered in the
//    last NO_DATA_MS.
//  - Write: "/*", "/I0", then /M /N /C /D /L /T, each one read back and
//    compared before the next (sent again up to WRITE_TRIES times; a lost
//    command would otherwise be stored unnoticed by /W). Then all are asked for
//    once more (the ignition may have restarted). /W only once all of
//    a side's values matched, else the write stops there without /W. /W itself
//    counts only once the ignition echoes it ("/W"; it echoes every command),
//    sent again up to WRITE_TRIES times: the read-back can't tell, it reads RAM.
//    The second side 1 s after the first /W (/W causes a brief engine miss).
//    What is sent is the stored BASE (BaseConfig), never values read back. Nothing is
//    compared after /W: a read-back reads the RAM and can't show that /W stored it (the
//    comparison with BASE at the next power-up does).
//    A side counts as toStore() from the start of a write until its /W is echoed.
//  - Back to BASE (restoreTiming): only max ADV and ADV shift, read back like a write but
//    never stored with /W: undoes a timing preset, which lives in the ignition's RAM.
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
  static constexpr uint32_t RESWEEP_MS   = 3000;   // a side came back: at most one sweep per this
  static constexpr uint32_t WRITE_GAP_MS = 50;     // between the write commands
  static constexpr uint8_t  WRITE_TRIES  = 3;      // sends of one setting before giving up
  static constexpr uint32_t SIDE_GAP_MS  = 1000;   // after /W, before the other side
  static constexpr uint32_t FRESH_MS     = 15000;  // complete(): all settings read this recently
  static constexpr uint32_t RETRY_MS     = 3000;   // silent side: "/*" + "/I0" again at most this often

  enum class WriteState : uint8_t { Idle, Writing, Done, Failed };

  // Called when a side reports a valid tach ppr (1..2).
  using PprListener = void (*)(void* ctx, int side, uint8_t ppr);

  ConfigPoller(EmagIgnition& left, EmagIgnition& right) : _sides{Side(&left), Side(&right)} {}

  void start();
  void stop();                       // also aborts a write
  bool running() const { return _running; }
  void update();                     // every loop while running

  // Is there an ignition on this side (EmagIgnition::setFitted)? Without one it isn't asked, and
  // counts neither as silent nor as missing in a write. Taken away: what was read is dropped.
  bool     fitted(int side) const { return _sides[side].ign->fitted(); }
  void     setFitted(int side, bool on);
  bool     live(int side) const;
  bool     have(int side, Field f) const { return _sides[side].have[f]; }
  uint8_t  raw(int side, Field f) const { return _sides[side].raw[f]; }
  bool     twice(int side, Field f) const { return _sides[side].have[f] && _sides[side].twice[f]; }   // the last two readings agree
  uint32_t changes() const { return _changes; }    // bumps on every new value / state change
  // All settings of a side, read within maxAgeMs. False if one is missing or older.
  bool settings(int side, Settings& out, uint32_t maxAgeMs = FRESH_MS) const;
  // The side is live and all its settings and the LED mode were read in the last FRESH_MS,
  // the same twice in a row: they can be taken as BASE.
  bool complete(int side) const;

  static bool valid(const Settings& s, const char** why);
  // Writes these settings to one or both sides (bit 0 left, 1 right). False (with *why) if not
  // running, a write is busy, values are out of range, or a side doesn't answer.
  bool write(const Settings& s, uint8_t led, uint8_t sides, const char** why);
  // Max ADV and ADV shift of every side that answers and runs something else, without /W.
  bool restoreTiming(int8_t shift, uint8_t maxAdv, const char** why);
  bool        restoring() const { return _wTiming; }   // the running or last write is one of those

  WriteState  writeState() const { return _wState; }
  bool        writing() const { return _wState == WriteState::Writing; }
  uint32_t    writeCount() const { return _wCount; }   // writes started since power-on
  const char* writeMessage() const { return _wMsg; }
  uint32_t    writeEndMs() const { return _wEndMs; }   // when Done / Failed was set

  bool wrote(int side) const { return _wSide[side]; }   // in the running or last write
  // A write of this side was started and its /W not confirmed since: it may run on values
  // that are gone at its next power-off, or still has its old ones. Until it is written again.
  bool toStore(int side) const { return _sides[side].toStore; }
  void setToStore(int side) { _sides[side].toStore = true; }   // known from before a restart of this unit
  // Fitted side (bit 0 left, 1 right) that didn't answer when the last write or restoreTiming() began.
  uint8_t absent() const { return _wAbsent; }

  void setPprListener(PprListener f, void* ctx) { _pprCb = f; _pprCtx = ctx; }

private:
  struct Side {
    explicit Side(EmagIgnition* i) : ign(i) {}
    EmagIgnition* ign;
    bool     have[FIELDS] = {};
    uint8_t  raw[FIELDS] = {};
    uint32_t readMs[FIELDS] = {};
    uint32_t lastReply = 0;
    bool     toStore = false;          // see toStore()
    bool     twice[FIELDS] = {};       // see twice()
    uint32_t bypassMs = 0;             // last "/*" sent
  };

  void runStartup();
  void readReplies(int side);
  void heard(Side& s);                 // any sign of life
  void dropSilent();                   // a silent side's values may be out of date
  void sendNext();
  void stepWrite();
  void failWrite(const char* why);     // ends the write, the message says what was stored
  void beginWrite(const char* msg);
  void sideDone();                     // this side is finished: the other one, or done
  void finishWrite(WriteState s, const char* msg);
  void afterFlash();                   // /W confirmed
  bool retrySilent();                  // true if it sent something
  Emag::Command writeCommand(int f) const;
  bool matches(int side, int f) const;   // read value equals the one being written

  Side     _sides[2];
  bool     _running = false;
  uint32_t _changes = 0;
  uint8_t  _step = 0;
  uint32_t _enterMs = 0;
  int      _cfgIndex = 0;
  uint32_t _cfgAt = 0;
  bool     _cfgSoon = false;           // a side came back: next sweep after RESWEEP_MS
  int      _propSide = 0;
  uint8_t  _fastProps = 0;
  bool     _pending = false;
  int      _pendingSide = 0;
  char     _pendingLetter = 0;
  uint32_t _sentMs = 0;
  int      _retrySide = 0;             // side checked first for a "/*" retry
  int      _retryI0 = -1;              // side due its "/I0" after a retry "/*"

  // Write
  WriteState _wState = WriteState::Idle;
  const char* _wMsg = "";
  Settings _wVal = {};               // the same for both sides
  uint8_t  _wLed = 0;
  bool     _wSide[2] = {};
  uint8_t  _wAbsent = 0;             // absent()
  int      _wCur = 0;                // side being written
  uint8_t  _wStep = 0;               // 0 "/*", 1 "/I0", 2 settings
  bool     _wTiming = false;         // restoreTiming()
  uint8_t  _wOrder[6] = {};          // settings in the order they are sent
  uint8_t  _wItems = 0;
  uint8_t  _wItem = 0;               // setting being written (_wOrder)
  uint8_t  _wPhase = 0;              // 0 set, 1 ask, 2 wait for the reply, 3 wait for the /W echo
  bool     _wEchoSeen = false;       // "/W" echo from the side being written
  uint8_t  _wTry = 0;                // sends of this setting so far
  uint32_t _wAskMs = 0;              // read-back request sent
  uint32_t _wAt = 0;                 // when the next step is due
  uint32_t _wEndMs = 0;
  uint32_t _wCount = 0;
  char     _wBuf[112] = "";

  PprListener _pprCb = nullptr;
  void*       _pprCtx = nullptr;
};
