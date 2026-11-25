// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// CoreS3 screen brightness as light (cd/m²), from the backlight step and a content level.
// No Arduino or hardware code (host-tested: lib/Brightness/test).
//
// The CoreS3's backlight runs from the AXP2101's DLDO1, 0.1 V steps only. Measured with a
// luminance meter on a white screen (2026-11-24): code 28 (3.3 V) 1000 cd/m², 27 960, 26 830,
// 25 600, 24 420, 23 270, 22 120, 21 (2.6 V) 24, 20 (2.5 V) 1.2, 19 dark. The low steps jump
// 20x and 5x, so the gaps are filled by drawing all colours darker (content level, 255 = as
// drawn). The panel lets through the same share of the backlight for a grey at every step
// (192: 0.52, 128: 0.22, 32: 0.057 of white). Step 20 isn't used: in the dark, step 21 with
// colours at 32/255 (1.3 cd/m²) read better than step 20 with full colours (blind A/B, user).
//
// percent (BrightnessCalc's 5..100 %) maps to light on a log scale, 1.3 cd/m² at 5 % to
// 1000 cd/m² at 100 %, so every percent changes the light by the same factor (~7 %).

#include <stdint.h>

namespace BacklightMap {

constexpr float MIN_CD = 1.3f;      // 5 %: step 21, content 32
constexpr float MAX_CD = 1000.0f;   // 100 %: step 28, content 255

struct Plan {
  uint8_t code;    // DLDO1 code (0.5 V + 0.1 V x code), 21..28
  uint8_t level;   // content level 32..255 (one of the quantized levels)
  float   cd;      // light that gives, cd/m² (from the measured tables)
};

float targetCd(int percent);   // 5..100 % -> cd/m², log scale, clamped
Plan  plan(float cd);          // lowest step that reaches cd; below 420 cd/m² (steps 21..23) also
                               // the lowest content level that does, above it full colours
float levelRatio(int level);   // share of white a content level lets through (measured, interpolated)

}  // namespace BacklightMap
