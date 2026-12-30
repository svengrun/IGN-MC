// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FactoryReset.h"
#include <Preferences.h>

namespace FactoryReset {
int run(bool wifi) {
  // Names as used by BrightnessControl (main.cpp), Feedback, SerialLogger, main.cpp
  // (tach ppr), DisplaySettings, BaseConfig and WifiManager; cfgrec, presets: earlier firmware.
  static const char* const NS[] = {"brightness", "touchfb", "log", "tach", "display", "base", "cfgrec", "presets"};
  int n = 0;
  auto clear = [&](const char* ns) {
    Preferences p;
    if (p.begin(ns, false)) {
      if (p.clear()) n++;
      p.end();
    }
  };
  for (const char* ns : NS) clear(ns);
  if (wifi) clear("wifi");
  return n;
}
}  // namespace FactoryReset
