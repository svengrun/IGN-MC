// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Widgets.h"

namespace Widgets {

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
