// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Rs232Port.h"

Rs232Port::Rs232Port(const char* name, HardwareSerial& serial, int rxPin, int txPin,
                     uint32_t baud, uint32_t config)
    : _name(name), _serial(serial), _rx(rxPin), _tx(txPin), _baud(baud), _config(config) {}

bool Rs232Port::begin(size_t rxBufferSize) {
  if (!pinsConfigured()) return false;
  _serial.setRxBufferSize(rxBufferSize);
  _serial.begin(_baud, _config, _rx, _tx);
  _open = true;
  return true;
}

int Rs232Port::available() { return _open ? _serial.available() : 0; }

int Rs232Port::read() {
  int c = _open ? _serial.read() : -1;
  if (c >= 0 && _tap) {
    uint8_t b = (uint8_t)c;
    _tap(_tapCtx, false, &b, 1);
  }
  return c;
}

void Rs232Port::flushInput() {
  while (available()) read();
}

size_t Rs232Port::write(const uint8_t* data, size_t len) {
  size_t n = _open ? _serial.write(data, len) : 0;
  if (n && _tap) _tap(_tapCtx, true, data, n);
  return n;
}

size_t Rs232Port::write(const String& s) {
  return write(reinterpret_cast<const uint8_t*>(s.c_str()), s.length());
}
