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
  void close() { _open = false; _armedAt = 0; }
  bool isOpen() const { return _open; }
  void redraw() { if (_open) draw(); }
  // Reset needs two taps: the first turns the button into "Sure?" for 3 s.
  Action onTap(int x, int y);
  void update();                    // every loop while open: "Sure?" times out
  void drawBusy(const char* msg);   // in place of the buttons

private:
  void draw();
  void drawReset();
  bool _open = false;
  bool _wifi = false;
  uint32_t _armedAt = 0;            // first Reset tap (0 = not armed)
};
