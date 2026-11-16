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

}  // namespace Widgets
