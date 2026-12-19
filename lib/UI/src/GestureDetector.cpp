// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GestureDetector.h"
#include <M5Unified.h>
#include "Geometry.h"
#include <stdlib.h>

void GestureDetector::update() {
  bool touching = M5.Touch.getCount() > 0;

  if (touching) {
    auto t = M5.Touch.getDetail(0);
    if (!_down && t.y >= Layout::SCREEN_H) _ignore = true;   // red touch buttons below the screen
    if (_ignore) return;
    _lx = t.x;
    _ly = t.y;
    if (!_down) {
      _down = true;
      _sx = _lx;
      _sy = _ly;
      _drag = _l.onTouchDown(_sx, _sy);
    }
    if (_drag) _l.onDrag(_lx, _ly);
    return;
  }

  _ignore = false;
  if (!_down) return;
  _down = false;

  if (_drag) {
    _drag = false;
    _l.onDragEnd(_lx, _ly);
    return;
  }

  int dx = _lx - _sx;
  int dy = _ly - _sy;
  if (abs(dx) >= SWIPE_MIN_PX && abs(dx) > abs(dy) * 3 / 2) {
    _l.onSwipe(dx < 0 ? Swipe::Left : Swipe::Right);
  } else if (abs(dx) <= TAP_MAX_PX && abs(dy) <= TAP_MAX_PX) {
    _l.onTap(_sx, _sy);
  }
}

void GestureDetector::cancel() {
  if (_down && _drag) _l.onDragEnd(_lx, _ly);
  _down = _drag = false;
  _ignore = true;
}
