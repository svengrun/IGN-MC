// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Widgets.h"
#include <stdio.h>
#include "FwImage.h"

namespace Widgets {

void text(const lgfx::IFont* font, const char* s, int x, int y, uint8_t datum, uint16_t fg,
          uint16_t bg, int pad) {
  M5.Display.setFont(font);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(datum);
  M5.Display.setTextColor(fg, bg);
  M5.Display.setTextPadding(pad);
  M5.Display.drawString(s, x, y);
  M5.Display.setTextPadding(0);
}

void readableVersion(const char* v, char* out, size_t len) {
  if (FwImage::validVersion(v)) snprintf(out, len, "%.10s %.2s:%.2s", v, v + 11, v + 13);
  else                          snprintf(out, len, "%s", v);
}

namespace InstallDialog {
namespace {
const uint16_t COL_BLUE      = 0x2A73;   // ~ #2a4f97, primary button fill
const uint16_t COL_BLUE_LINE = 0x2BFC;   // ~ #2f7fe0
}  // namespace

void frame() {
  M5.Display.fillRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, BG);
  M5.Display.drawRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, COL_BLUE_LINE);
  M5.Display.drawRoundRect(DIALOG.x + 1, DIALOG.y + 1, DIALOG.w - 2, DIALOG.h - 2, 7, COL_BLUE_LINE);
}

void button(const Rect& r, const char* label, bool primary) {
  const uint16_t fill = primary ? COL_BLUE : BG;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, primary ? COL_BLUE_LINE : (uint16_t)TFT_LIGHTGREY);
  text(&fonts::Font2, label, r.x + r.w / 2, r.y + r.h / 2, middle_center, TFT_WHITE, fill);
}

void ask(const char* title, const char* line2, uint16_t line2Color, const char* newVersion,
         size_t size, const char* running) {
  const int cx = DIALOG.x + DIALOG.w / 2;
  char v[20], line[48];
  frame();
  text(&fonts::FreeSansBold9pt7b, title, cx, DIALOG.y + 20, middle_center, TFT_WHITE, BG);
  text(&fonts::Font2, line2, cx, DIALOG.y + 42, middle_center, line2Color, BG);
  readableVersion(newVersion, v, sizeof(v));
  snprintf(line, sizeof(line), "New: %s  (%u KB)", v, (unsigned)((size + 512) / 1024));
  text(&fonts::Font2, line, cx, DIALOG.y + 60, middle_center, TFT_WHITE, BG);
  readableVersion(running, v, sizeof(v));
  snprintf(line, sizeof(line), "Running: %s", v);
  text(&fonts::Font2, line, cx, DIALOG.y + 77, middle_center, TFT_LIGHTGREY, BG);
  text(&fonts::Font2, "Keep power on 30 s after the restart.", cx, DIALOG.y + 95, middle_center,
       TFT_LIGHTGREY, BG);
  button(BTN_LEFT, "Cancel", false);
  button(BTN_RIGHT, "Install", true);
}

void older(const char* newVersion, const char* running) {
  const int cx = DIALOG.x + DIALOG.w / 2;
  char v[20], line[48];
  frame();
  text(&fonts::FreeSansBold9pt7b, "Install OLDER firmware?", cx, DIALOG.y + 20, middle_center,
       TFT_YELLOW, BG);
  readableVersion(newVersion, v, sizeof(v));
  snprintf(line, sizeof(line), "%s is older than", v);
  text(&fonts::Font2, line, cx, DIALOG.y + 48, middle_center, TFT_WHITE, BG);
  readableVersion(running, v, sizeof(v));
  snprintf(line, sizeof(line), "the running %s.", v);
  text(&fonts::Font2, line, cx, DIALOG.y + 66, middle_center, TFT_WHITE, BG);
  text(&fonts::Font2, "Install it anyway?", cx, DIALOG.y + 92, middle_center, TFT_YELLOW, BG);
  button(BTN_LEFT, "Cancel", false);
  button(BTN_RIGHT, "Install", true);
}
}  // namespace InstallDialog

void drawButton(const Rect& r, const char* label, uint16_t fill, uint16_t text) {
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 6, TFT_WHITE);
  M5.Display.setTextColor(text, fill);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(2);
  M5.Display.drawString(label, r.x + r.w / 2, r.y + r.h / 2);
}

void drawCheckbox(int x, int y, bool on) {
  constexpr uint16_t GREEN = 0x2DE9;   // ~ #2fbf4f
  M5.Display.fillRect(x, y, 22, 22, on ? GREEN : (uint16_t)TFT_BLACK);
  M5.Display.drawRect(x, y, 22, 22, on ? GREEN : (uint16_t)TFT_LIGHTGREY);
  M5.Display.drawRect(x + 1, y + 1, 20, 20, on ? GREEN : (uint16_t)TFT_LIGHTGREY);
  if (on) {   // tick
    for (int d = 0; d < 3; d++) {
      M5.Display.drawLine(x + 5, y + 11 + d, x + 9, y + 15 + d, TFT_BLACK);
      M5.Display.drawLine(x + 9, y + 15 + d, x + 17, y + 6 + d, TFT_BLACK);
    }
  }
}

}  // namespace Widgets
