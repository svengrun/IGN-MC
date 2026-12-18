// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GatedWebServer.h"
#include <errno.h>
#include <lwip/sockets.h>
#include "RequestCheck.h"

namespace {
void* bigRealloc(void* p, size_t n) { return psramFound() ? ps_realloc(p, n) : realloc(p, n); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }
}  // namespace

// --- GatedClient -----------------------------------------------------------

int GatedClient::available() {
  return _off < _len ? (int)(_len - _off) : NetworkClient::available();
}

int GatedClient::read() {
  return _off < _len ? (uint8_t)buf[_off++] : NetworkClient::read();
}

int GatedClient::read(uint8_t* out, size_t size) {
  if (_off >= _len) return NetworkClient::read(out, size);
  const size_t n = min(size, _len - _off);
  memcpy(out, buf + _off, n);
  _off += n;
  return n;
}

size_t GatedClient::readBytes(char* out, size_t size) {
  size_t n = 0;
  if (_off < _len) n = read((uint8_t*)out, size);
  return n < size ? n + NetworkClient::readBytes(out + n, size - n) : n;
}

int GatedClient::peek() {
  return _off < _len ? (uint8_t)buf[_off] : NetworkClient::peek();
}

void GatedClient::stop() {
  _len = _off = 0;
  NetworkClient::stop();
}

uint8_t GatedClient::connected() {
  return _off < _len ? 1 : NetworkClient::connected();
}

// --- GatedWebServer --------------------------------------------------------

void GatedWebServer::begin() {
  for (Conn& k : _conns)
    if (!k.c.buf) k.c.buf = (char*)bigRealloc(nullptr, REQ_MAX);
  WebServer::begin();
}

NetworkClient& GatedWebServer::client() {
  return _active ? _active->c : _none;
}

void GatedWebServer::drop(Conn& k) {
  k.c.release();
  k.used = false;
}

void GatedWebServer::refuse(Conn& k, const char* status) {
  char msg[96];
  const int n = snprintf(msg, sizeof(msg), "HTTP/1.1 %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", status);
  ::send(k.c.fd(), msg, n, MSG_DONTWAIT);
  drop(k);
}

// Takes in new connections, reads what has arrived on all of them, and returns the
// oldest one whose request is complete (a disconnected client if there is none).
NetworkClient& GatedWebServer::acceptClient() {
  _active = nullptr;
  const uint32_t now = millis();
  for (Conn& k : _conns) {
    if (k.used || !k.c.buf) continue;
    NetworkClient c = _server.accept();
    if (c.fd() < 0) break;
    k.c.attach(c);
    k.used = true;
    k.seq = _seq++;
    k.since = k.last = now;
  }

  Conn* next = nullptr;
  for (Conn& k : _conns) {
    if (!k.used) continue;
    RequestCheck::Result r = RequestCheck::check(k.c.buf, k.c.have(), REQ_MAX, _uploadPath);
    bool closed = false;
    while (r == RequestCheck::Result::Wait) {
      const int n = recv(k.c.fd(), k.c.buf + k.c.have(), REQ_MAX - k.c.have(), MSG_DONTWAIT);
      if (n <= 0) {
        closed = n == 0 || !wouldBlock();
        break;
      }
      k.c.got(n);
      k.last = now;
      r = RequestCheck::check(k.c.buf, k.c.have(), REQ_MAX, _uploadPath);
    }
    if (r == RequestCheck::Result::TooBig || r == RequestCheck::Result::Bad) {
      refuse(k, r == RequestCheck::Result::TooBig ? "413 Payload Too Large" : "400 Bad Request");
    } else if (r == RequestCheck::Result::Wait) {
      if (closed || now - k.last >= IDLE_MS || now - k.since >= TOTAL_MS) drop(k);
    } else if (!next || (int32_t)(k.seq - next->seq) < 0) {
      next = &k;
    }
  }

  // All places taken and someone waiting: the oldest connection that hasn't sent
  // anything gives up its place (browsers open spare ones; they just reconnect). Only
  // now, after reading: a request that came in since the last pass counts.
  Conn* silent = nullptr;
  bool full = true;
  for (Conn& k : _conns) {
    if (!k.used) { full = false; break; }
    if (k.c.have() == 0 && now - k.since >= SPARE_MS && (!silent || (int32_t)(k.seq - silent->seq) < 0)) silent = &k;
  }
  if (full && silent && _server.hasClient()) drop(*silent);   // its place is filled on the next pass

  if (!next) return _none;

  bool room = false;   // its reply may need a place to wait
  for (const Reply& r : _replies) room |= !r.buf;
  if (!room) return _none;
  _active = next;
  return next->c;
}

// The server is done with the active connection. The rest of its reply moves to
// _replies, which keeps the connection open until that is out.
void GatedWebServer::closeClient() {
  if (_cur.buf) {
    Reply* to = nullptr;
    if (_active && _active->c.fd() >= 0)   // not dropped meanwhile (stop())
      for (Reply& r : _replies)
        if (!r.buf) { to = &r; break; }
    if (to) {
      *to = _cur;
      to->c = _active->c;   // shares the socket
      to->last = millis();
      _cur.buf = nullptr;   // now theirs
    }
    clear(_cur);
  }
  if (_active) drop(*_active);
  _active = nullptr;
  WebServer::closeClient();
}

void GatedWebServer::clear(Reply& r) {
  free(r.buf);
  r.buf = nullptr;
  r.len = r.off = 0;
  r.c = NetworkClient();   // last one to let go closes the socket; sent data still goes out
}

// Sends what the socket takes now and keeps the rest.
size_t GatedWebServer::put(const char* b, size_t l) {
  const int fd = client().fd();
  if (fd < 0) return 0;
  size_t done = 0;
  while (!_cur.buf && done < l) {
    const int n = ::send(fd, b + done, l - done, MSG_DONTWAIT);
    if (n > 0) { done += n; continue; }
    if (n < 0 && !wouldBlock()) { client().stop(); return done; }
    break;
  }
  if (done == l) return l;
  const size_t rest = l - done;
  char* p = (char*)bigRealloc(_cur.buf, _cur.len + rest);
  if (!p) {   // out of memory: a cut-off reply, not a wrong one
    clear(_cur);
    client().stop();
    return done;
  }
  memcpy(p + _cur.len, b + done, rest);
  _cur.buf = p;
  _cur.len += rest;
  return l;
}

void GatedWebServer::pumpReplies() {
  const uint32_t t0 = micros();
  for (Reply& r : _replies) {
    if (!r.buf) continue;
    bool failed = false;
    while (r.off < r.len && micros() - t0 < SLICE_US) {
      const int n = ::send(r.c.fd(), r.buf + r.off, r.len - r.off, MSG_DONTWAIT);
      if (n > 0) { r.off += n; r.last = millis(); continue; }
      failed = n < 0 && !wouldBlock();
      break;
    }
    if (failed || r.off == r.len || millis() - r.last >= STUCK_MS) clear(r);
  }
}

bool GatedWebServer::sending(const NetworkClient& c) const {
  for (const Reply& r : _replies)
    if (r.buf && r.c.fd() == c.fd()) return true;
  return false;
}
