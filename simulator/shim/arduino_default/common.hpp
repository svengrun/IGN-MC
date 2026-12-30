// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// M5GFX's platform layer for the simulator: with ARDUINO defined and no known chip, M5GFX
// includes "arduino_default/common.hpp", which it doesn't ship. So it draws into memory here
// without SDL and without a change to the library.
#include "lgfx/v1/misc/DataWrapper.hpp"
#include "lgfx/v1/misc/enum.hpp"
#include "lgfx/utility/result.hpp"
#include <Arduino.h>
namespace lgfx { inline namespace v1 {
  using ::millis; using ::micros; using ::delay; using ::delayMicroseconds;
  static inline void* heap_alloc(size_t n) { return malloc(n); }
  static inline void* heap_alloc_psram(size_t n) { return malloc(n); }
  static inline void* heap_alloc_dma(size_t n) { return malloc(n); }
  static inline void heap_free(void* b) { free(b); }
  static inline bool heap_capable_dma(const void*) { return false; }
  inline void gpio_hi(uint32_t) {}
  inline void gpio_lo(uint32_t) {}
  inline bool gpio_in(uint32_t) { return true; }
  enum pin_mode_t { output, input, input_pullup, input_pulldown };
  inline void pinMode(int_fast16_t, pin_mode_t) {}
  inline void lgfxPinMode(int_fast16_t, pin_mode_t) {}
}}
