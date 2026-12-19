// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BootScreen.h"
#include <M5Unified.h>
#include "Feedback.h"
#include "FwTrial.h"
#include "Geometry.h"
#include "Widgets.h"

namespace {
constexpr Rect BTN_OTHER = {20, 178, 280, 46};
constexpr Rect HIT_OTHER = {0, 170, 320, 70};

struct OtherFw {
  bool checked = false, ok = false, failed = false, armed = false;
  char version[16] = "";
} otherFw;

void drawOtherButton() {
  if (!otherFw.ok) return;
  const uint16_t line = otherFw.armed ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_LIGHTGREY;
  M5.Display.fillRoundRect(BTN_OTHER.x, BTN_OTHER.y, BTN_OTHER.w, BTN_OTHER.h, 5, TFT_BLACK);
  M5.Display.drawRoundRect(BTN_OTHER.x, BTN_OTHER.y, BTN_OTHER.w, BTN_OTHER.h, 5, line);
  char v[20], l2[48];
  Widgets::readableVersion(otherFw.version, v, sizeof(v));
  snprintf(l2, sizeof(l2), "%s%s", v, otherFw.failed ? "  (failed to start)" : "");
  M5.Display.setFont(&fonts::Font2);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(line, TFT_BLACK);
  M5.Display.drawString(otherFw.armed ? "Tap again to start" : "Start other firmware",
                        BTN_OTHER.x + BTN_OTHER.w / 2, BTN_OTHER.y + 13);
  M5.Display.setTextColor(otherFw.failed ? (uint16_t)TFT_RED : line, TFT_BLACK);
  M5.Display.drawString(l2, BTN_OTHER.x + BTN_OTHER.w / 2, BTN_OTHER.y + 32);
}

void drawBootScreen(bool paused) {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setFont(&fonts::FreeSans18pt7b);
  M5.Display.setTextColor(TFT_DARKGREY, TFT_BLACK);
  const int y = paused && otherFw.ok ? Layout::SCREEN_H / 2 - 30 : Layout::SCREEN_H / 2;
  M5.Display.drawString(paused ? "Startup paused" : "Checking tach...", Layout::SCREEN_W / 2, y);
  M5.Display.setFont(&fonts::FreeSans9pt7b);
  M5.Display.setTextColor(paused ? TFT_YELLOW : TFT_DARKGREY, TFT_BLACK);
  M5.Display.drawString(paused ? "Touch to resume." : "Touch to pause startup.",
                        Layout::SCREEN_W / 2, y + 36);
  if (!paused && FwTrial::pending()) {   // a fresh install rolls back if switched off now
    M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5.Display.drawString("New firmware: keep power on for 15 s", Layout::SCREEN_W / 2, y + 72);
  }
  if (paused) drawOtherButton();
}

}  // namespace

void BootScreen::run(SerialLogger& log, const char* version, uint32_t holdMs, void (*tick)()) {
  constexpr uint32_t POLL_MS = 10;
  bool paused = false;
  drawBootScreen(paused);
  uint32_t t0 = millis();
  while (paused || millis() - t0 < holdMs) {
    delay(POLL_MS);
    M5.update();
    if (M5.Touch.getCount() && M5.Touch.getDetail(0).wasPressed()) {
      const auto t = M5.Touch.getDetail(0);
      if (paused && otherFw.ok && HIT_OTHER.contains(t.x, t.y)) {
        Feedback::click();
        if (!otherFw.armed) {
          otherFw.armed = true;
          drawOtherButton();
        } else {
          log.record("FW", "Starting the other firmware %s (was %s) from the paused startup",
                           otherFw.version, version);
          log.flushSd();
          M5.Display.fillScreen(TFT_BLACK);
          M5.Display.setFont(&fonts::FreeSans9pt7b);
          M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
          M5.Display.drawString("Starting the other firmware...", Layout::SCREEN_W / 2, Layout::SCREEN_H / 2);
          FwTrial::startOther();   // restarts
          log.record("FW", "The other firmware %s can't be started", otherFw.version);
          otherFw.ok = false;
          drawBootScreen(paused);
        }
        continue;
      }
      paused = !paused;
      otherFw.armed = false;
      if (paused && !otherFw.checked) {   // looked for once, when first needed (reads ~1 MB of flash)
        otherFw.checked = true;
        otherFw.ok = FwTrial::other(otherFw.version, sizeof(otherFw.version), &otherFw.failed);
      }
      Feedback::click();
      log.console(paused ? "Startup paused" : "Startup resumed");
      drawBootScreen(paused);
      t0 = millis();               // check the tach again after a resume
    }
    tick();
  }
  while (M5.Touch.getCount()) { delay(POLL_MS); M5.update(); }   // no tap left for the first page
  M5.Display.fillScreen(TFT_BLACK);
}
