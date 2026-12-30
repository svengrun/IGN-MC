// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <sys/socket.h>
// Connections of the window and the unit's web server. On the Mac: sockets of 127.0.0.1 (NetMac.cpp).
// In the browser: requests and replies handed over in memory (NetWeb.cpp), read and written with the same
// recv() and send() the firmware uses.
namespace Sim {
bool netListen(int port);
int  netAccept();                // -1 = none waiting
void netClose(int fd);
bool netWritable(int fd, int ms);
void netSleep(double seconds);   // the browser needs these pauses to pass on touches and requests
}
