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
  return send(Emag::streamMode(m));
}

EmagIgnition::Event EmagIgnition::poll() {
  // What has arrived first: after a held-up loop() the frames are waiting in the buffer.
  while (_port.available()) {
    Event e = _parser.feed((uint8_t)_port.read());
    if (e == Event::Frame) {
      _lastFrameMs = millis();
      _rpm.add(_parser.frame().rpm, _lastFrameMs);
    }
    if (e != Event::None) return e;
  }

  if (_stream != Emag::StreamMode::Off) {
    uint32_t now = millis();
    uint32_t last = _lastFrameMs > _lastStartMs ? _lastFrameMs : _lastStartMs;
    if (_restartAt != 0) {
      if ((int32_t)(now - _restartAt) >= 0) {   // second half of a restart
        _restartAt = 0;
        send(Emag::streamMode(_stream));
        _lastStartMs = millis();
      }
    } else if (now - last > STREAM_STALL_MS && now - _restartMs >= RESTART_GAP_MS) {
      // A P-Mag that isn't talking yet ignores everything until it gets "/*",
      // so a restart is "/*", SETUP_GAP_MS, then the stream command.
      _port.flushInput();
      _parser.reset();
      send(Emag::bypassSetup());
      _restartMs = millis();
      _restartAt = millis() + SETUP_GAP_MS;
      _lastStartMs = millis();
      _restarts++;
    }
  }
  return Event::None;
}
