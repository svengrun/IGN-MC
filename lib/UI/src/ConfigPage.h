// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "Page.h"
#include "ConfigPoller.h"
#include "EngineLock.h"

// Configuration of both ignitions side by side: constellation shift, max
// advance, max rpm and the current prop angle. Fields turn red when left and
// right differ (prop angle: by more than 2 deg, measured around the circle).
// The values come from ConfigPoller, which runs while this page is shown (it
// also serves the web page, which can write settings). The title shows a
// running web write ("Writing", then "Written" / "Write failed").
// Unavailable while the engine lock is set (either tach above 50 rpm):
// PageManager then skips it, or leaves it for the fallback (E-Mag) page.
class ConfigPage : public Page {
public:
  ConfigPage(ConfigPoller& poller, const EngineLock& lock) : _poller(poller), _lock(lock) {}

  void onEnter() override;
  void onLeave() override { _poller.stop(); }
  void repaint() override;   // redraw only: the poller (and a running write) carry on
  void background() override { _poller.update(); }   // runs only while started (page shown)
  void update() override;                             // drawing
  bool available() const override { return !_lock.locked(); }

private:
  static constexpr int ROWS = 4;   // shift, max advance, max rpm, prop angle

  struct Cell {                    // what is on screen, to redraw only on change
    char text[12] = {};
    bool red = false;
    bool drawn = false;
  };

  bool mismatch(int row) const;
  void drawStatic();
  void drawTitle();
  void drawCells();
  void drawCell(int row, int side, const char* text, bool red);

  ConfigPoller&     _poller;
  const EngineLock& _lock;
  Cell     _cells[ROWS][2];
  int      _title = -1;            // title state on screen
  uint32_t _lastDraw = 0;
};
