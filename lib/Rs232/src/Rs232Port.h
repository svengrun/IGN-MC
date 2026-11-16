// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Thin wrapper around an ESP32 HardwareSerial instance for one RS-232 module.
// No UI or display code in here.

#include <Arduino.h>

class Rs232Port {
public:
  // rxPin/txPin < 0 means "not configured": begin() will refuse to open the
  // port (the ESP32 default UART1 pins collide with the flash chip).
  Rs232Port(const char* name, HardwareSerial& serial, int rxPin, int txPin,
            uint32_t baud = 9600, uint32_t config = SERIAL_8N1);

  bool begin(size_t rxBufferSize = 2048);   // returns true if the port was opened

  const char* name() const { return _name; }
  uint32_t baud() const { return _baud; }
  bool pinsConfigured() const { return _rx >= 0 && _tx >= 0; }
  bool isOpen() const { return _open; }

  int    available();
  int    read();
  void   flushInput();                        // drop any pending received bytes
  size_t write(const uint8_t* data, size_t len);
  size_t write(const String& s);

  // Called with every byte written (sent = true) and read (sent = false), for
  // logging. One tap per port; nullptr = none.
  using Tap = void (*)(void* ctx, bool sent, const uint8_t* data, size_t len);
  void setTap(Tap tap, void* ctx) { _tap = tap; _tapCtx = ctx; }

private:
  const char*     _name;
  HardwareSerial& _serial;
  int             _rx, _tx;
  uint32_t        _baud, _config;
  bool            _open = false;
  Tap             _tap = nullptr;
  void*           _tapCtx = nullptr;
};
