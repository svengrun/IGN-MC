// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Page.h"
#include "EmagIgnition.h"
#include "TachInput.h"
#include "TdaMonitor.h"

// Live data from two E-Mag / P-Mag ignitions: target advance, rpm and P-Mag volts
// per side, plus four coil bars on the right while any side is at or below
// 2000 rpm. Above that the bars are hidden and the values use the full width;
// they come back below 1600 rpm.
// Rpm comes from the tach inputs (G32 / G33), not from the serial stream; it
// also drives the coil-bar hiding and dimming.
// Bottom row: timing divergence (TDA) bar and value, updated in background()
// so the average is already settled when the page is shown.
// A side whose stream says it is switched off (mag check) shows "OFF" for the
// advance and across its coil bars, and the TDA line "TDA  RIGHT OFF" (yellow,
// red above 2100 rpm) instead of the reading or CHECK IGNITION.
// Owns both ports while visible: starts the hex stream on enter (left first,
// right 500 ms later) and stops it on leave.
class EmagPage : public Page {
public:
  EmagPage(EmagIgnition& left, EmagIgnition& right,
           TachInput& tachLeft, TachInput& tachRight, TdaMonitor& tda)
      : _sides{Side(&left, &tachLeft), Side(&right, &tachRight)}, _tda(tda) {}

  void onEnter() override;
  void onLeave() override;
  void repaint() override;   // redraw only: the streams keep running
  void background() override;
  void update() override;

  struct Rows;   // row positions with / without the voltage row (EmagPage.cpp)

private:
  struct Side {
    Side(EmagIgnition* i, TachInput* t) : ign(i), tach(t) {}
    EmagIgnition*     ign;
    TachInput*        tach;
    bool              live = false;
    Emag::StreamFrame f;
    int               shownRpm = 0;   // rpm as drawn (steps of 10); -1 = "--" (stream source, no data)
  };

  void runStartup();
  void readSide(Side& s);
  bool wantBars() const;
  bool wantVolt() const;
  const Rows& rows() const;
  static bool isOff(const Side& s);   // live and the P-Mag reports itself switched off
  void drawStatic();
  void drawSide(int i);
  void drawBar(int x, int value, bool valid, bool dim);
  void drawTda();

  Side     _sides[2];
  TdaMonitor& _tda;
  uint8_t  _step = 0;          // startup sequence position, see runStartup()
  bool     _bars = true;       // coil bars shown (compact layout) or full-width values
  bool     _volt = true;       // voltage row shown (DisplaySettings)
  uint32_t _settingsVer = 0;   // DisplaySettings::version() the layout was drawn with
  uint32_t _enterMs = 0;
  uint32_t _lastDraw = 0;
  bool     _stopRightPending = false;   // right "/I0" still to send after leaving
  bool     _shown = false;              // between onEnter and onLeave: background() reads the ports
  uint32_t _leaveMs = 0;
};
