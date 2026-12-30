// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <Arduino.h>
class IPAddress {
public:
  IPAddress(uint32_t v = 0) : _v(v) {}
  IPAddress(int a, int b, int c, int d) : _v((uint32_t)a | b << 8 | c << 16 | (uint32_t)d << 24) {}
  operator uint32_t() const { return _v; }
  uint8_t operator[](int i) const { return _v >> (8 * i) & 0xFF; }
  String toString() const { char b[20]; snprintf(b, sizeof(b), "%u.%u.%u.%u", (*this)[0], (*this)[1], (*this)[2], (*this)[3]); return b; }
private:
  uint32_t _v;
};
