// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Asks on the device whether to install firmware uploaded from the web page,
// drawn over whatever page is shown. An older version than the running one
// needs a second Install. main.cpp routes touches here (instead of the pages)
// while it is open.

#include <stddef.h>
#include <stdint.h>

class InstallPrompt {
public:
  enum class Action : uint8_t { None, Cancel, Install };

  void open(const char* newVersion, const char* running, size_t size);
  void close() { _open = false; }
  bool isOpen() const { return _open; }
  void redraw() { if (_open) draw(); }   // after something drew over it (a screenshot repaint)
  Action onTap(int x, int y);       // Install only once confirmed (twice for an older one)
  void drawBusy(const char* msg);   // in place of the buttons, e.g. "Installing..."

private:
  void draw();

  bool   _open = false;
  bool   _older = false;
  bool   _askOlder = false;         // second step shown
  char   _new[16] = "";
  char   _running[16] = "";
  size_t _size = 0;
};
