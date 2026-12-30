// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "Page.h"
#include "ConfigPoller.h"
#include "BaseConfig.h"
#include "EngineLock.h"

// Configuration of both ignitions side by side: ADV shift, max
// advance, max rpm and the current prop angle. The prop angle turns red when left and right
// differ by more than 2 deg (measured around the circle).
// The values come from ConfigPoller, which runs while this page is shown (it
// also serves the web page, which can write settings). The title shows a
// running web write ("Writing", then "Written" / "Write failed").
// Compared with BASE (BaseConfig), by a banner over the title row that stays until it is
// settled; its button takes two taps:
//  - no BASE stored: blue; both sides the same: "Store as BASE". Different: values red, chosen on the web page.
//  - a side runs none of the known sets: red, what differs boxed with "BASE X" under it (start
//    delay, ppr and LED mode have no row: in the banner), "Write BASE" to that side.
//  - both on the same preset: yellow, "Back to BASE" (nothing stored); on different ones: red.
// With only one ignition fitted (ConfigPoller::fitted) the other column is grey and doesn't count.
// Unavailable while the engine turns (EngineLock: a tach or the stream above 50 rpm):
// PageManager then skips it, or leaves it for the fallback (E-Mag) page.
class ConfigPage : public Page {
public:
  ConfigPage(ConfigPoller& poller, BaseConfig& base, EngineLock& lock) : _poller(poller), _base(base), _lock(lock) {}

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
    bool off = false;              // a preset's value: yellow
    char sub[20] = {};             // "BASE X" under a value that isn't, "" = none
    bool frame = false;            // red box drawn around it
    bool drawn = false;
  };

  bool mismatch(int row) const;
  void drawStatic();
  void drawTitle();
  void drawCells();
  void drawCell(int row, int side, const char* text, bool red, const char* sub, bool off = false);
  void drawBanner();
  enum class Action : uint8_t { None, StoreBase, WriteBase, BackToBase };
  struct Banner {                  // over the title row; no line = the title row itself
    char     line[2][40] = {"", ""};
    uint16_t bg = 0, fg = 0;
    Action   action = Action::None;
    uint8_t  sides = 0;            // Write BASE: the ones it names
    bool operator==(const Banner& o) const;
  };
  void wanted(Banner& b) const;
  void failed(Banner& b) const;    // a write failed, or was refused, just now: says why
  void differing(char* out, size_t len, uint8_t sides) const;

  ConfigPoller&     _poller;
  BaseConfig&       _base;
  EngineLock&       _lock;
  Cell     _cells[ROWS][2];
  uint8_t  _fitted = 3;            // columns as drawn: bit 0 left, 1 right
  int      _title = -1;            // title state on screen
  uint32_t _lastDraw = 0;
  Banner   _banner;                // on screen
  uint32_t _enterMs = 0;
  const char* _refused = "";       // why the button's last use did nothing
  uint32_t _refusedMs = 0;
  uint32_t _armedAt = 0;           // button tapped once (millis), 0 = not
};
