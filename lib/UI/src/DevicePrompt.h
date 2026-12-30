// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The question before something that restarts the unit: install firmware (from the SD card
// on the Setup page, or uploaded on the web page) or a factory reset asked for on the web
// page. Both need a second tap when it matters: an older firmware, and every reset.
// For web requests it is drawn over whatever page is shown, and main.cpp routes touches
// here (instead of the pages) while it is open; the Setup page has one of its own.

#include <stddef.h>
#include <stdint.h>

class DevicePrompt {
public:
  enum class Action : uint8_t { None, Cancel, Confirm };

  // line = the file's name on the card; nullptr = uploaded on the web page.
  void askInstall(const char* newVersion, const char* running, size_t size, const char* line);
  void askReset(bool wifi, bool unread);   // unread: an ignition may still run a timing preset
  void close() { _kind = Kind::None; }
  bool isOpen() const { return _kind != Kind::None; }

  Action onTap(int x, int y);       // Confirm only once it is really confirmed
  void update();                    // every loop while open: the reset's "Sure?" times out
  void redraw() { if (isOpen()) draw(); }   // after something drew over it
  void drawBusy();                  // confirmed: "Installing..." / "Resetting..." for the buttons
  void drawMessage(const char* msg);        // in place of the buttons

private:
  enum class Kind : uint8_t { None, Install, Reset };

  void draw();
  void drawResetButton();

  Kind     _kind = Kind::None;
  bool     _second = false;         // the second tap is being asked for
  uint32_t _secondAt = 0;           // since when
  bool     _wifi = false;           // reset: the Wi-Fi settings too
  bool     _unread = false;
  bool     _fromSd = false;
  char     _new[16] = "", _running[16] = "";
  char     _line[64] = "";
  size_t   _size = 0;
};
