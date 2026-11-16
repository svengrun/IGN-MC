// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Touch feedback: a short click from the speaker when a touch hits a control,
// a lower tone when it hits one that can't be used right now. Misses stay
// silent, so the sound says whether a touch landed. Switched on the Setup
// page, kept in NVS (namespace "touchfb", key "snd"), on by default.

#include <stdint.h>
#include "Geometry.h"

class Feedback {
public:
  static void begin();    // after M5.begin()
  static void click();    // the touch did something
  static void refuse();   // the touch hit a control that is disabled now

  // Hit test for a control: true, and a click, if (x, y) is inside r.
  static bool hit(const Rect& r, int x, int y);

  static bool sound();
  static void setSound(bool on);
};
