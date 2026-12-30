// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Only the card's presence probe talks SPI itself (SdStorage.cpp): R1 comes back if a card is in.
#include <Arduino.h>
#define MSBFIRST 1
#define SPI_MODE0 0
struct SPISettings { SPISettings(uint32_t, int, int) {} };
struct SPIClass {
  void begin(int, int, int, int) {}
  void beginTransaction(const SPISettings&) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t);
};
extern SPIClass SPI;
