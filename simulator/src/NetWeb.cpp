// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#ifdef __EMSCRIPTEN__
#include "Net.h"
#include <emscripten.h>
#include <errno.h>
#include <string.h>
#include <deque>
#include <map>
#include <string>

// worker.js: the reply is complete (n = 0: none, the connection was dropped) / so much of the request was read
EM_JS(void, jsReply, (int id, const char* p, int n), { simReply(id, p, n); });
EM_JS(void, jsTaken, (int id, int n), { simTaken(id, n); });

namespace {
struct Conn { std::string in; size_t at = 0, told = 0; std::string out; };
std::map<int, Conn> conns;
std::deque<int> fresh;
constexpr int FIRST = 100000;          // apart from the file descriptors
}

// A whole request from the page.
extern "C" EMSCRIPTEN_KEEPALIVE void simRequest(int id, const char* p, int n) {
  conns[FIRST + id].in.assign(p, n);
  fresh.push_back(FIRST + id);
}

// In place of the C library's.
extern "C" ssize_t recv(int fd, void* b, size_t n, int flags) {
  auto i = conns.find(fd);
  if (i == conns.end()) { errno = EBADF; return -1; }
  Conn& c = i->second;
  n = std::min(n, c.in.size() - c.at);
  if (!n) { errno = EAGAIN; return -1; }     // the page is still there, waiting for its reply
  memcpy(b, c.in.data() + c.at, n);
  if (flags & MSG_PEEK) return n;
  c.at += n;
  if (c.at - c.told > 20000) jsTaken(fd - FIRST, (int)(c.told = c.at));
  return n;
}
extern "C" ssize_t send(int fd, const void* b, size_t n, int) {
  auto i = conns.find(fd);
  if (i == conns.end()) { errno = EPIPE; return -1; }
  i->second.out.append((const char*)b, n);
  return n;
}

namespace Sim {
bool netListen(int) { return true; }
int netAccept() {
  if (fresh.empty()) return -1;
  const int fd = fresh.front();
  fresh.pop_front();
  return fd;
}
void netClose(int fd) {
  auto i = conns.find(fd);
  if (i == conns.end()) return;
  jsReply(fd - FIRST, i->second.out.data(), (int)i->second.out.size());
  conns.erase(i);
}
bool netWritable(int, int) { return true; }
void netSleep(double seconds) { emscripten_sleep((unsigned)(seconds * 1000)); }
}
#endif
