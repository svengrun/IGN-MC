// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FwImage.h"
#include <stdio.h>
#include <string.h>

namespace {
// The tag prefixes. Built at run time from pieces, so this file's own copy of them
// in flash is not followed by a version and can't be mistaken for a tag.
constexpr int PREFIXES = 2;
constexpr int MAX_LEN = 24;
struct Prefix {
  char text[MAX_LEN + 1];
  int  len;
  int  fail[MAX_LEN];   // KMP failure function
};

Prefix make(const char* a, const char* b) {
  Prefix p = {};
  strcpy(p.text, a);
  strcat(p.text, b);
  p.len = (int)strlen(p.text);
  p.fail[0] = 0;
  for (int i = 1, k = 0; i < p.len; i++) {
    while (k > 0 && p.text[i] != p.text[k]) k = p.fail[k - 1];
    if (p.text[i] == p.text[k]) k++;
    p.fail[i] = k;
  }
  return p;
}

const Prefix& prefix(int i) {
  static const Prefix P[PREFIXES] = {make("IGN-MC-FW-", "VERSION:"), make("EMAG-FW-", "VERSION:")};
  return P[i];
}
}  // namespace

void FwImage::reset() {
  _match[0] = _match[1] = 0;
  _nDigits = -1;
  _digits[0] = 0;
  _version[0] = 0;
}

void FwImage::feed(const uint8_t* data, size_t n) {
  for (size_t i = 0; i < n && !found(); i++) step(data[i]);
}

void FwImage::step(uint8_t c) {
  // Collect the version after a prefix (the prefixes keep being matched meanwhile,
  // so a bogus match can't hide a real tag that starts inside its 15 characters).
  if (_nDigits >= 0) {
    _digits[_nDigits++] = (char)c;
    if (_nDigits == (int)VERSION_LEN) {
      _digits[VERSION_LEN] = 0;
      _nDigits = -1;
      if (validVersion(_digits)) { strcpy(_version, _digits); return; }
    }
  }
  for (int i = 0; i < PREFIXES; i++) {
    const Prefix& p = prefix(i);
    int k = _match[i];
    while (k > 0 && (char)c != p.text[k]) k = p.fail[k - 1];
    if ((char)c == p.text[k]) k++;
    if (k == p.len) {
      _nDigits = 0;     // version follows
      k = p.fail[k - 1];
    }
    _match[i] = k;
  }
}

bool FwImage::validVersion(const char* v) {
  // YYYY-MM-DD-HHMM
  for (size_t i = 0; i < VERSION_LEN; i++) {
    const char c = v[i];
    const bool dash = i == 4 || i == 7 || i == 10;
    if (dash ? c != '-' : (c < '0' || c > '9')) return false;
  }
  return v[VERSION_LEN] == 0;
}

int FwImage::compare(const char* a, const char* b) { return strcmp(a, b); }

int FwImage::chipId(const uint8_t* head, size_t n) {
  if (n < 16 || head[0] != 0xE9) return -1;
  return head[12] | head[13] << 8;
}

const char* FwImage::chipName(int id) {
  switch (id) {
    case 0: return "ESP32";
    case 9: return "ESP32-S3";
  }
  static char other[16];
  snprintf(other, sizeof(other), "chip %d", id);
  return other;
}
