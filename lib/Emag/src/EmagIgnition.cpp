// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmagIgnition.h"

bool EmagIgnition::send(const Emag::Command& c) {
  if (!_fitted || !_port.isOpen()) return false;
  _port.write("\r");                         // clears any partial command on the ignition
  delay(CMD_GAP_MS);
  return _port.write(reinterpret_cast<const uint8_t*>(c.text), c.len) == c.len;
}

void EmagIgnition::setFitted(bool on) {
  if (on == _fitted) return;
  if (!on && _stream != Emag::StreamMode::Off) send(Emag::streamMode(Emag::StreamMode::Off));
  _fitted = on;
  _parser.reset();
  _port.flushInput();
  _lastFrameMs = 0;
  _lastStartMs = millis();
  _restartAt = 0;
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
  if (!_fitted) { _port.flushInput(); return Event::None; }
  // What has arrived first: after a held-up loop() the frames are waiting in the buffer.
  while (_port.available()) {
    Event e = _parser.feed((uint8_t)_port.read());
    if (e == Event::Frame) {
      _lastFrameMs = millis();
      const Emag::StreamFrame& f = _parser.frame();
      _rpm.add(f.rpm, _lastFrameMs);
      if (f.hasCoils()) _coils.add(f.coil1, f.coil2, f.rpm, f.switchedOff(), _lastFrameMs);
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
