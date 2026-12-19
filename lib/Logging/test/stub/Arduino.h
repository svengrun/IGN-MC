// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::max;
using std::min;
extern uint32_t simMs;
inline uint32_t millis() { return simMs; }
struct Print {
  size_t write(const uint8_t*, size_t n) { return n; }
  void print(const char*) {}
  void println(const char*) {}
};
