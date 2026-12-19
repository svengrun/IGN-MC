// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// NVS in a map, kept between "power-ups" of the test.
#include <map>
#include <string>
#include <string.h>
#include <stdint.h>
class Preferences {
public:
  bool begin(const char*, bool) { return true; }
  void end() {}
  uint16_t getUShort(const char* k, uint16_t d) { return nvs().count(k) ? *(const uint16_t*)nvs()[k].data() : d; }
  void putUShort(const char* k, uint16_t v) { nvs()[k] = std::string((const char*)&v, 2); }
  size_t getBytesLength(const char* k) { return nvs().count(k) ? nvs()[k].size() : 0; }
  size_t getBytes(const char* k, void* b, size_t n) { memcpy(b, nvs()[k].data(), n); return n; }
  void putBytes(const char* k, const void* b, size_t n) { nvs()[k] = std::string((const char*)b, n); }
  void remove(const char* k) { nvs().erase(k); }
private:
  static std::map<std::string, std::string>& nvs() { static std::map<std::string, std::string> m; return m; }
};
