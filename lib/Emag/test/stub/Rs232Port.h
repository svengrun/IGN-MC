// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Stand-in for lib/Rs232: the other end is a FakePMag (poller_test.cpp).
#include <deque>
#include <string>
#include "Arduino.h"
class Rs232Port {
public:
  bool isOpen() const { return true; }
  int  available() { return (int)rx.size(); }
  int  read() { const int c = (uint8_t)rx.front(); rx.pop_front(); return c; }
  void flushInput() { rx.clear(); }
  size_t write(const uint8_t* d, size_t n) { tx.append((const char*)d, n); return n; }
  size_t write(const char* s) { tx += s; return strlen(s); }
  std::deque<char> rx;   // to the unit
  std::string tx;        // from the unit
};
