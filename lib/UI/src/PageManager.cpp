// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PageManager.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Feedback.h"

void PageManager::begin(Page* start) {
  for (Page* p : _pages) p->onBegin();
  int i = indexOf(start);
  if (i < 0 || !_pages[i]->available()) i = indexOf(_fallback);
  show(i < 0 ? 0 : i);
}

int PageManager::indexOf(Page* page) const {
  for (int i = 0; i < (int)_pages.size(); i++)
    if (page && _pages[i] == page) return i;
  return -1;
}

bool PageManager::show(Page* page) {
  int i = indexOf(page);
  return i >= 0 && show(i);
}

bool PageManager::show(int index) {
  if (_pages.empty()) return false;
  index = constrain(index, 0, (int)_pages.size() - 1);
  if (index == _current || !_pages[index]->available()) return false;

  if (_current >= 0 && !_left) _pages[_current]->onLeave();
  _left = false;
  _current = index;
  enter(_pages[_current]);
  return true;
}

namespace {
// Every page starts from the same text state, whatever was drawn before
// (pages like BrightnessPage don't set a font themselves).
void clearScreen() {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setFont(&fonts::Font0);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(top_left);
  M5.Display.setTextPadding(0);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}
}  // namespace

void PageManager::repaint() {
  if (_current < 0) return;
  if (_left || !_pages[_current]->available()) { update(); return; }   // switch, don't redraw it
  clearScreen();
  _pages[_current]->repaint();
  drawDots();
}

void PageManager::recolor() {
  if (_current < 0 || _left || !_pages[_current]->available()) return;   // update() switches it
  _pages[_current]->repaint();   // every page draws its own backgrounds, so drawing over is enough
  drawDots();
}

void PageManager::enter(Page* page) {
  clearScreen();
  page->onEnter();
  drawDots();
}

void PageManager::update() {
  if (_current < 0) return;
  if (!_pages[_current]->available()) show(_fallback);
  else if (_left) { _left = false; enter(_pages[_current]); }   // left by background(), available again
  // Dots show only the available pages: redraw when that changes.
  if (availableMask() != _dotsMask) drawDots();
  _gestures.update();
  handleButtons();
  background();
  _pages[_current]->update();
}

void PageManager::background() {
  if (_current >= 0 && !_left && !_pages[_current]->available()) {
    _pages[_current]->onLeave();   // e.g. Config: the poller stops, a web write is aborted
    _left = true;
  }
  for (Page* p : _pages) p->background();
}

// Touch buttons below the screen.
void PageManager::handleButtons() {
  bool a = M5.BtnA.wasPressed(), b = M5.BtnB.wasPressed(), c = M5.BtnC.wasPressed();
  if (!(a || b || c)) return;
  Page* target = a ? _buttonPages[0] : b ? _buttonPages[1] : _buttonPages[2];
  if (target && target == _altFor && !target->available() && _alt && _alt->available()) target = _alt;
  // Already shown counts as done; a blocked page (engine lock) as refused.
  if (target == _pages[_current] || show(target)) Feedback::click();
  else                                           Feedback::refuse();
}

uint32_t PageManager::availableMask() const {
  uint32_t m = 0;
  for (int i = 0; i < (int)_pages.size() && i < 32; i++)
    if (_pages[i]->available()) m |= 1u << i;
  return m;
}

// One dot per available page (blocked pages, e.g. Config above 50 rpm, have none).
void PageManager::drawDots() {
  _dotsMask = availableMask();
  int n = 0;
  for (int i = 0; i < (int)_pages.size(); i++)
    if (_dotsMask & (1u << i)) n++;
  const int y = Layout::CONTENT_H + Layout::DOTS_H / 2;
  M5.Display.fillRect(0, Layout::CONTENT_H, Layout::SCREEN_W, Layout::DOTS_H, TFT_BLACK);
  int k = 0;
  for (int i = 0; i < (int)_pages.size(); i++) {
    if (!(_dotsMask & (1u << i))) continue;
    int x = Layout::SCREEN_W / 2 + (int)((k++ - (n - 1) / 2.0f) * 14);
    bool active = (i == _current);
    M5.Display.fillCircle(x, y, active ? 4 : 3, active ? TFT_WHITE : TFT_DARKGREY);
  }
}

bool PageManager::onTouchDown(int x, int y) { return _pages[_current]->onTouchDown(x, y); }
void PageManager::onDrag(int x, int y)      { _pages[_current]->onDrag(x, y); }
void PageManager::onDragEnd(int x, int y)   { _pages[_current]->onDragEnd(x, y); }
void PageManager::onTap(int x, int y)       { _pages[_current]->onTap(x, y); }

void PageManager::onSwipe(Swipe dir) {
  // Finger moved left -> next page; finger moved right -> previous page.
  // Unavailable pages are skipped.
  const int step = dir == Swipe::Left ? 1 : -1;
  for (int i = _current + step; i >= 0 && i < (int)_pages.size(); i += step)
    if (_pages[i]->available()) { show(i); Feedback::click(); return; }
  Feedback::refuse();   // no page further that way
}
