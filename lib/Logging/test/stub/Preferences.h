// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
struct Preferences {
  bool begin(const char*, bool) { return true; }
  bool getBool(const char* k, bool) { return k[0] == 's'; }   // SD on, USB off
  void putBool(const char*, bool) {}
};
