// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Finds the IGN-MC version tag in a firmware image while it streams past
// ("IGN-MC-FW-VERSION:2026-11-20-1450", the line main.cpp answers to "version";
// "EMAG-FW-VERSION:" in builds before the rename). An image without it isn't an
// IGN-MC firmware and is refused, whatever else it is.
// No Arduino dependencies (host test: lib/Storage/test/host_test.cpp).

#include <stddef.h>
#include <stdint.h>

class FwImage {
public:
  static constexpr size_t VERSION_LEN = 15;   // YYYY-MM-DD-HHMM

  void reset();
  void feed(const uint8_t* data, size_t n);   // any chunk sizes, in order
  bool found() const { return _version[0] != 0; }
  const char* version() const { return _version; }   // "" until found

  // Versions sort as text: < 0 if a is older than b.
  static int compare(const char* a, const char* b);
  static bool validVersion(const char* v);   // YYYY-MM-DD-HHMM

  // Chip an app image was built for, from its header (bytes 12..13, little endian):
  // 0 = ESP32 (Core2), 9 = ESP32-S3 (CoreS3). -1 if the first n bytes aren't an
  // image header (too short, or no 0xE9 magic). The bootloader refuses an image for
  // another chip, so an install of one would only roll back: refuse it up front.
  static int chipId(const uint8_t* head, size_t n);
  static const char* chipName(int id);   // "ESP32", "ESP32-S3", or "chip <id>"

private:
  void step(uint8_t c);

  // Per prefix: characters of the prefix matched so far, or -1 once it is
  // collecting the version digits after it.
  int  _match[2] = {0, 0};
  char _digits[VERSION_LEN + 1] = "";
  int  _nDigits = -1;                // >= 0 while collecting
  char _version[VERSION_LEN + 1] = "";
};
