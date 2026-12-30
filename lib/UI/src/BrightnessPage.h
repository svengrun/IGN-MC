// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "Page.h"
#include "BrightnessControl.h"

// Slider + -/+ buttons for screen brightness. With a light sensor (CoreS3) also
// Manual / Auto buttons; in Auto the slider and -/+ set the offset (-50..+50), and a
// checkbox switches the hand hold (proximity sensor) on and off.
// Rev B lighting bus: while it is in control (or a calibration preview from the web page runs)
// the slider shifts its curve (offset, like Auto's); during a preview it is locked. Manual / Auto
// still pick what applies below the off point.
class BrightnessPage : public Page {
public:
  explicit BrightnessPage(BrightnessControl& brightness) : _b(brightness) {}

  void onEnter() override;
  // Redrawn over (CoreS3 content level change): cleared first if the layout changed meanwhile
  // (the lighting bus took over / let go: title pill, mode layout).
  void repaint() override;
  void update() override;
  bool onTouchDown(int x, int y) override;
  void onDrag(int x, int y) override;
  void onDragEnd(int x, int y) override;
  void onTap(int x, int y) override;

  struct Layout1;   // positions with / without the Manual / Auto buttons (BrightnessPage.cpp)

private:
  const Layout1& layout() const;
  void drawModes();
  void drawSlider();
  void drawInfo();
  void drawHold();
  void setFromX(int x);
  int  knobX() const;   // the knob's centre on the track
  int  xForPercent(int pct) const;

  BrightnessControl& _b;
  int      _shownPct = -1, _shownLux = -1;
  bool     _refusedLow = false;  // this drag already gave the low tone at the lowest brightness
  int      _shownLowest = -1;   // the lowest-brightness mark as drawn (changes on the web page)
  bool     _shownHeld = false;
  uint32_t _infoAt = 0;
  int      _grabDx = 0;   // knob x minus finger x at the touch
  int      ctlState() const;
  bool     offsetMode() const;   // 0 = Manual / Auto, 1 = lighting bus, 2 = calibration preview
  int      _shownCtl = -1;
  int      _shownDimV = -1;     // lighting bus volts x 10 as shown
};
