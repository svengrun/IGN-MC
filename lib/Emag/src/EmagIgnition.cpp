// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmagIgnition.h"

bool EmagIgnition::send(const Emag::Command& c) {
  if (!_port.isOpen()) return false;
  _port.write("\r");                         // clears any partial command on the ignition
  delay(CMD_GAP_MS);
  return _port.write(reinterpret_cast<const uint8_t*>(c.text), c.len) == c.len;
}

bool EmagIgnition::setStreamMode(Emag::StreamMode m) {
  _stream = m;
  _parser.setBinary(m == Emag::StreamMode::Binary);
  _parser.reset();
  _lastStartMs = millis();
  _restartAt = 0;
  if (_paused) return _port.isOpen();       // resumeStream() sends it
  return send(Emag::streamMode(m));
}

EmagIgnition::Event EmagIgnition::poll() {
  if (_stream != Emag::StreamMode::Off && !_paused) {
    uint32_t now = millis();
    uint32_t last = _lastFrameMs > _lastStartMs ? _lastFrameMs : _lastStartMs;
    if (_restartAt != 0) {
      if ((int32_t)(now - _restartAt) >= 0) {   // second half of a restart
        _restartAt = 0;
        send(Emag::streamMode(_stream));
        _lastStartMs = millis();
      }
    } else if (now - last > STREAM_STALL_MS) {
      // A P-Mag that isn't talking yet ignores everything until it gets "/*",
      // so a restart is "/*", SETUP_GAP_MS, then the stream command.
      _port.flushInput();
      _parser.reset();
      send(Emag::bypassSetup());
      _restartAt = millis() + SETUP_GAP_MS;
      _lastStartMs = millis();
      _restarts++;
    }
  }

  while (_port.available()) {
    Event e = _parser.feed((uint8_t)_port.read());
    if (e == Event::Frame) _lastFrameMs = millis();
    if (e != Event::None) return e;
  }
  return Event::None;
}

// Waits for "<letter>XX". Any other line is skipped.
bool EmagIgnition::waitReply(char letter, uint8_t* value) {
  uint32_t start = millis();
  while (millis() - start < REPLY_TIMEOUT_MS) {
    if (!_port.available()) {
      delay(1);
      continue;
    }
    if (_parser.feed((uint8_t)_port.read()) != Event::Line) continue;
    char l;
    uint8_t v;
    if (Emag::parseReply(_parser.line(), l, v) && l == letter) {
      if (value) *value = v;
      return true;
    }
  }
  return false;
}

// Collects whatever comes back within REPLY_TIMEOUT_MS; the last line stays in line().
void EmagIgnition::drainReplies() {
  uint32_t start = millis();
  while (millis() - start < REPLY_TIMEOUT_MS) {
    if (_port.available()) _parser.feed((uint8_t)_port.read());
    else delay(1);
  }
}

void EmagIgnition::pauseStream() {
  if (_paused++ || _stream == Emag::StreamMode::Off) return;
  send(Emag::streamMode(Emag::StreamMode::Off));
  delay(STREAM_DRAIN_MS);
  _port.flushInput();
  _parser.reset();
}

void EmagIgnition::resumeStream() {
  if (_paused == 0 || --_paused) return;
  if (_stream == Emag::StreamMode::Off) return;
  _parser.reset();
  _restartAt = 0;                            // this send replaces a restart's pending one
  send(Emag::streamMode(_stream));
  _lastStartMs = millis();
}

bool EmagIgnition::connect(uint8_t& firmwareRev) {
  pauseStream();
  bool ok = false;
  for (int attempt = 0; attempt < CONNECT_TRIES && !ok; attempt++) {
    _port.flushInput();
    _parser.reset();
    if (!send(Emag::bypassSetup())) break;
    delay(SETUP_GAP_MS);
    send(Emag::streamMode(Emag::StreamMode::Off));
    delay(SETUP_GAP_MS);
    ok = query(Emag::Request::FirmwareRev, firmwareRev);
  }
  resumeStream();
  return ok;
}

bool EmagIgnition::query(Emag::Request r, uint8_t& value) {
  pauseStream();
  bool ok = false;
  for (int attempt = 0; attempt < QUERY_TRIES && !ok; attempt++) {
    _port.flushInput();
    _parser.reset();
    ok = send(Emag::request(r)) && waitReply((char)r, &value);
  }
  resumeStream();
  return ok;
}

bool EmagIgnition::exchange(const Emag::Command& c) {
  pauseStream();
  _port.flushInput();
  _parser.reset();
  bool ok = send(c);
  if (ok) drainReplies();
  resumeStream();
  return ok;
}

bool EmagIgnition::readShift(int8_t& steps) {
  uint8_t raw;
  if (!query(Emag::Request::ConstellationShift, raw)) return false;
  steps = Emag::shiftSteps(raw);
  return true;
}

bool EmagIgnition::readPMagVolts(float& volts) {
  uint8_t raw;
  if (!query(Emag::Request::PMagVolts, raw)) return false;
  volts = Emag::pMagVolts(raw);
  return true;
}

bool EmagIgnition::readPropAngle(float& deg) {
  uint8_t raw;
  if (!query(Emag::Request::AngularPosition, raw)) return false;
  deg = Emag::propAngleDeg(raw);
  return true;
}

bool EmagIgnition::setVerified(const Emag::Command& set, Emag::Request readback,
                               uint8_t expected, bool commit) {
  pauseStream();
  bool ok = false;
  for (int attempt = 0; attempt < VERIFY_TRIES && !ok; attempt++) {
    uint8_t got;
    ok = exchange(set) && query(readback, got) && got == expected;
    if (!ok) delay(50);
  }
  if (ok && commit) ok = exchange(Emag::writeFlash());
  resumeStream();
  return ok;
}
