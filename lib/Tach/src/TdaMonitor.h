// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Timing divergence alarm (TDA): feeds the edge times of both TachInputs into
// TdaCalc. Call update() from loop (EmagPage::background), at least every
// ~0.3 s so the edge buffers (64 edges) don't overflow at 2800 rpm.

#include "TachInput.h"
#include "TdaCalc.h"

class TdaMonitor {
public:
  TdaMonitor(TachInput& left, TachInput& right, const TdaCalc::Config& cfg)
      : _left(left), _right(right), _calc(cfg) {}

  void update();   // also picks up a ppr change of either TachInput
  void setSideOff(bool left, bool right);   // TdaCalc::setSideOff, now
  const TdaCalc& calc() const { return _calc; }

private:
  TachInput& _left;
  TachInput& _right;
  TdaCalc    _calc;
};
