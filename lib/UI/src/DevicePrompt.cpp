// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DevicePrompt.h"
#include <M5Unified.h>
#include <stdio.h>
#include "Feedback.h"
#include "FwImage.h"
#include "Geometry.h"
#include "Widgets.h"

namespace {
using namespace Widgets::InstallDialog;
// Touch areas a little larger than drawn (touches land low on this screen).
constexpr Rect HIT_LEFT  = {20, 132, 140, 68};
constexpr Rect HIT_RIGHT = {160, 132, 140, 68};
constexpr uint32_t ARM_MS = 3000;       // second Reset tap within this
constexpr uint16_t RESET_RED = 0xC800;  // #C80000, the Config banner's red
}  // namespace

void DevicePrompt::askInstall(const char* newVersion, const char* running, size_t size, const char* line) {
  snprintf(_new, sizeof(_new), "%s", newVersion);
  snprintf(_running, sizeof(_running), "%s", running);
  snprintf(_line, sizeof(_line), "%s", line ? line : "Firmware uploaded from the web page");
  _fromSd = line != nullptr;
  _size = size;
  _second = false;
  _kind = Kind::Install;
  draw();
}

void DevicePrompt::askReset(bool wifi, bool unread) {
  _wifi = wifi;
  _unread = unread;
  _second = false;
  _kind = Kind::Reset;
  draw();
}

void DevicePrompt::draw() {
  if (_kind == Kind::Install) {
    const bool same = FwImage::compare(_new, _running) == 0;
    if (_second) older(_new, _running);
    else if (_fromSd) ask(same ? "Reinstall firmware?" : "Install firmware?", _line, TFT_WHITE, _new, _size, _running);
    else ask(same ? "Reinstall from Wi-Fi?" : "Install from Wi-Fi?", _line, TFT_LIGHTGREY, _new, _size, _running);
    return;
  }
  const int cx = DIALOG.x + DIALOG.w / 2;
  frame();
  Widgets::text(&fonts::FreeSansBold9pt7b, "Factory reset?", cx, DIALOG.y + 20, middle_center, TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, "Requested from the web page.", cx, DIALOG.y + 44, middle_center, TFT_LIGHTGREY, BG);
  Widgets::text(&fonts::Font2, "Settings go back to delivered,", cx, DIALOG.y + 62, middle_center, TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, _wifi ? "Wi-Fi too: off, new AP password." : "Wi-Fi stays as it is.", cx,
                DIALOG.y + 79, middle_center, _wifi ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_WHITE, BG);
  Widgets::text(&fonts::Font2, _unread ? "A timing preset may still be running." : "The unit restarts.", cx,
                DIALOG.y + 96, middle_center, _unread ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_LIGHTGREY, BG);
  button(BTN_LEFT, "Cancel", false);
  drawResetButton();
}

// Red, not the usual blue: this one can't be undone. Second tap: yellow "Sure?" like the Config banner
// on the Config page.
void DevicePrompt::drawResetButton() {
  const Rect& r = BTN_RIGHT;
  const uint16_t bg = _second ? (uint16_t)TFT_YELLOW : RESET_RED, fg = _second ? (uint16_t)TFT_BLACK : (uint16_t)TFT_WHITE;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, bg);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, TFT_WHITE);
  Widgets::text(&fonts::Font2, _second ? "Sure?" : "Reset", r.x + r.w / 2, r.y + r.h / 2, middle_center, fg, bg);
}

void DevicePrompt::update() {
  if (_kind == Kind::Reset && _second && millis() - _secondAt >= ARM_MS) {   // second tap didn't come
    _second = false;
    drawResetButton();
  }
}

DevicePrompt::Action DevicePrompt::onTap(int x, int y) {
  if (!isOpen()) return Action::None;
  if (Feedback::hit(HIT_LEFT, x, y)) return Action::Cancel;
  if (!Feedback::hit(HIT_RIGHT, x, y)) return Action::None;
  if (_second || (_kind == Kind::Install && FwImage::compare(_new, _running) >= 0)) return Action::Confirm;
  _second = true;
  _secondAt = millis();
  if (_kind == Kind::Install) draw();   // "Install OLDER firmware?"
  else                        drawResetButton();
  return Action::None;
}

void DevicePrompt::drawBusy() { drawMessage(_kind == Kind::Reset ? "Resetting..." : "Installing..."); }

void DevicePrompt::drawMessage(const char* msg) {
  M5.Display.fillRect(DIALOG.x + 4, BTN_LEFT.y - 4, DIALOG.w - 8, BTN_LEFT.h + 8, BG);
  Widgets::text(&fonts::Font2, msg, DIALOG.x + DIALOG.w / 2, BTN_LEFT.y + BTN_LEFT.h / 2, middle_center,
                TFT_WHITE, BG);
}
