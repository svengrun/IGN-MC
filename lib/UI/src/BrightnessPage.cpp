// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessPage.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Feedback.h"
#include "Widgets.h"

namespace {
constexpr int STEP = 5;

}  // namespace

struct BrightnessPage::Layout1 {
  int labelY, infoY, trackY;
  Rect band, minus, plus, clear;
};

namespace {
using Layout1 = BrightnessPage::Layout1;
// Without a light sensor (Core2, CoreS3 SE, or a CoreS3 whose sensor doesn't answer): slider + -/+
// only. infoY: the CoreS3 SE's "Screen light" line, between the value and the slider (the Core2 has none).
constexpr Layout1 PLAIN = {80, 102, 120, {0, 95, 320, 55}, {30, 165, 80, 44}, {210, 165, 80, 44},
                           {0, 50, 320, 110}};
// With one (CoreS3): Manual / Auto buttons on top; in Auto the slider sets the offset.
constexpr Layout1 MODES = {98, 122, 140, {0, 126, 320, 40}, {30, 172, 80, 44}, {210, 172, 80, 44},
                           {0, 84, 320, 82}};
// Auto: narrower -/+ with the hand hold checkbox between them.
constexpr Layout1 AUTO  = {98, 122, 140, {0, 126, 320, 40}, {20, 172, 56, 44}, {244, 172, 56, 44},
                           {0, 84, 320, 82}};
// Touch areas of -/+ : larger than drawn (touches land low; + reaches the right edge),
// split at the hold checkbox in Auto.
constexpr Rect HIT_MINUS      = {0, 160, 120, Layout::CONTENT_H - 160};
constexpr Rect HIT_PLUS       = {200, 160, 120, Layout::CONTENT_H - 160};
constexpr Rect HIT_MINUS_AUTO = {0, 160, 80, Layout::CONTENT_H - 160};
constexpr Rect HIT_PLUS_AUTO  = {240, 160, 80, Layout::CONTENT_H - 160};
constexpr int  HOLD_BOX_X = 88, HOLD_BOX_Y = 183;
constexpr Rect HIT_HOLD   = {80, 166, 160, 60};   // box and text, reaching down to the dots
constexpr Rect BTN_MANUAL = { 30, 40, 125, 36};
constexpr Rect BTN_AUTO   = {165, 40, 125, 36};
// Touches land low on the Core2 (see WifiPage): hit areas reach below the buttons.
constexpr Rect HIT_MANUAL = {  0, 32, 160, 56};
constexpr Rect HIT_AUTO   = {160, 32, 160, 56};
constexpr int  TRACK_X = 30, TRACK_W = 260, TRACK_H = 10;
// Only a touch this close to the knob (x) grabs it; elsewhere on the bar a swipe changes page
// (a full-width grab caught too many page swipes, user's choice 2026-11-24).
constexpr int  KNOB_GRAB = 35;
constexpr uint16_t SELECTED = 0x2A73;   // ~ #2a4f97, as the Setup page's primary buttons
}  // namespace

const Layout1& BrightnessPage::layout() const {
  return !_b.hasSensor() ? PLAIN : _b.autoMode() ? AUTO : MODES;
}

void BrightnessPage::onEnter() {
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(2);
  M5.Display.drawString("Display", 160, _b.hasSensor() ? 18 : 24);
  if (_b.hasSensor()) drawModes();
  drawSlider();
  Widgets::drawButton(layout().minus, "-", TFT_DARKGREY);
  Widgets::drawButton(layout().plus,  "+", TFT_DARKGREY);
  if (_b.autoMode()) drawHold();
}

// Auto only: hold the brightness while the proximity sensor sees a hand.
void BrightnessPage::drawHold() {
  Widgets::drawCheckbox(HOLD_BOX_X, HOLD_BOX_Y, _b.handHold());
  M5.Display.setFont(&fonts::Font2);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_left);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.drawString("Hold while", HOLD_BOX_X + 30, HOLD_BOX_Y + 3);
  M5.Display.drawString("hand is near", HOLD_BOX_X + 30, HOLD_BOX_Y + 19);
  M5.Display.setFont(&fonts::Font0);
}

void BrightnessPage::drawModes() {
  Widgets::drawButton(BTN_MANUAL, "Manual", _b.autoMode() ? TFT_DARKGREY : SELECTED);
  Widgets::drawButton(BTN_AUTO,   "Auto",   _b.autoMode() ? SELECTED : TFT_DARKGREY);
}

void BrightnessPage::drawSlider() {
  const Layout1& L = layout();
  _shownLowest = _b.lowest();
  // Clear only the label + slider area to avoid flicker while dragging.
  M5.Display.fillRect(L.clear.x, L.clear.y, L.clear.w, L.clear.h, TFT_BLACK);

  M5.Display.setFont(&fonts::Font0);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(3);
  const int ty = L.trackY + TRACK_H / 2;
  if (!_b.autoMode()) {
    M5.Display.drawString(String(_b.percent()) + " %", 160, L.labelY);
    const int knobX = this->knobX();
    M5.Display.fillRoundRect(TRACK_X, L.trackY, TRACK_W, TRACK_H, 5, TFT_DARKGREY);
    if (knobX > TRACK_X)
      M5.Display.fillRoundRect(TRACK_X, L.trackY, knobX - TRACK_X, TRACK_H, 5, TFT_BLUE);
    if (_b.lowest() > BrightnessControl::MIN_PCT) {   // lowest brightness (web page): the knob stops here
      const int mx = xForPercent(_b.lowest());
      // Below it the bar is dark blue (can't be chosen); bright blue only from the mark to the knob.
      M5.Display.fillRoundRect(TRACK_X, L.trackY, mx - TRACK_X, TRACK_H, 5, TFT_NAVY);
      M5.Display.fillRect(mx - 5, L.trackY, 5, TRACK_H, TFT_NAVY);   // square end at the mark
      M5.Display.fillRect(mx - 1, L.trackY - 4, 2, TRACK_H + 8, TFT_LIGHTGREY);
    }
    M5.Display.fillCircle(knobX, ty, 14, TFT_WHITE);
    if (_b.lightCd() > 0) drawInfo();   // CoreS3 Manual: the screen's light (no sensor reading)
  } else {
    char s[16];
    snprintf(s, sizeof(s), "Offset %+d", _b.offset());
    M5.Display.drawString(s, 160, L.labelY);
    const int mid = TRACK_X + TRACK_W / 2;
    const int knobX = this->knobX();
    M5.Display.fillRoundRect(TRACK_X, L.trackY, TRACK_W, TRACK_H, 5, TFT_DARKGREY);
    if (knobX != mid)   // bar from the middle (0) to the knob
      M5.Display.fillRect(knobX < mid ? knobX : mid, L.trackY, abs(knobX - mid), TRACK_H, TFT_BLUE);
    M5.Display.fillRect(mid - 1, L.trackY - 4, 2, TRACK_H + 8, TFT_LIGHTGREY);   // 0 mark
    M5.Display.fillCircle(knobX, ty, 14, TFT_WHITE);
    drawInfo();
  }
}

// The screen's light now; in Auto also the percent and the light it follows (CoreS3 Manual: light only).
void BrightnessPage::drawInfo() {
  const Layout1& L = layout();
  char s[96], scr[24];
  if (!_b.autoMode()) {   // Manual (CoreS3): only the screen's light
    snprintf(s, sizeof(s), "Screen light %.*f cd/m2", _b.lightCd() < 10 ? 1 : 0, _b.lightCd());
  } else {
    if (_b.lightCd() > 0)   // CoreS3: the screen's light (cd/m²) too ("m2": Font2 is ASCII)
      snprintf(scr, sizeof(scr), "%d %% (%.*f cd/m2)", _b.percent(), _b.lightCd() < 10 ? 1 : 0, _b.lightCd());
    else
      snprintf(scr, sizeof(scr), "%d %%", _b.percent());
    if (_b.held())         snprintf(s, sizeof(s), "Screen %s, held: hand near", scr);
    else if (_b.lux() < 0) snprintf(s, sizeof(s), "Screen %s, reading light...", scr);
    else snprintf(s, sizeof(s), "Screen %s, light %.0f lux", scr, _b.lux());
  }
  M5.Display.setFont(&fonts::Font2);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(_b.held() ? TFT_YELLOW : TFT_LIGHTGREY, TFT_BLACK);
  M5.Display.fillRect(0, L.infoY - 8, Layout::SCREEN_W, 16, TFT_BLACK);
  M5.Display.drawString(s, 160, L.infoY);
  M5.Display.setFont(&fonts::Font0);
  _shownPct = _b.percent();
  _shownLux = (int)_b.lux();
  _shownHeld = _b.held();
  _infoAt = millis();
}

void BrightnessPage::update() {
  if (_b.lowest() != _shownLowest) {   // changed on the web page (a manual value below it went up)
    if (!_b.autoMode()) drawSlider();
    _shownLowest = _b.lowest();
    return;
  }
  if (!_b.autoMode()) return;
  if (_b.held() != _shownHeld) { drawInfo(); return; }   // at once: shows the hold works
  if (millis() - _infoAt < 500) return;
  if (_b.percent() != _shownPct || (int)_b.lux() != _shownLux) drawInfo();
}

int BrightnessPage::knobX() const {
  if (_b.autoMode()) {
    const int minO = BrightnessControl::MIN_OFFSET, maxO = BrightnessControl::MAX_OFFSET;
    return TRACK_X + (_b.offset() - minO) * TRACK_W / (maxO - minO);
  }
  return xForPercent(_b.percent());
}

int BrightnessPage::xForPercent(int pct) const {
  const int minP = BrightnessControl::MIN_PCT, maxP = BrightnessControl::MAX_PCT;
  return TRACK_X + (pct - minP) * TRACK_W / (maxP - minP);
}

void BrightnessPage::setFromX(int x) {
  if (_b.autoMode()) {
    const int minO = BrightnessControl::MIN_OFFSET, maxO = BrightnessControl::MAX_OFFSET;
    int off = minO + ((x - TRACK_X) * (maxO - minO) + TRACK_W / 2) / TRACK_W;
    if (abs(off) <= 2) off = 0;   // easy to get back to 0
    if (_b.setOffset(off)) drawSlider();
    return;
  }
  const int minP = BrightnessControl::MIN_PCT, maxP = BrightnessControl::MAX_PCT;
  // Rounded, so the knob's own x (knobX) gives back the same percent: a touch on the knob
  // without moving doesn't change it.
  int pct = minP + ((x - TRACK_X) * (maxP - minP) + TRACK_W / 2) / TRACK_W;
  // Dragged below the lowest brightness: the low tone once, until it comes back above.
  if (pct < _b.lowest()) {
    if (!_refusedLow) Feedback::refuse();
    _refusedLow = true;
  } else {
    _refusedLow = false;
  }
  if (_b.set(pct)) drawSlider();
}

bool BrightnessPage::onTouchDown(int x, int y) {
  const int k = knobX();
  if (!layout().band.contains(x, y) || abs(x - k) > KNOB_GRAB) return false;   // swipe / tap
  Feedback::click();
  _refusedLow = false;
  _grabDx = k - x;    // the knob keeps its place under the finger: no jump on touch
  return true;        // claim: drag the slider, no page swipe
}

void BrightnessPage::onDrag(int x, int y) { setFromX(x + _grabDx); }

void BrightnessPage::onDragEnd(int x, int y) { _b.save(); }

void BrightnessPage::onTap(int x, int y) {
  if (_b.hasSensor() && (HIT_MANUAL.contains(x, y) || HIT_AUTO.contains(x, y))) {
    const bool on = HIT_AUTO.contains(x, y);
    if (on == _b.autoMode()) { Feedback::refuse(); return; }   // already selected
    Feedback::click();
    _b.setAuto(on);
    M5.Display.fillRect(0, 0, Layout::SCREEN_W, Layout::CONTENT_H, TFT_BLACK);   // other layout
    onEnter();
    return;
  }
  if (_b.autoMode() && HIT_HOLD.contains(x, y)) {
    Feedback::click();
    _b.setHandHold(!_b.handHold());
    drawHold();
    drawInfo();
    return;
  }
  const bool a = _b.autoMode();
  bool changed = false;
  const Rect& hitMinus = a ? HIT_MINUS_AUTO : HIT_MINUS;
  const Rect& hitPlus  = a ? HIT_PLUS_AUTO  : HIT_PLUS;
  if (hitMinus.contains(x, y))     changed = a ? _b.adjustOffset(-STEP) : _b.adjust(-STEP);
  else if (hitPlus.contains(x, y)) changed = a ? _b.adjustOffset(+STEP) : _b.adjust(+STEP);
  else return;
  if (!changed) { Feedback::refuse(); return; }   // already at the limit
  Feedback::click();
  drawSlider();
  _b.save();
}
