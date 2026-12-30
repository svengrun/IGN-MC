// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// WebServer.h on connections of Net.h. The window's server (main.cpp) hands over the connections meant
// for the unit: /web (its page) and /api/...
#include <WebServer.h>
#include <errno.h>
#include <WiFi.h>
#include "Net.h"
#include "Sim.h"

NetworkClient::NetworkClient(int fd) : _s(new int(fd), [](int* p) { Sim::netClose(*p); delete p; }) {}

int NetworkClient::available() {
  char b[4096];
  const ssize_t n = _s ? recv(*_s, b, sizeof(b), MSG_PEEK | MSG_DONTWAIT) : 0;
  return n > 0 ? (int)n : 0;
}
int NetworkClient::read(uint8_t* b, size_t n) { return _s ? (int)recv(*_s, b, n, MSG_DONTWAIT) : -1; }
int NetworkClient::read() { uint8_t c; return read(&c, 1) == 1 ? c : -1; }
int NetworkClient::peek() { uint8_t c; return _s && recv(*_s, &c, 1, MSG_PEEK | MSG_DONTWAIT) == 1 ? c : -1; }
size_t NetworkClient::readBytes(char* b, size_t n) {
  size_t got = 0;
  uint32_t last = millis();
  while (got < n && _s && millis() - last < 5000) {
    const ssize_t r = recv(*_s, b + got, n - got, MSG_DONTWAIT);
    if (r > 0) { got += r; last = millis(); continue; }
    if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) break;
    delay(1);
  }
  return got;
}
uint8_t NetworkClient::connected() {
  if (!_s) return 0;
  char c;
  const ssize_t n = recv(*_s, &c, 1, MSG_PEEK | MSG_DONTWAIT);
  return n > 0 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
}
size_t NetworkClient::write(const uint8_t* d, size_t n) {
  size_t done = 0;
  while (done < n && _s) {
    const ssize_t r = ::send(*_s, d + done, n - done, MSG_DONTWAIT);
    if (r > 0) { done += r; continue; }
    if (errno != EAGAIN && errno != EWOULDBLOCK) break;
    if (!Sim::netWritable(*_s, 5000)) break;
  }
  return done;
}

NetworkClient NetworkServer::accept() {
  const int c = Sim::nextClient(true);
  if (c < 0) return NetworkClient();
  NetworkClient n(c);
  if (WiFi.getMode() == WIFI_OFF || (WiFi.getMode() == WIFI_STA && WiFi.status() != WL_CONNECTED)) return NetworkClient();
  return n;
}
bool NetworkServer::hasClient() { return Sim::nextClient(false) >= 0; }

// --- Requests --------------------------------------------------------------
String WebServer::header(const char* n) const { auto i = _in.find(n); return i == _in.end() ? String() : i->second; }

// The window is on 127.0.0.1:<port>; the unit expects its own address there.
String WebServer::hostHeader() const {
  const String h = header("Host"), port = ":" + String(Sim::port);
  if (h == "127.0.0.1" + port || h == "localhost" + port)
    return (WiFi.getMode() == WIFI_AP ? WiFi.softAPIP() : WiFi.localIP()).toString();
  return h;
}

bool WebServer::readLine(String& l) {
  l = "";
  char c;
  while (client().readBytes(&c, 1) == 1) {
    if (c == '\n') return true;
    if (c != '\r') l += c;
    if (l.size() > 8000) return false;
  }
  return false;
}

static String urlDecode(const std::string& s) {
  String o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
    else o += s[i];
  }
  return o;
}
void WebServer::parseArgs(const std::string& s) {
  for (size_t a = 0; a < s.size();) {
    size_t e = s.find('&', a);
    if (e == s.npos) e = s.size();
    const std::string kv = s.substr(a, e - a);
    const size_t q = kv.find('=');
    if (kv.size()) _args[urlDecode(kv.substr(0, q))] = q == kv.npos ? String() : urlDecode(kv.substr(q + 1));
    a = e + 1;
  }
}

// One file part after another; false = the connection ended or was dropped.
bool WebServer::readUpload(const Fn& up, const std::string& boundary) {
  const std::string mark = "\r\n--" + boundary;
  String l;
  if (!readLine(l) || l != "--" + boundary) return false;
  for (;;) {
    bool file = false;
    for (;;) {                                   // the part's headers
      if (!readLine(l)) return false;
      if (!l.size()) break;
      if (l.find("filename=") != l.npos) file = true;
    }
    _upload.reset(new HTTPUpload());
    HTTPUpload& u = *_upload;
    if (file) { u.status = UPLOAD_FILE_START; up(); u.status = UPLOAD_FILE_WRITE; }
    auto flush = [&] { if (file && u.currentSize) { up(); u.totalSize += u.currentSize; u.currentSize = 0; } };
    auto put = [&](char c) { u.buf[u.currentSize++] = (uint8_t)c; if (u.currentSize == HTTP_UPLOAD_BUFLEN) flush(); if (!file) u.currentSize = 0; };
    std::string hold;                            // the end of what came, while it may be the boundary
    char b[4096];
    size_t n = 0, at = 0;
    for (;;) {
      if (at == n) {
        if (client().fd() < 0) return false;     // refused: the handler closed it
        n = client().readBytes(b, 1);            // wait for one, then take what is there
        if (!n) { u.status = UPLOAD_FILE_ABORTED; if (file) up(); return false; }
        const int more = client().read((uint8_t*)b + 1, sizeof(b) - 1);
        if (more > 0) n += more;
        at = 0;
        Sim::tick();
      }
      hold += b[at++];
      while (hold.size() && mark.compare(0, hold.size(), hold)) { put(hold[0]); hold.erase(0, 1); if (client().fd() < 0) return false; }
      if (hold == mark) break;
    }
    // Bytes behind the boundary that were already taken in: the line end or "--", then maybe a next part.
    const std::string rest(b + at, n - at);
    flush();
    if (client().fd() < 0) return false;
    if (file) { u.status = UPLOAD_FILE_END; up(); }
    if (client().fd() < 0) return false;
    if (rest.compare(0, 2, "--") == 0) return true;
    if (rest.size() < 2) { char c[2]; client().readBytes(c, 2 - rest.size()); if ((rest.size() ? rest[0] : c[0]) == '-') return true; continue; }
    return false;                                // more parts in one block: not needed here
  }
}

void WebServer::handleClient() {
  NetworkClient& c = acceptClient();
  if (!c.connected()) return;
  Sim::webRequest();
  _args.clear();
  _in.clear();
  _headers = "";
  _setLength = -1;
  String l;
  bool ok = readLine(l);
  const size_t a = l.find(' '), b = l.rfind(' ');
  ok = ok && a != l.npos && b > a;
  const HTTPMethod m = l.startsWith("POST ") ? HTTP_POST : HTTP_GET;
  std::string uri = ok ? l.substr(a + 1, b - a - 1) : "";
  while (ok && (ok = readLine(l)) && l.size()) {
    const size_t p = l.find(':');
    if (p == l.npos) continue;
    String v(l.substr(p + 1));
    v.trim();
    _in[l.substr(0, p)] = v;
  }
  if (!ok) { c.stop(); return closeClient(); }
  if (const size_t q = uri.find('?'); q != uri.npos) { parseArgs(uri.substr(q + 1)); uri.erase(q); }
  if (uri == "/web") uri = "/";
  _length = (int)header("Content-Length").toInt();
  const Route* r = nullptr;
  for (const Route& x : _routes) if (x.uri == uri && x.m == m) { r = &x; break; }

  const String type = header("Content-Type");
  if (r && r->up && type.startsWith("multipart/form-data")) {
    const size_t p = type.find("boundary=");
    std::string bd = p == type.npos ? "" : type.substr(p + 9);
    if (bd.size() > 1 && bd[0] == '"') bd = bd.substr(1, bd.find('"', 1) - 1);
    if (bd.empty() || bd.size() > 70 || !readUpload(r->up, bd)) {   // no reply, or the handler gave one
      if (client().fd() >= 0) client().stop();
      return closeClient();
    }
  } else if (_length > 0 && _length <= 100000) {
    std::string body(_length, 0);
    body.resize(c.readBytes(&body[0], _length));
    if (!type.startsWith("text/plain")) parseArgs(body);
  }
  if (r) r->f(); else if (_notFound) _notFound();
  closeClient();
}

void WebServer::send(int code, const char* type, const String& body) {
  static const std::map<int, const char*> TEXT = {{200, "OK"}, {202, "Accepted"}, {204, "No Content"}, {400, "Bad Request"},
    {403, "Forbidden"}, {404, "Not Found"}, {409, "Conflict"}, {423, "Locked"}, {500, "Internal Server Error"}, {503, "Service Unavailable"}};
  auto t = TEXT.find(code);
  String h = "HTTP/1.1 " + String(code) + " " + (t == TEXT.end() ? "" : t->second) + "\r\n";
  if (type && *type) h += "Content-Type: " + String(type) + "\r\n";
  if (code != 204) h += "Content-Length: " + String((unsigned long)(_setLength >= 0 ? _setLength : (long)body.size())) + "\r\n";
  h += _headers + "Connection: close\r\n\r\n";
  _headers = "";
  _setLength = -1;
  _currentClientWrite(h.data(), h.size());
  if (body.size()) _currentClientWrite(body.data(), body.size());
}
