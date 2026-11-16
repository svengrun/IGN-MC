// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Feedback.h"
#include <M5Unified.h>
#include <Preferences.h>

namespace {
constexpr float    CLICK_HZ  = 3000;
constexpr uint32_t CLICK_MS  = 20;
constexpr float    REFUSE_HZ = 600;
constexpr uint32_t REFUSE_MS = 90;
constexpr uint8_t  VOLUME    = 160;   // speaker master volume, 0..255

Preferences prefs;
bool prefsOk = false;
bool soundOn = true;
}  // namespace

void Feedback::begin() {
  prefsOk = prefs.begin("touchfb", false);
  if (prefsOk) soundOn = prefs.getBool("snd", true);
  M5.Speaker.begin();
  M5.Speaker.setVolume(VOLUME);
}

void Feedback::click() {
  if (soundOn) M5.Speaker.tone(CLICK_HZ, CLICK_MS);
}

void Feedback::refuse() {
  if (soundOn) M5.Speaker.tone(REFUSE_HZ, REFUSE_MS);
}

bool Feedback::hit(const Rect& r, int x, int y) {
  if (!r.contains(x, y)) return false;
  click();
  return true;
}

bool Feedback::sound() { return soundOn; }

void Feedback::setSound(bool on) {
  soundOn = on;
  if (prefsOk) prefs.putBool("snd", on);
}
