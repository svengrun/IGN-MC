// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessPage.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Feedback.h"
#include "Widgets.h"

namespace {
constexpr int  TRACK_X = 30, TRACK_W = 260, TRACK_Y = 120, TRACK_H = 10;
constexpr Rect SLIDER_BAND = {0, 95, 320, 55};   // touches starting here drag the slider
constexpr Rect BTN_MINUS   = { 30, 165, 80, 44};
constexpr Rect BTN_PLUS    = {210, 165, 80, 44};
constexpr int  STEP        = 5;
}  // namespace

void BrightnessPage::onEnter() {
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(2);
  M5.Display.drawString("Display", 160, 24);
  drawSlider();
  Widgets::drawButton(BTN_MINUS, "-", TFT_DARKGREY);
  Widgets::drawButton(BTN_PLUS,  "+", TFT_DARKGREY);
}

void BrightnessPage::drawSlider() {
  // Clear only the label + slider area to avoid flicker while dragging.
  M5.Display.fillRect(0, 50, Layout::SCREEN_W, 110, TFT_BLACK);

  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(3);
  M5.Display.drawString(String(_b.percent()) + " %", 160, 80);

  const int minP = BrightnessControl::MIN_PCT, maxP = BrightnessControl::MAX_PCT;
  int knobX = TRACK_X + (_b.percent() - minP) * TRACK_W / (maxP - minP);
  M5.Display.fillRoundRect(TRACK_X, TRACK_Y, TRACK_W, TRACK_H, 5, TFT_DARKGREY);
  if (knobX > TRACK_X)
    M5.Display.fillRoundRect(TRACK_X, TRACK_Y, knobX - TRACK_X, TRACK_H, 5, TFT_BLUE);
  M5.Display.fillCircle(knobX, TRACK_Y + TRACK_H / 2, 14, TFT_WHITE);
}

void BrightnessPage::setFromX(int x) {
  const int minP = BrightnessControl::MIN_PCT, maxP = BrightnessControl::MAX_PCT;
  int pct = minP + (x - TRACK_X) * (maxP - minP) / TRACK_W;
  if (_b.set(pct)) drawSlider();
}

bool BrightnessPage::onTouchDown(int x, int y) {
  if (!SLIDER_BAND.contains(x, y)) return false;   // not ours: allow swipe/tap
  Feedback::click();
  setFromX(x);
  return true;                                     // claim: drag the slider, no page swipe
}

void BrightnessPage::onDrag(int x, int y) { setFromX(x); }

void BrightnessPage::onDragEnd(int x, int y) { _b.save(); }

void BrightnessPage::onTap(int x, int y) {
  bool changed = false;
  if (BTN_MINUS.contains(x, y))     changed = _b.adjust(-STEP);
  else if (BTN_PLUS.contains(x, y)) changed = _b.adjust(+STEP);
  else return;
  if (!changed) { Feedback::refuse(); return; }   // already at 5 % / 100 %
  Feedback::click();
  drawSlider();
  _b.save();
}
