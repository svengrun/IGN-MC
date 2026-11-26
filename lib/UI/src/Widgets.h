// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <M5Unified.h>
#include "Geometry.h"

namespace Widgets {
void drawButton(const Rect& r, const char* label, uint16_t fill, uint16_t text = TFT_WHITE);
// 22 x 22 checkbox, green with a tick when on (Setup and Brightness pages).
void drawCheckbox(int x, int y, bool on);
// Text with its own font, datum and colours; pad > 0 clears that width around it. The
// padding is 0 again afterwards.
void text(const lgfx::IFont* font, const char* s, int x, int y, uint8_t datum, uint16_t fg,
          uint16_t bg = TFT_BLACK, int pad = 0);
// "2026-11-07-1432" -> "2026-11-07 14:32" (anything else as it is).
void readableVersion(const char* v, char* out, size_t len);

// The install confirm dialog (SD on the Setup page, Wi-Fi in InstallPrompt): one look.
namespace InstallDialog {
constexpr Rect DIALOG    = {20, 30, 280, 170};
constexpr Rect BTN_LEFT  = {34, 140, 116, 40};    // Cancel / OK
constexpr Rect BTN_RIGHT = {166, 140, 116, 40};   // Install
constexpr uint16_t BG    = TFT_BLACK;   // black: easier to read than the earlier dark grey (user)
void frame();                                         // the empty box
void button(const Rect& r, const char* label, bool primary);
// "Install ...?" (title), a second line, New (version, size) and Running, Cancel / Install.
void ask(const char* title, const char* line2, uint16_t line2Color, const char* newVersion,
         size_t size, const char* running);
// "Install OLDER firmware?" with both versions, Cancel / Install.
void older(const char* newVersion, const char* running);
}  // namespace InstallDialog
}  // namespace Widgets
