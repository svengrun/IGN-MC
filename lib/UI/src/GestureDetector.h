// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Turns raw touch coordinates into taps, swipes and claimed drags.

enum class Swipe { Left, Right };   // direction the finger moved

class GestureListener {
public:
  virtual ~GestureListener() {}
  // Called when a touch begins. Return true to claim this touch as a drag
  // (e.g. a slider): it then produces onDrag/onDragEnd and never a tap or swipe.
  virtual bool onTouchDown(int x, int y) { return false; }
  virtual void onDrag(int x, int y) {}
  virtual void onDragEnd(int x, int y) {}
  virtual void onTap(int x, int y) {}
  virtual void onSwipe(Swipe dir) {}
};

class GestureDetector {
public:
  static constexpr int SWIPE_MIN_PX = 60;
  static constexpr int TAP_MAX_PX   = 12;

  explicit GestureDetector(GestureListener& listener) : _l(listener) {}

  void update();   // call once per loop, after M5.update()
  // Something else took the screen: forget the touch in progress (a claimed drag ends where
  // it was), and ignore the finger until it is lifted.
  void cancel();

private:
  GestureListener& _l;
  bool _down = false, _drag = false;
  bool _ignore = false;   // touch started on the touch buttons (handled as M5.BtnA/B/C)
  int  _sx = 0, _sy = 0, _lx = 0, _ly = 0;
};
