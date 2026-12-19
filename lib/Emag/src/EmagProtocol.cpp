// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmagProtocol.h"
#include <stdio.h>
#include <string.h>

namespace Emag {

namespace {
constexpr char CR = '\r';

Command withDigit(char letter, int digit) {
  char body[3] = {letter, (char)('0' + digit), 0};
  return command(body);
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
}  // namespace

Command command(const char* body) {
  Command c;
  size_t n = strlen(body);
  if (n > sizeof(c.text) - 3) n = sizeof(c.text) - 3;   // room for '/', CR, NUL
  c.text[0] = '/';
  memcpy(c.text + 1, body, n);
  c.text[n + 1] = CR;
  c.len = (uint8_t)(n + 2);
  return c;
}

Command request(Request r) {
  char body[2] = {(char)r, 0};
  return command(body);
}

Command bypassSetup() { return command("*"); }
Command fullConfig()  { return command("F"); }

Command streamMode(StreamMode m)          { return withDigit('I', (int)m); }
Command constellationShiftEnable(bool on) { return withDigit('J', on ? 0 : 1); }
Command cycleDelay(uint8_t value)         { return withDigit('D', value > 9 ? 9 : value); }
Command ledMode(LedMode m)                { return withDigit('L', (int)m); }
Command tachPpr(uint8_t ppr)              { return withDigit('T', ppr > 2 ? 2 : ppr); }

Command constellationShift(int8_t steps) {
  if (steps > 9) steps = 9;
  if (steps < -9) steps = -9;
  char body[4];
  snprintf(body, sizeof(body), "C%d", steps);   // "C-3", "C3" (no "+")
  return command(body);
}

Command maxRpmIndex(uint8_t index, bool lineFeed) {
  char body[6];
  snprintf(body, sizeof(body), lineFeed ? "M%u\n" : "M%u", index > 99 ? 99 : index);
  return command(body);
}

Command maxAdvance(uint8_t steps) {
  char body[4];
  snprintf(body, sizeof(body), "N%u", steps > 99 ? 99 : steps);
  return command(body);
}

Command resetIndexZero()       { return command("PZ"); }
Command rotation(Rotation r)   { return withDigit('R', (int)r); }
Command manualAdvanceMode()    { return command("SM"); }
Command autoAdvanceMode()      { return command("SA"); }
Command advanceUp()            { return command("S+"); }
Command advanceDown()          { return command("S-"); }
Command writeFlash()           { return command("W"); }
Command watchdogTest()         { return command("Z"); }
Command mapCalibrationSet()    { return command("G"); }

bool parseReply(const char* s, char& letter, uint8_t& value) {
  while (*s == CR || *s == '\n' || *s == ' ') s++;
  if (s[0] < 'a' || s[0] > 'z') return false;
  int hi = hexValue(s[1]);
  int lo = hi < 0 ? -1 : hexValue(s[2]);
  if (lo < 0) return false;
  // Then the line ends, or two more hex digits (the 4-digit "p" reply) and the end:
  // other text ("dead...", "cafe...") isn't a reply. A command echo run on without its
  // CR ("n14/n", as seen once inside a frame in the live capture) still counts.
  const char* t = s + 3;
  if (hexValue(t[0]) >= 0 && hexValue(t[1]) >= 0) t += 2;
  while (*t == ' ') t++;
  if (*t != 0 && *t != CR && *t != '\n' && *t != '/') return false;
  letter = s[0];
  value = (uint8_t)(hi << 4 | lo);
  return true;
}

StreamFrame decodeFrame(const uint8_t* b, size_t count) {
  StreamFrame f;
  if (count > FRAME_BYTES) count = FRAME_BYTES;
  memcpy(f.raw, b, count);
  f.count          = (uint8_t)count;
  f.rpm            = (uint16_t)((f.raw[0] << 8) | f.raw[1]);
  f.targetAdvance  = f.raw[2];
  f.byte3          = f.raw[3];
  f.mode           = f.raw[4];
  f.volt           = f.raw[5];
  f.temp           = f.raw[6];
  f.coil1          = f.raw[7];
  f.coil2          = f.raw[8];
  return f;
}

void Parser::reset() {
  _state = State::Text;
  _len = 0;
  _binLen = 0;
}

Parser::Event Parser::feed(uint8_t c) {
  switch (_state) {
    case State::Binary:
      _bin[_binLen++] = c;
      if (_binLen == FRAME_BYTES) _state = State::BinaryEnd;
      return Event::None;

    case State::BinaryEnd:
      _state = State::Text;
      if (c != CR) return Event::None;   // lost sync: drop the frame
      _frame = decodeFrame(_bin, FRAME_BYTES);
      return Event::Frame;

    case State::Text:
      break;
  }

  if (c == '\n') return Event::None;
  if (c == CR) return endLine();
  if (c == '-' && _binary && _len == 0) {
    _state = State::Binary;
    _binLen = 0;
    return Event::None;
  }

  Event e = Event::None;
  if (c == '=' && _len > 0) e = endLine();   // '=' starts a new hex frame: close the old one
  if (_len < MAX_LINE) _buf[_len++] = (char)c;   // longer lines are truncated
  return e;
}

Parser::Event Parser::endLine() {
  if (_len == 0) return Event::None;
  _buf[_len] = 0;
  _len = 0;

  uint8_t bytes[FRAME_BYTES];
  size_t n = _buf[0] == '=' ? parseHex(_buf + 1, bytes) : 0;
  if ((n == FRAME_BYTES || n == SHORT_FRAME_BYTES || n == MIN_FRAME_BYTES) && (bytes[0] << 8 | bytes[1]) <= FRAME_RPM_MAX) {
    _frame = decodeFrame(bytes, n);
    return Event::Frame;
  }
  memcpy(_line, _buf, sizeof(_line));
  return Event::Line;
}

// Reads two-digit hex values, spaces between them optional. Returns the byte
// count, or 0 if anything else is in the string or there are too many bytes.
size_t Parser::parseHex(const char* s, uint8_t out[FRAME_BYTES]) {
  size_t n = 0;
  while (*s) {
    if (*s == ' ') { s++; continue; }
    int hi = hexValue(s[0]);
    int lo = hi < 0 ? -1 : hexValue(s[1]);
    if (lo < 0 || n == FRAME_BYTES) return 0;
    out[n++] = (uint8_t)(hi << 4 | lo);
    s += 2;
  }
  return n;
}

}  // namespace Emag
