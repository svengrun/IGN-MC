// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __EMSCRIPTEN__
#include "Net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace Sim {
static int listener = -1;

bool netListen(int port) {
  listener = socket(AF_INET, SOCK_STREAM, 0);
  int on = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  fcntl(listener, F_SETFD, FD_CLOEXEC);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(listener, (sockaddr*)&a, sizeof(a)) || listen(listener, 32)) {
    fprintf(stderr, "Port %d: %s\n", port, strerror(errno));
    return false;
  }
  fcntl(listener, F_SETFL, O_NONBLOCK);
  return true;
}
int netAccept() {
  const int c = accept(listener, nullptr, nullptr);
  if (c < 0) return -1;
  fcntl(c, F_SETFD, FD_CLOEXEC);
  int on = 1;
  setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
  return c;
}
void netClose(int fd) { close(fd); }
bool netWritable(int fd, int ms) { pollfd p = {fd, POLLOUT, 0}; return poll(&p, 1, ms) > 0; }
void netSleep(double seconds) { usleep((useconds_t)(seconds * 1e6)); }
}
#endif
