// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Page.h"
#include "EmagPage.h"
#include "TimingControl.h"

// Switches both ignitions between BASE and the two timing presets, with the engine running
// or stopped (not while cranking: PresetSwitch).
// Top: live target advance and rpm per side, and one line: the TD, replaced by the progress
// of a switch, why one failed, or why presets can't be used now. CHECK IGNITION always wins.
// Below: one button per set (name, max ADV / ADV shift), framed in its colour (BASE blue, a
// preset the colour set on the web page), filled with it while it runs.
// One preset in use: two buttons, each half the width. Every set takes two taps, the second within ARM_MS ("Sure?").
// After a restart in the middle of a switch (TimingControl::interrupted()) the unit starts on this
// page, and the line says what to do.
// If the sides don't run the same, LEFT / RIGHT turn red and name each side's set.
//
// Available once presets are set up and allowed, or a side runs another timing than BASE
// (TimingControl::available()), engine running or not.
// The E-Mag page owns the streams and keeps them running while this page is shown
// (keep-stream hook, main.cpp); all values shown here are its values.
class TimingPage : public Page {
public:
  TimingPage(EmagPage& emag, TimingControl& timing, TdMonitor& td)
      : _emag(emag), _timing(timing), _td(td) {}

  // A set's button colour (BASE blue, a preset its BaseConfig::Color) and the text on it.
  static uint16_t setColor(int color);
  static uint16_t textOn(int color);

  bool available() const override;
  void onEnter() override;
  void onLeave() override { _shown = false; _armed = -1; }
  void repaint() override;
  // The switching goes on whatever page is shown. Added to PageManager after the E-Mag page,
  // so it hears in the same pass that the streams were stopped.
  void background() override;
  void update() override;
  void onTap(int x, int y) override;

private:
  static constexpr uint32_t ARM_MS  = 3000;   // "Sure?"
  static constexpr uint32_t READ_MS = 8000;   // after an interrupted switch: wait this long for a silent side
  static constexpr uint32_t FAIL_MS = 10000;  // why a switch failed: at least this long
  struct Look {                               // a button as drawn
    uint16_t fill = 0, frame = 0, text = 0;
    char     name[12] = "", sub[16] = "";
    bool     drawn = false;
  };
  void drawStatic();
  void drawSide(int i);
  void drawLine();
  void drawButton(int i);
  bool slot(int i, int& x, int& w) const;     // where set i's button is; false = not shown
  bool differ() const;                        // sides read, and not the same or no known set
  bool failShown() const;
  bool readingCut() const;                    // interrupted switch: still finding out what the sides run

  EmagPage&         _emag;
  TimingControl&    _timing;
  TdMonitor&        _td;
  Look     _look[3];
  int8_t   _layout = -1;                      // buttons on screen: 3, or 2 (one preset)
  bool     _shown = false;
  int      _armed = -1;                       // set tapped once
  uint32_t _armedMs = 0;
  uint32_t _enterMs = 0;
  uint32_t _failMs = 0;                       // the shown switch ended as failed
  bool     _wasSwitching = false;
  uint32_t _lastDraw = 0;
};
