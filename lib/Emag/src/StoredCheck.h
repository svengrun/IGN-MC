// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Checks that settings written by IGN-MC survived a power-off.
//
// The read-back after /W reads the P-Mag's RAM, which looks the same whether
// /W stored the values or not. So each side's values are kept in NVS once its
// /W was confirmed (namespace "cfgrec": "L" / "R" = the record, "n" = write
// counter). After a power-up, the first complete read of a side (all settings
// and the LED mode fresh, no write running) is compared with that record, once
// per boot: Same = the values were stored, Differs = they weren't, or someone
// changed them since with another tool. A side with no record shows None.
// After a deliberate change with another tool, accept() makes the values read
// now the record (kind 1, checked like a write from then on), and forget()
// deletes the record (None, not checked until the next write).
// No UI code in here.

#include <stdint.h>
#include "ConfigPoller.h"

class StoredCheck {
public:
  enum class Result : uint8_t {
    None,      // IGN-MC never wrote this side (no record)
    Waiting,   // record kept, not read since power-up yet
    Same,      // first read after power-up matches the record
    Differs,   // it doesn't (see diff())
    Written,   // written in this session: checked at the next power-up
  };
  using LogFn = void (*)(void* ctx, const char* text);

  struct Values {                      // stored in NVS as a blob (the record)
    uint8_t  version;                  // REC_VERSION
    int8_t   shift;                    // steps
    uint8_t  maxAdv, maxRpm, delay, ppr, led;
    uint8_t  kind;                     // record only: 0 = IGN-MC write, 1 = accepted as read
                                       // (was padding, so version-2 records keep their size)
    uint16_t writeNo;                  // record only (writes and accepts share the counter)
    uint32_t time;                     // record only: Unix time of the write (the browser's clock), 0 = unknown
    char     fw[16];                   // record only: firmware that wrote it
  };

  // fwVersion is kept with each record (no clock: the version says roughly when).
  void begin(ConfigPoller& poller, const char* fwVersion, LogFn log, void* ctx);
  void update();                       // every loop
  // Unix time (s) to keep with the next write's record: the web page sends its clock with
  // each write (no clock on the board). 0 = unknown.
  void setWriteTime(uint32_t unixTime) { _nextTime = unixTime; }
  // Take the values read now as the record (Differs only, side writable, no write running).
  // unixTime: the browser's clock, 0 = unknown (on the device). false + why if refused.
  bool accept(int side, uint32_t unixTime, const char** why = nullptr);
  // Delete the record: the side counts as never written. false + why if there is none.
  bool forget(int side, const char** why = nullptr);
  bool          accepted(int side) const { return _side[side].rec.kind == 1; }

  Result        result(int side) const { return _side[side].result; }
  uint16_t      writeNo(int side) const { return _side[side].rec.writeNo; }   // 0 = none
  const char*   writeFw(int side) const { return _side[side].rec.fw; }
  uint32_t      writeTime(int side) const { return _side[side].rec.time; }   // 0 = unknown
  const char*   diff(int side) const { return _side[side].diff; }            // "max ADV, ppr"
  // Differs: bit (1 << ConfigPoller::Field) per differing field (SHIFT .. PPR, LED).
  uint8_t       diffMask(int side) const { return _side[side].mask; }
  const Values& written(int side) const { return _side[side].rec; }
  const Values& readAtCheck(int side) const { return _side[side].read; }   // what the check read
  // The screen's warning: Differs and not yet confirmed with OK (once per power-up).
  bool          unseen(int side) const { return _side[side].result == Result::Differs && !_side[side].seen; }
  void          markSeen(int side) { _side[side].seen = true; }
  uint32_t      changes() const { return _changes; }   // bumps on every result change

private:
  using Record = Values;
  static constexpr uint8_t REC_VERSION = 2;   // 2: + time (an older record is dropped)
  struct Side {
    Record rec = {};
    bool   haveRec = false;
    Result result = Result::None;
    Values read = {};
    uint8_t mask = 0;
    uint32_t doubtMs = 0;    // != 0: differed at this time; counts once read the same again
    bool   seen = false;
    char   diff[64] = "";   // all six names with ", " take 55 characters
  };

  static void onFlash(void* ctx, int side, const ConfigPoller::Settings& s, uint8_t led);
  void flashed(int side, const ConfigPoller::Settings& s, uint8_t led);
  // Makes and saves a side's record (kind 0 = write, 1 = accept) and sets its result.
  void store(int side, const ConfigPoller::Settings& v, uint8_t led, uint8_t kind, uint32_t time,
             Result result);
  void check(int side);
  void log(const char* fmt, ...);

  ConfigPoller* _poller = nullptr;
  const char*   _fw = "";
  LogFn         _log = nullptr;
  void*         _ctx = nullptr;
  uint16_t      _count = 0;            // last write number used
  uint32_t      _changes = 0;
  uint32_t      _nextTime = 0;
  Side          _side[2];
};
