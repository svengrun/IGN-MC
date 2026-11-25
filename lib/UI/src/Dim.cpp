// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Dim.h"
#include <M5Unified.h>

namespace Dim {

namespace {
uint32_t level_ = 255;
uint32_t (*orig565)(uint32_t) = nullptr;
uint32_t (*orig888)(uint32_t) = nullptr;
uint32_t (*origArgb)(uint32_t) = nullptr;
uint32_t (*origBgr)(uint32_t) = nullptr;
uint32_t (*orig332)(uint32_t) = nullptr;

inline uint32_t scale8(uint32_t v) { return (v * level_ + 127) / 255; }
inline uint32_t scale888(uint32_t c) {   // 0xRRGGBB (also BGR: each byte alike)
  return scale8(c >> 16 & 0xFF) << 16 | scale8(c >> 8 & 0xFF) << 8 | scale8(c & 0xFF);
}

// RGB565 colours are expanded to 8 bits, scaled and rounded, then go the RGB888 way: scaling
// the 5-bit red / blue and 6-bit green directly rounds them unevenly and tints dim greys green.
uint32_t conv565(uint32_t c) {
  if (level_ >= 255) return orig565(c);
  const uint32_t r5 = c >> 11 & 0x1F, g6 = c >> 5 & 0x3F, b5 = c & 0x1F;
  const uint32_t rgb = (r5 << 3 | r5 >> 2) << 16 | (g6 << 2 | g6 >> 4) << 8 | (b5 << 3 | b5 >> 2);
  return orig888(scale888(rgb));
}
uint32_t conv888(uint32_t c)  { return orig888(level_ >= 255 ? c : scale888(c)); }
uint32_t convArgb(uint32_t c) { return origArgb(level_ >= 255 ? c : (c & 0xFF000000) | scale888(c)); }
uint32_t convBgr(uint32_t c)  { return origBgr(level_ >= 255 ? c : scale888(c)); }
uint32_t conv332(uint32_t c) {
  if (level_ >= 255) return orig332(c);
  const uint32_t r = (c >> 5 & 7) * level_ / 255, g = (c >> 2 & 7) * level_ / 255, b = (c & 3) * level_ / 255;
  return orig332(r << 5 | g << 2 | b);
}
}  // namespace

void begin() {
  auto* cc = M5.Display.getColorConverter();
  if (orig565) return;   // once
  orig565 = cc->convert_rgb565;   cc->convert_rgb565 = conv565;
  orig888 = cc->convert_rgb888;   cc->convert_rgb888 = conv888;
  origArgb = cc->convert_argb8888; cc->convert_argb8888 = convArgb;
  origBgr = cc->convert_bgr888;   cc->convert_bgr888 = convBgr;
  orig332 = cc->convert_rgb332;   cc->convert_rgb332 = conv332;
}

void setLevel(uint8_t level) { level_ = level; }
uint8_t level() { return (uint8_t)level_; }

}  // namespace Dim
