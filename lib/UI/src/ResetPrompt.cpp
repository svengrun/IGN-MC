// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ResetPrompt.h"
#include <M5Unified.h>
#include "Feedback.h"
#include "Geometry.h"
#include "Widgets.h"

namespace {
using namespace Widgets::InstallDialog;
constexpr Rect HIT_LEFT  = {20, 132, 140, 68};   // larger than drawn (touches land low)
constexpr Rect HIT_RIGHT = {160, 132, 140, 68};
constexpr uint32_t ARM_MS = 3000;                // second Reset tap within this
constexpr uint16_t RESET_RED = 0xC800;             // #C80000, the Config banner's red
}  // namespace

void ResetPrompt::open(bool wifi) {
  _wifi = wifi;
  _open = true;
  _armedAt = 0;
  draw();
}

void ResetPrompt::draw() {
  const int cx = DIALOG.x + DIALOG.w / 2;
  frame();
  Widgets::text(&fonts::FreeSansBold9pt7b, "Factory reset?", cx, DIALOG.y + 20, middle_center, TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, "Requested from the web page.", cx, DIALOG.y + 44, middle_center, TFT_LIGHTGREY, BG);
  Widgets::text(&fonts::Font2, "Settings go back to delivered,", cx, DIALOG.y + 62, middle_center, TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, _wifi ? "Wi-Fi too: off, new AP password." : "Wi-Fi stays as it is.", cx,
                DIALOG.y + 79, middle_center, _wifi ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, "The unit restarts.", cx, DIALOG.y + 96, middle_center, TFT_LIGHTGREY, BG);
  button(BTN_LEFT, "Cancel", false);
  drawReset();
}

// Red, not the usual blue: this one can't be undone. Armed: yellow "Sure?" like Accept on
// the Config page.
void ResetPrompt::drawReset() {
  const Rect& r = BTN_RIGHT;
  const uint16_t bg = _armedAt ? (uint16_t)TFT_YELLOW : RESET_RED, fg = _armedAt ? (uint16_t)TFT_BLACK : (uint16_t)TFT_WHITE;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, bg);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, TFT_WHITE);
  Widgets::text(&fonts::Font2, _armedAt ? "Sure?" : "Reset", r.x + r.w / 2, r.y + r.h / 2, middle_center, fg, bg);
}

void ResetPrompt::update() {
  if (_open && _armedAt && millis() - _armedAt >= ARM_MS) {   // second tap didn't come
    _armedAt = 0;
    drawReset();
  }
}

ResetPrompt::Action ResetPrompt::onTap(int x, int y) {
  if (!_open) return Action::None;
  if (Feedback::hit(HIT_LEFT, x, y)) return Action::Cancel;
  if (Feedback::hit(HIT_RIGHT, x, y)) {
    if (_armedAt) return Action::Reset;
    _armedAt = millis();
    if (!_armedAt) _armedAt = 1;
    drawReset();
  }
  return Action::None;
}

void ResetPrompt::drawBusy(const char* msg) {
  M5.Display.fillRect(DIALOG.x + 4, BTN_LEFT.y - 4, DIALOG.w - 8, BTN_LEFT.h + 8, BG);
  Widgets::text(&fonts::Font2, msg, DIALOG.x + DIALOG.w / 2, BTN_LEFT.y + BTN_LEFT.h / 2, middle_center,
                TFT_WHITE, BG);
}
