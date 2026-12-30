// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include <vector>
#include "GestureDetector.h"
#include "Page.h"

// Owns navigation between pages: swipe left/right, or one of the three touch
// buttons below the screen, each of which opens its own page; and the page
// indicator dots.
// A page whose available() is false is skipped; if it's shown when it becomes
// unavailable, the fallback page is shown instead.
class PageManager : private GestureListener {
public:
  PageManager() : _gestures(*this) {}

  void add(Page* page) { _pages.push_back(page); }   // pages must outlive the manager
  int count() const { return (int)_pages.size(); }
  Page* page(int i) const { return _pages[i]; }
  void begin(Page* start = nullptr);                  // onBegin() all pages, show start (or page 0)
  void update();                                      // call every loop after M5.update()
  // Only the pages' background() (data, timers), no touches or drawing: for
  // loops where something else owns the screen (the install prompt). A shown page
  // that became unavailable (engine lock) is left (onLeave) at once, so it stops
  // driving the ignitions; update() then shows the fallback page.
  void background();
  bool show(int index);          // false if not shown (unavailable or already shown)
  bool show(Page* page);
  // Shown when the current page becomes unavailable.
  void setFallbackPage(Page* page) { _fallback = page; }
  int  current() const { return _current; }
  Page* currentPage() const { return _current >= 0 ? _pages[_current] : nullptr; }
  void cancelTouch() { _gestures.cancel(); }   // a prompt or message covers the page
  void repaint();                // draw the shown page again (after something drew over it)
  void recolor();                // the same without clearing first (only the colours changed):
                                 // no black frame, so no flicker (content dimming)
  // Page opened by the left, middle and right touch button (nullptr = none).
  void setButtonPages(Page* left, Page* middle, Page* right) {
    _buttonPages[0] = left;
    _buttonPages[1] = middle;
    _buttonPages[2] = right;
  }

  // A touch button whose page can't be opened now opens this one instead, if that one can.
  void setAlternate(Page* page, Page* instead) { _altFor = page; _alt = instead; }

private:
  bool onTouchDown(int x, int y) override;
  void onDrag(int x, int y) override;
  void onDragEnd(int x, int y) override;
  void onTap(int x, int y) override;
  void onSwipe(Swipe dir) override;

  void enter(Page* page);
  int  indexOf(Page* page) const;
  void handleButtons();
  void drawDots();
  uint32_t availableMask() const;   // bit i = page i available

  std::vector<Page*> _pages;
  int _current = -1;
  bool _left = false;               // current page already left by background() (unavailable)
  Page* _buttonPages[3] = {};
  Page* _altFor = nullptr;
  Page* _alt = nullptr;
  Page* _fallback = nullptr;
  GestureDetector _gestures;
  uint32_t _dotsMask = 0;        // availability the dots were drawn for
};
