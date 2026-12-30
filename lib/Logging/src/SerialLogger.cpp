// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SerialLogger.h"
#include <stdarg.h>
#include <esp32-hal-psram.h>

namespace {
constexpr uint32_t IDLE_LINE_MS = 200;    // a line without CR/LF is written after this
constexpr uint32_t SD_WRITE_MS  = 1000;
// After a card error a new log file is tried this often, up to SD_TRIES times (a full or
// failing card can hold loop() for seconds, which restarts the TD). Then only once the
// Setup page is opened (retrySd()) or the unit restarts. The same, less often, for a card that
// wasn't ready at the start.
constexpr uint32_t SD_RETRY_MS = 10000;
constexpr uint8_t  SD_TRIES    = 5;
constexpr uint8_t  SD_START_TRIES = 3;
constexpr const char* PREFIX[4] = {"LS:", "LR:", "RS:", "RR:"};
}  // namespace

void SerialLogger::begin(Rs232Port& left, Rs232Port& right) {
  for (int i = 0; i < 4; i++) _lines[i].prefix = PREFIX[i];
  if (!_ring) _ring = (char*)(psramFound() ? ps_malloc(RING) : malloc(RING));
  _prefsOk = _prefs.begin("log", false);
  if (_prefsOk) {
    _sdOn = _prefs.getBool("sd", false);
    _usbOn = _prefs.getBool("usb", false);
  }
  if (_sdOn) { openSd(); _sdTries = _sd.full() ? SD_TRIES : 0; }   // the tries count from here
  left.setTap(tap, &_ctx[0]);
  right.setTap(tap, &_ctx[1]);
}

void SerialLogger::setSd(bool on) {
  if (on == _sdOn) return;
  _sdOn = on;
  if (_prefsOk) _prefs.putBool("sd", on);
  if (on) retrySd();
  else    writeSd();     // keep what was logged so far; the file stays open for this session
}

void SerialLogger::setUsb(bool on) {
  if (on == _usbOn) return;
  _usbOn = on;
  if (_prefsOk) _prefs.putBool("usb", on);
}

void SerialLogger::retrySd() {
  if (!_sdOn || _sd.logOpen()) return;
  if (_file[0] && !_sdLost) logLost();   // the Setup page met the error first
  _sdTries = 0;
  openSd();
}

// A new file, at the start or after a card error.
void SerialLogger::openSd() {
  _sdTries++;
  _sdTryMs = millis();
  char name[sizeof(_file)];
  if (!_sd.openLog(name, sizeof(name))) {
    _sdError = _sd.checkPresent();   // a card is in, but can't be read or written
    if (_sd.full()) _sdTries = SD_TRIES;
    return;
  }
  strcpy(_file, name);
  _sdError = false;
  if (!_sdLost) { _sdTries = 0; return; }
  _sdLost = false;
  record("FW", "SD log interrupted at %.1f s: card error, continued", _sdLostMs / 1000.0f);
}

SerialLogger::SdState SerialLogger::sdState() const {
  if (!_sdOn) return SdState::Off;
  if (_sd.logOpen()) return SdState::Logging;
  return _sdError ? SdState::Error : SdState::NoCard;
}

void SerialLogger::tap(void* ctx, bool sent, const uint8_t* data, size_t len) {
  TapCtx* c = static_cast<TapCtx*>(ctx);
  SerialLogger* s = c->self;
  if (!s->_sdOn && !s->_usbOn && !s->_ring) return;
  s->feed(s->_lines[c->side * 2 + (sent ? 0 : 1)], data, len);
}

void SerialLogger::feed(Line& l, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    const uint8_t b = data[i];
    if (b == '\r' || b == '\n') {
      if (l.n) emit(l);
      continue;
    }
    if (l.n == 0) l.startMs = millis();
    if (b >= 0x20 && b < 0x7F) {
      char ch = (char)b;
      append(l, &ch, 1);
    } else {
      char hex[5];
      snprintf(hex, sizeof(hex), "<%02X>", b);
      append(l, hex, 4);
    }
  }
}

void SerialLogger::append(Line& l, const char* s, size_t n) {
  if (l.n + n > LINE_LEN) {
    const uint32_t t = l.startMs;
    emit(l);
    l.startMs = t;
  }
  memcpy(l.buf + l.n, s, n);
  l.n += n;
}

void SerialLogger::emit(Line& l) {
  char out[LINE_LEN + 32];
  l.buf[l.n] = 0;
  const int len = snprintf(out, sizeof(out), "%s %lu.%03lu %s\r\n", l.prefix,
                           (unsigned long)(l.startMs / 1000), (unsigned long)(l.startMs % 1000), l.buf);
  l.n = 0;
  if (len <= 0) return;
  if (_usbOn) _usb.write((const uint8_t*)out, len);
  toRing(out, len);
  toSd(out, len);
}

void SerialLogger::toSd(const char* s, size_t n) {
  if (!_sdOn) return;                        // no file yet, or lost: the buffer bridges the gap (8 KB)
  if (_sdLen + n > SD_BUF) writeSd();
  if (_sdLen + n <= SD_BUF) {
    memcpy(_sdBuf + _sdLen, s, n);
    _sdLen += n;
  }
}

void SerialLogger::writeSd() {
  _lastSdWrite = millis();
  if (!_sdLen) return;
  if ((_sdLost || !_file[0]) && !_sd.logOpen()) return;     // kept for the next file
  const bool ok = _sd.appendLog(_sdBuf, _sdLen) && _sd.syncLog();
  _sdLen = 0;                                // a failed block may be on the card in part: not again
  if (ok) return;
  if (_sd.full()) _sdTries = SD_TRIES;       // no more tries: each one searches the whole card for room
  logLost();
}

void SerialLogger::logLost() {
  _sdLost = true;
  _sdLostMs = _sdTryMs = millis();
  _sdError = _sd.checkPresent();   // false: "No SD card"
  console(_sd.full()          ? "SD log stopped: card full"
          : _sdTries < SD_TRIES ? "SD log stopped: card error, trying again every 10 s"
                                : "SD log stopped: card error");
}

void SerialLogger::flushSd() {
  for (Line& l : _lines)
    if (l.n) emit(l);
  writeSd();
}

void SerialLogger::update() {
  const uint32_t now = millis();
  for (Line& l : _lines)
    if (l.n && now - l.startMs >= IDLE_LINE_MS) emit(l);
  if (_sdOn && _file[0] && !_sdLost && !_sd.logOpen()) logLost();   // closed by someone else who met the error
  if (_sdOn && (_sdLost ? _sdTries < SD_TRIES : !_file[0] && _sdTries < SD_START_TRIES) && now - _sdTryMs >= SD_RETRY_MS) openSd();
  if (now - _lastSdWrite >= SD_WRITE_MS) writeSd();
}

void SerialLogger::console(const char* fmt, ...) {
  char msg[260];   // the longest: the display options set on the web page
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  _usb.print(msg);
  _usb.print("\r\n");
  const uint32_t ms = millis();
  char out[290];
  const int len = snprintf(out, sizeof(out), "SYS: %lu.%03lu %s\r\n",
                           (unsigned long)(ms / 1000), (unsigned long)(ms % 1000), msg);
  if (len > 0) toRing(out, (size_t)len < sizeof(out) ? len : sizeof(out) - 1);
}

void SerialLogger::record(const char* tag, const char* fmt, ...) {
  char msg[200];   // the longest: a BL: line
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  const uint32_t ms = millis();
  char out[230];
  const int len = snprintf(out, sizeof(out), "%s: %lu.%03lu %s\r\n", tag,
                           (unsigned long)(ms / 1000), (unsigned long)(ms % 1000), msg);
  if (len <= 0) return;
  const size_t n = (size_t)len < sizeof(out) ? len : sizeof(out) - 1;
  if (_usbOn) _usb.write((const uint8_t*)out, n);
  toRing(out, n);
  toSd(out, n);
}

void SerialLogger::toRing(const char* s, size_t n) {
  if (!_ring) return;
  for (size_t i = 0; i < n; i++) _ring[(_ringHead + i) % RING] = s[i];
  _ringHead += n;
}

size_t SerialLogger::readRing(uint32_t& from, char* out, size_t max) const {
  if (!_ring || max == 0) return 0;
  const uint32_t oldest = _ringHead > RING ? _ringHead - RING : 0;
  if (from > _ringHead || from < oldest) {     // unknown or overwritten: oldest whole line
    from = oldest;
    if (oldest > 0) {
      while (from < _ringHead && _ring[from % RING] != '\n') from++;
      if (from < _ringHead) from++;
    }
  }
  size_t n = _ringHead - from;
  if (n > max) n = max;
  for (size_t i = 0; i < n; i++) out[i] = _ring[(from + i) % RING];
  if (from + n < _ringHead) {                  // cut at the last full line
    size_t cut = n;
    while (cut > 0 && out[cut - 1] != '\n') cut--;
    if (cut > 0) n = cut;
  }
  from += n;
  return n;
}
