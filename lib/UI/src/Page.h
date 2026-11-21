// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Base class for a full-screen page. Pages draw inside 0..Layout::CONTENT_H.

class Page {
public:
  virtual ~Page() {}

  virtual void onBegin() {}      // once, after hardware init, before the first page is shown
  virtual void onEnter() {}      // page becomes visible; screen is already cleared: draw everything
  virtual void onLeave() {}      // page is about to be hidden
  virtual void background() {}   // every loop, even while the page is hidden
  virtual void update() {}       // every loop, only while visible
  // Draw the shown page again after something drew over it (screen already
  // cleared), without the onLeave/onEnter side effects (stream restarts, pollers).
  // The default re-enters, for pages where that has none.
  virtual void repaint() { onEnter(); }

  // false = can't be opened now (swipes skip it, its button does nothing);
  // if it is shown, PageManager switches to the fallback page.
  virtual bool available() const { return true; }

  // Touch events, delivered only while the page is visible.
  virtual bool onTouchDown(int x, int y) { return false; }   // true = claim as drag
  virtual void onDrag(int x, int y) {}
  virtual void onDragEnd(int x, int y) {}
  virtual void onTap(int x, int y) {}
};
