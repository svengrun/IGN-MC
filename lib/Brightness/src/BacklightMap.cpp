// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BacklightMap.h"
#include <math.h>

namespace BacklightMap {

namespace {
// White at each usable backlight step (codes 21..28), cd/m², measured.
constexpr int   FIRST_CODE = 21;
constexpr float STEP_CD[] = {23.5f, 120, 270, 420, 600, 830, 960, 1000};
constexpr int   STEPS = sizeof(STEP_CD) / sizeof(STEP_CD[0]);
constexpr int   DIM_BELOW_CODE = 24;   // content dimming only at steps 21..23

// Content level -> share of white, measured at steps 21 and 22 (same at both).
constexpr int   GREY[]  = {32, 48, 64, 80, 96, 128, 160, 192, 255};
constexpr float RATIO[] = {0.057f, 0.087f, 0.10f, 0.12f, 0.16f, 0.225f, 0.35f, 0.52f, 1.0f};
constexpr int   GREYS = sizeof(GREY) / sizeof(GREY[0]);

// The levels actually used: coarse enough that a page redraw (level change) stays rare,
// fine enough that no step is more than about 1.3x the light of the next.
constexpr uint8_t LEVELS[] = {32, 40, 48, 56, 64, 72, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 255};
constexpr int     NLEVELS = sizeof(LEVELS) / sizeof(LEVELS[0]);
}  // namespace

float levelRatio(int level) {
  if (level >= 255) return 1.0f;
  if (level <= GREY[0]) return RATIO[0] * level / GREY[0];
  for (int i = 1; i < GREYS; i++)
    if (level <= GREY[i]) {   // log-linear between the measured points
      const float t = float(level - GREY[i - 1]) / float(GREY[i] - GREY[i - 1]);
      return expf(logf(RATIO[i - 1]) + t * (logf(RATIO[i]) - logf(RATIO[i - 1])));
    }
  return 1.0f;
}

float targetCd(int percent) {
  if (percent <= 5) return MIN_CD;
  if (percent >= 100) return MAX_CD;
  return MIN_CD * powf(MAX_CD / MIN_CD, (percent - 5) / 95.0f);
}

Plan plan(float cd) {
  if (cd < MIN_CD) cd = MIN_CD;
  if (cd > MAX_CD) cd = MAX_CD;
  int s = 0;
  while (s < STEPS - 1 && STEP_CD[s] < cd) s++;
  // From step 24 (420 cd/m²) up the steps are at most 1.6x apart: whole steps, full colours, so
  // daylight changes never redraw the page. Below that (steps 21..23) the gaps are up to 5x (step 20 is
  // dark-ish and uneven), so the content level fills them.
  if (FIRST_CODE + s >= DIM_BELOW_CODE) return {uint8_t(FIRST_CODE + s), 255, STEP_CD[s]};
  // The lowest level that reaches it (rounded up, never darker than asked): then more percent
  // never gives less light, also across a step boundary.
  const float want = cd / STEP_CD[s] * 0.999f;   // share of this step's white
  int i = 0;
  while (i < NLEVELS - 1 && levelRatio(LEVELS[i]) < want) i++;
  return {uint8_t(FIRST_CODE + s), LEVELS[i], STEP_CD[s] * levelRatio(LEVELS[i])};
}

}  // namespace BacklightMap
