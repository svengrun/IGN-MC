// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Writes the image to the spare slot's file (Hw.cpp).
#include <Arduino.h>
#define UPDATE_SIZE_UNKNOWN 0xFFFFFFFF
#define U_FLASH 0
class UpdateClass {
public:
  bool begin(size_t size, int);
  size_t write(uint8_t* d, size_t n);
  bool end(bool evenIfRemaining);
  void abort();
private:
  FILE* _f = nullptr;
  size_t _n = 0;
  uint8_t _head[16];
};
extern UpdateClass Update;
