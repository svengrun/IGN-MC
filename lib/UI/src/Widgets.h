// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <M5Unified.h>
#include "Geometry.h"

namespace Widgets {
void drawButton(const Rect& r, const char* label, uint16_t fill, uint16_t text = TFT_WHITE);
// 22 x 22 checkbox, green with a tick when on (Setup and Brightness pages).
void drawCheckbox(int x, int y, bool on);
}
