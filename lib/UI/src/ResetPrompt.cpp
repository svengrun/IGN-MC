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
}  // namespace

void ResetPrompt::open(bool wifi) {
  _wifi = wifi;
  _open = true;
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
  // Red, not the usual blue: this one can't be undone.
  const uint16_t red = M5.Display.color565(176, 30, 30), line = M5.Display.color565(230, 70, 70);
  M5.Display.fillRoundRect(BTN_RIGHT.x, BTN_RIGHT.y, BTN_RIGHT.w, BTN_RIGHT.h, 5, red);
  M5.Display.drawRoundRect(BTN_RIGHT.x, BTN_RIGHT.y, BTN_RIGHT.w, BTN_RIGHT.h, 5, line);
  Widgets::text(&fonts::Font2, "Reset", BTN_RIGHT.x + BTN_RIGHT.w / 2, BTN_RIGHT.y + BTN_RIGHT.h / 2,
                middle_center, TFT_WHITE, red);
}

ResetPrompt::Action ResetPrompt::onTap(int x, int y) {
  if (!_open) return Action::None;
  if (Feedback::hit(HIT_LEFT, x, y)) return Action::Cancel;
  if (Feedback::hit(HIT_RIGHT, x, y)) return Action::Reset;
  return Action::None;
}

void ResetPrompt::drawBusy(const char* msg) {
  M5.Display.fillRect(DIALOG.x + 4, BTN_LEFT.y - 4, DIALOG.w - 8, BTN_LEFT.h + 8, BG);
  Widgets::text(&fonts::Font2, msg, DIALOG.x + DIALOG.w / 2, BTN_LEFT.y + BTN_LEFT.h / 2, middle_center,
                TFT_WHITE, BG);
}
