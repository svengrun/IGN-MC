// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

struct Rect {
  int x, y, w, h;
  constexpr bool contains(int px, int py) const {
    return px >= x && px < x + w && py >= y && py < y + h;
  }
};

namespace Layout {
constexpr int SCREEN_W  = 320;
constexpr int SCREEN_H  = 240;
constexpr int DOTS_H    = 14;                    // page indicator strip at the bottom
constexpr int CONTENT_H = SCREEN_H - DOTS_H;     // pages draw within 0..CONTENT_H
}  // namespace Layout
