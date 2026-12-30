// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// One P-Mag for the host tests: RAM and flash settings, stream, lost and damaged replies.
// Runs on the simulated clock (simMs, stub/Arduino.h).
#include <Arduino.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "Rs232Port.h"

struct FakePMag {
  Rs232Port port;
  std::map<char, int> flash{{'c', 0}, {'n', 20}, {'m', 11}, {'d', 0}, {'t', 2}, {'l', 3}, {'u', 41}, {'p', 0x50}};
  std::map<char, int> ram = flash;
  int rpm = 0;
  int mode = 0;                               // 1 = switched off (mag check)
  bool on = true, stream = false;
  uint32_t nextFrame = 0;
  uint32_t firstFrame = 400;                  // after "/I1" (its own clock: up to 1 s)
  std::vector<std::string> sent;              // commands received, in order
  std::function<bool(const std::string&)> lose;     // true: no reply to this one
  std::function<int(char, int)> damage;       // changes a reply's value
  std::vector<std::pair<uint32_t, std::string>> out;

  void power(bool x) { on = x; stream = false; if (x) ram = flash; }
  void run() {
    size_t cr;
    while ((cr = port.tx.find('\r')) != std::string::npos) {
      std::string c = port.tx.substr(0, cr);
      port.tx.erase(0, cr + 1);
      if (!c.empty() && on) command(c);
    }
    if (on && stream && (int32_t)(simMs - nextFrame) >= 0) {
      char b[32];
      snprintf(b, sizeof(b), "=%04X0F00%02X8C141718\r", rpm, mode);
      out.push_back({simMs, b});
      nextFrame = simMs + 1000;
    }
    for (size_t i = 0; i < out.size();)
      if ((int32_t)(simMs - out[i].first) >= 0) {
        for (char ch : out[i].second) port.rx.push_back(ch);
        out.erase(out.begin() + i);
      } else i++;
  }
  void command(const std::string& c) {
    sent.push_back(c);
    if (c == "/I1") { stream = true; nextFrame = simMs + firstFrame; }
    if (c == "/I0") stream = false;
    const char k = c.size() > 1 ? c[1] : 0;
    if (lose && lose(c)) return;
    std::string r = c + "\r";
    if (k >= 'a' && ram.count(k)) {
      char b[8];
      snprintf(b, sizeof(b), "%c%02X\r", k, (damage ? damage(k, ram[k]) : ram[k]) & 0xFF);
      r = b + r;
    } else if (k == 'W') {
      flash = ram;
    } else if (strchr("CNMDTL", k) && k) {
      int v = atoi(c.c_str() + 2);
      if (k == 'C' && v < 0) v += 255;         // one's complement
      ram[(char)(k + 32)] = v;
    }
    out.push_back({simMs + 70, r});
  }
  int count(const char* c) const { int n = 0; for (auto& s : sent) n += s == c; return n; }
};
