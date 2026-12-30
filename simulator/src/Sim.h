// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <string>
// Program-wide things of the simulator (main.cpp).
namespace Sim {
extern std::string data, boardDir;          // data/, data/cores3/
extern bool restarted;                      // this start is a restart of the unit
void tick();                                // the world, the window's server
[[noreturn]] void relaunch(const char* how);   // "--restart" by the firmware, "--on" = power-on, "--off"
double upSeconds();                         // since this power-on
uint32_t webRequestAge();                   // ms since the last request to the unit's web page
void webRequest();
extern int port;
int nextClient(bool take);                    // a connection for the unit's web server, -1 = none
}
