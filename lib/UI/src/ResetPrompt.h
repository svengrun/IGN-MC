// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Asks on the device whether to do a factory reset requested on the web page,
// drawn over whatever page is shown (like InstallPrompt; main.cpp routes the
// touches here while it is open).

#include <stdint.h>

class ResetPrompt {
public:
  enum class Action : uint8_t { None, Cancel, Reset };

  void open(bool wifi);
  void close() { _open = false; }
  bool isOpen() const { return _open; }
  void redraw() { if (_open) draw(); }
  Action onTap(int x, int y);
  void drawBusy(const char* msg);   // in place of the buttons

private:
  void draw();
  bool _open = false;
  bool _wifi = false;
};
