// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "Page.h"
#include "ConfigPoller.h"
#include "StoredCheck.h"
#include "EngineLock.h"

// Configuration of both ignitions side by side: ADV shift, max
// advance, max rpm and the current prop angle. Fields turn red when left and
// right differ (prop angle: by more than 2 deg, measured around the circle).
// The values come from ConfigPoller, which runs while this page is shown (it
// also serves the web page, which can write settings). The title shows a
// running web write ("Writing", then "Written" / "Write failed").
// Stored check (StoredCheck): when the first read after power-up differs from
// IGN-MC's last write, a red banner covers the title row (once per power-up,
// Close or a tap on it closes it; Accept, tapped twice, makes the values read
// now the reference: StoredCheck::accept); each shown value that differs gets "written X" under it
// (and a red box on a black cell), and a red tag next to the title names the
// ones not shown here (start delay, ppr, LED mode), until the next write.
// Unavailable while the engine turns (EngineLock: a tach or the stream above 50 rpm):
// PageManager then skips it, or leaves it for the fallback (E-Mag) page.
class ConfigPage : public Page {
public:
  ConfigPage(ConfigPoller& poller, StoredCheck& stored, EngineLock& lock)
      : _poller(poller), _stored(stored), _lock(lock) {}

  void onEnter() override;
  void onLeave() override { _poller.stop(); }
  void repaint() override;   // redraw only: the poller (and a running write) carry on
  void background() override;                         // the poller, only while started (page shown)
  void update() override;                             // drawing
  bool available() const override { return !_lock.turning(); }
  void onTap(int x, int y) override;

private:
  static constexpr int ROWS = 4;   // ADV shift, max ADV, max rpm, prop angle

  struct Cell {                    // what is on screen, to redraw only on change
    char text[12] = {};
    bool red = false;
    char sub[20] = {};             // "written X" / "accepted X" (stored check), "" = none
    bool frame = false;            // red box drawn around it
    bool drawn = false;
  };

  bool mismatch(int row) const;
  void drawStatic();
  void drawTitle();
  void drawCells();
  void drawCell(int row, int side, const char* text, bool red, const char* sub);
  void drawTag();
  void drawBanner();
  void closeBanner();

  ConfigPoller&     _poller;
  StoredCheck&      _stored;
  EngineLock&       _lock;
  Cell     _cells[ROWS][2];
  int      _title = -1;            // title state on screen
  uint32_t _lastDraw = 0;
  char     _tag[24] = "";          // tag on screen ("" = none)
  bool     _tagShown = false;      // _tag is what the screen shows
  bool     _banner = false;        // "not as written" banner over the title row
  uint8_t  _bannerSides = 0;       // bit 0 left, bit 1 right
  uint32_t _armedAt = 0;           // Accept tapped once (millis), 0 = not
};
