// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Logs all RS-232 traffic of both ports, one line per message:
//   LS: 12.345 /I1          LS/LR = left sent/received, RS/RR = right
// The time is seconds since power-on, taken at the line's first byte (bytes
// are seen when the firmware sends or reads them). A line ends at CR or LF;
// empty lines are skipped; other non-printable bytes are written as <1B>.
// Targets, each switchable and remembered in NVS (namespace "log"):
//   SD card: one LOGnnnn.TXT per power-on session, written once a second (a new one after
//   a card error: tried every 10 s, up to 5 times, then when the Setup page is opened).
//   USB serial (the unit's USB-C port, 115200).
// Always: a 64 KB RAM ring (PSRAM) of the same lines for the web page's log,
// plus console messages (console(), "SYS: 1.234 text").
// record() adds other data lines ("TD: 1.234 ...") to all the targets above.
// No UI code in here.

#include <Arduino.h>
#include <Preferences.h>
#include "Rs232Port.h"
#include "SdStorage.h"

class SerialLogger {
public:
  enum class SdState : uint8_t { Off, NoCard, Logging, Error };

  SerialLogger(SdStorage& sd, Print& usb) : _sd(sd), _usb(usb) {}

  void begin(Rs232Port& left, Rs232Port& right);   // loads the settings, taps the ports
  void update();                                   // every loop: idle lines, SD writes

  bool sdEnabled() const { return _sdOn; }
  bool usbEnabled() const { return _usbOn; }
  void setSd(bool on);
  void setUsb(bool on);
  void retrySd();          // Setup page: try a new log file again, with all its tries
  void flushSd();          // write the buffer now (before a firmware update)

  // Console message: printed on USB serial as before, and added to the ring.
  void console(const char* fmt, ...) __attribute__((format(printf, 2, 3)));

  // Data line, "<tag>: 1.234 text": same targets as the RS-232 lines.
  void record(const char* tag, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

  // Ring for the web log. `from` is a byte position (0 = oldest kept); copies
  // whole lines, at most max bytes, and advances `from`. head() = end position.
  size_t   readRing(uint32_t& from, char* out, size_t max) const;
  uint32_t ringHead() const { return _ringHead; }

  SdState     sdState() const;
  const char* fileName() const { return _file; }   // "" until a file is open

private:
  static constexpr size_t LINE_LEN = 120;   // longer content is split
  static constexpr size_t SD_BUF = 8192;
  static constexpr size_t RING = 65536;

  struct Line {
    const char* prefix;
    char        buf[LINE_LEN + 1];
    size_t      n = 0;
    uint32_t    startMs = 0;
  };
  struct TapCtx { SerialLogger* self; int side; };

  static void tap(void* ctx, bool sent, const uint8_t* data, size_t len);
  void feed(Line& l, const uint8_t* data, size_t len);
  void append(Line& l, const char* s, size_t n);
  void emit(Line& l);
  void toRing(const char* s, size_t n);
  void toSd(const char* s, size_t n);
  void openSd();
  void writeSd();
  void logLost();          // the open log was closed by a card error

  SdStorage&     _sd;
  Print&      _usb;
  Preferences _prefs;
  bool        _prefsOk = false;
  bool        _sdOn = false, _usbOn = false;
  bool        _sdError = false;
  char        _file[16] = "";
  TapCtx      _ctx[2] = {{this, 0}, {this, 1}};
  Line        _lines[4];          // LS, LR, RS, RR
  uint8_t     _sdBuf[SD_BUF];
  size_t      _sdLen = 0;
  uint32_t    _lastSdWrite = 0;
  bool        _sdLost = false;    // the open log was lost to a card error
  uint32_t    _sdLostMs = 0, _sdTryMs = 0;   // lost, last try
  uint8_t     _sdTries = 0;       // since the start or the last retrySd(), see SD_TRIES
  char*       _ring = nullptr;
  uint32_t    _ringHead = 0;      // bytes written in total
};
