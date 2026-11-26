// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "InstallPrompt.h"
#include <M5Unified.h>
#include <stdio.h>
#include <string.h>
#include "Feedback.h"
#include "FwImage.h"
#include "Geometry.h"
#include "Widgets.h"

namespace {
using Widgets::InstallDialog::BTN_LEFT;
using Widgets::InstallDialog::BTN_RIGHT;
// Touch areas a little larger than drawn (touches land low on this screen).
constexpr Rect HIT_LEFT  = {20, 132, 140, 68};
constexpr Rect HIT_RIGHT = {160, 132, 140, 68};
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

// Same dialog as the Setup page's SD install (Widgets::InstallDialog).
void InstallPrompt::draw() {
  if (_askOlder) Widgets::InstallDialog::older(_new, _running);
  else Widgets::InstallDialog::ask(strcmp(_new, _running) == 0 ? "Reinstall from Wi-Fi?" : "Install from Wi-Fi?",
                                   "Firmware uploaded from the web page", TFT_LIGHTGREY, _new, _size, _running);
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
  using namespace Widgets::InstallDialog;
  M5.Display.fillRect(DIALOG.x + 4, BTN_LEFT.y - 4, DIALOG.w - 8, BTN_LEFT.h + 8, BG);
  Widgets::text(&fonts::Font2, msg, DIALOG.x + DIALOG.w / 2, BTN_LEFT.y + BTN_LEFT.h / 2, middle_center,
                TFT_WHITE, BG);
}
