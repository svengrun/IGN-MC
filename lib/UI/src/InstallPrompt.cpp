// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "InstallPrompt.h"
#include <M5Unified.h>
#include <stdio.h>
#include <string.h>
#include "Feedback.h"
#include "FwImage.h"
#include "Geometry.h"

namespace {
// Same look as the Setup page's install dialog.
constexpr Rect DIALOG    = {20, 30, 280, 170};
constexpr Rect BTN_LEFT  = {34, 140, 116, 40};    // Cancel
constexpr Rect BTN_RIGHT = {166, 140, 116, 40};   // Install
// Touch areas a little larger than drawn (touches land low on this screen).
constexpr Rect HIT_LEFT  = {20, 132, 140, 68};
constexpr Rect HIT_RIGHT = {160, 132, 140, 68};
const uint16_t BG            = 0x0841;
const uint16_t COL_BLUE      = 0x2A73;
const uint16_t COL_BLUE_LINE = 0x2BFC;

void text(const lgfx::IFont* font, const char* s, int x, int y, uint16_t fg) {
  M5.Display.setFont(font);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(fg, BG);
  M5.Display.drawString(s, x, y);
}

void button(const Rect& r, const char* label, bool primary) {
  const uint16_t fill = primary ? COL_BLUE : BG;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, primary ? COL_BLUE_LINE : (uint16_t)TFT_LIGHTGREY);
  M5.Display.setFont(&fonts::Font2);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(TFT_WHITE, fill);
  M5.Display.drawString(label, r.x + r.w / 2, r.y + r.h / 2);
}

void readable(const char* v, char* out, size_t len) {
  if (FwImage::validVersion(v)) snprintf(out, len, "%.10s %.2s:%.2s", v, v + 11, v + 13);
  else                          snprintf(out, len, "%s", v);
}
}  // namespace

void InstallPrompt::open(const char* newVersion, const char* running, size_t size) {
  snprintf(_new, sizeof(_new), "%s", newVersion);
  snprintf(_running, sizeof(_running), "%s", running);
  _size = size;
  _older = FwImage::compare(_new, _running) < 0;
  _askOlder = false;
  _open = true;
  draw();
}

void InstallPrompt::draw() {
  M5.Display.fillRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, BG);
  M5.Display.drawRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, COL_BLUE_LINE);
  M5.Display.drawRoundRect(DIALOG.x + 1, DIALOG.y + 1, DIALOG.w - 2, DIALOG.h - 2, 7, COL_BLUE_LINE);
  const int cx = DIALOG.x + DIALOG.w / 2;
  char v[20], line[48];
  if (!_askOlder) {
    text(&fonts::FreeSansBold9pt7b,
         strcmp(_new, _running) == 0 ? "Reinstall from Wi-Fi?" : "Install from Wi-Fi?", cx, DIALOG.y + 20,
         TFT_WHITE);
    text(&fonts::Font2, "Firmware uploaded from the web page", cx, DIALOG.y + 42, TFT_LIGHTGREY);
    readable(_new, v, sizeof(v));
    snprintf(line, sizeof(line), "New: %s  (%u KB)", v, (unsigned)((_size + 512) / 1024));
    text(&fonts::Font2, line, cx, DIALOG.y + 60, TFT_WHITE);
    readable(_running, v, sizeof(v));
    snprintf(line, sizeof(line), "Running: %s", v);
    text(&fonts::Font2, line, cx, DIALOG.y + 77, TFT_LIGHTGREY);
    text(&fonts::Font2, "Keep power on 30 s after the restart.", cx, DIALOG.y + 95, TFT_LIGHTGREY);
  } else {
    text(&fonts::FreeSansBold9pt7b, "Install OLDER firmware?", cx, DIALOG.y + 20, TFT_YELLOW);
    readable(_new, v, sizeof(v));
    snprintf(line, sizeof(line), "%s is older than", v);
    text(&fonts::Font2, line, cx, DIALOG.y + 48, TFT_WHITE);
    readable(_running, v, sizeof(v));
    snprintf(line, sizeof(line), "the running %s.", v);
    text(&fonts::Font2, line, cx, DIALOG.y + 66, TFT_WHITE);
    text(&fonts::Font2, "Install it anyway?", cx, DIALOG.y + 92, TFT_YELLOW);
  }
  button(BTN_LEFT, "Cancel", false);
  button(BTN_RIGHT, "Install", true);
}

InstallPrompt::Action InstallPrompt::onTap(int x, int y) {
  if (!_open) return Action::None;
  if (Feedback::hit(HIT_LEFT, x, y)) return Action::Cancel;
  if (!Feedback::hit(HIT_RIGHT, x, y)) return Action::None;
  if (_older && !_askOlder) {   // ask again
    _askOlder = true;
    draw();
    return Action::None;
  }
  return Action::Install;
}

void InstallPrompt::drawBusy(const char* msg) {
  M5.Display.fillRect(DIALOG.x + 4, BTN_LEFT.y - 4, DIALOG.w - 8, BTN_LEFT.h + 8, BG);
  text(&fonts::Font2, msg, DIALOG.x + DIALOG.w / 2, BTN_LEFT.y + BTN_LEFT.h / 2, TFT_WHITE);
}
