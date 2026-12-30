// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Timing divergence (TD): feeds the edge times of both TachInputs into
// TdCalc. Call update() from loop (EmagPage::background), at least every
// ~0.3 s so the edge buffers (64 edges) don't overflow at 2800 rpm.

#include "TachInput.h"
#include "TdCalc.h"

class TdMonitor {
public:
  TdMonitor(TachInput& left, TachInput& right, const TdCalc::Config& cfg)
      : _left(left), _right(right), _calc(cfg) {}

  void update();   // also picks up a ppr change of either TachInput
  void setSideOff(bool left, bool right);   // TdCalc::setSideOff, now
  void setSwitching(bool on);   // TdCalc::setSwitching
  void setHold(bool hold) { _calc.setHold(hold); }
  const TdCalc& calc() const { return _calc; }

private:
  TachInput& _left;
  TachInput& _right;
  TdCalc    _calc;
};
