// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TdMonitor.h"
#include <Arduino.h>

void TdMonitor::update() {
  uint32_t l[TachInput::EDGE_BUF], r[TachInput::EDGE_BUF];
  bool lostL = false, lostR = false;
  const uint16_t nl = _left.readEdges(l, TachInput::EDGE_BUF, &lostL);
  const uint16_t nr = _right.readEdges(r, TachInput::EDGE_BUF, &lostR);
  const uint32_t now = millis();
  _calc.setPpr(_left.ppr(), _right.ppr());
  if (lostL || lostR) _calc.dropped();
  // Merge both sides in time order, pairing as it goes, so a long batch
  // (e.g. after a blocking delay) doesn't push left edges out of TdCalc's
  // short history before the right edges between them are paired.
  uint16_t i = 0, j = 0;
  while (i < nl || j < nr) {
    if (j >= nr || (i < nl && (int32_t)(l[i] - r[j]) <= 0)) _calc.addLeft(l[i++], now);
    else                                                   _calc.addRight(r[j++], now);
    _calc.update(now);
  }
  _calc.update(now);
}

void TdMonitor::setSideOff(bool left, bool right) { _calc.setSideOff(left, right, millis()); }
void TdMonitor::setSwitching(bool on) { _calc.setSwitching(on, millis()); }
