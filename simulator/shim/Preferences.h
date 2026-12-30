// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// NVS, kept in one file per board (Hw.cpp).
#include <Arduino.h>
class Preferences {
public:
  bool begin(const char* ns, bool readOnly = false);
  void end() { _ns.clear(); }
  bool clear();
  bool remove(const char* k);
  bool isKey(const char* k);
  size_t getBytesLength(const char* k);
  size_t getBytes(const char* k, void* b, size_t n);
  size_t putBytes(const char* k, const void* b, size_t n);
#define SIM_NVS(T, NAME) \
  T get##NAME(const char* k, T d = 0) { T v; return getBytesLength(k) == sizeof(v) && getBytes(k, &v, sizeof(v)) ? v : d; } \
  size_t put##NAME(const char* k, T v) { return putBytes(k, &v, sizeof(v)); }
  SIM_NVS(bool, Bool) SIM_NVS(uint8_t, UChar) SIM_NVS(int8_t, Char) SIM_NVS(uint16_t, UShort) SIM_NVS(int16_t, Short)
  SIM_NVS(uint32_t, UInt) SIM_NVS(int32_t, Int) SIM_NVS(float, Float)
#undef SIM_NVS
  size_t getString(const char* k, char* b, size_t n);
  size_t putString(const char* k, const char* v) { return putBytes(k, v, strlen(v) + 1); }
private:
  std::string _ns;
};
