// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Page.h"
#include "BrightnessControl.h"

// Slider + -/+ buttons for screen brightness.
class BrightnessPage : public Page {
public:
  explicit BrightnessPage(BrightnessControl& brightness) : _b(brightness) {}

  void onEnter() override;
  bool onTouchDown(int x, int y) override;
  void onDrag(int x, int y) override;
  void onDragEnd(int x, int y) override;
  void onTap(int x, int y) override;

private:
  void drawSlider();
  void setFromX(int x);

  BrightnessControl& _b;
};
