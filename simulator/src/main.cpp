// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// IGN-MC simulator: the unit's firmware (src/main.cpp, unchanged) in a simulated aircraft.
//   sim-cores3 --data DIR --window FILE [--port 8080]
// 127.0.0.1:<port>/ is the simulator's window (window.html), /web the unit's own web page. One port for both:
// browsers don't let a page embedded from another one ask its yes / no questions.
// The browser version (web/) has no server: page.js hands it the same requests in memory.
// One thread: setup() and loop() run as on the unit; delay(), yield() and every pass of loop()
// move the world on and serve the window. A restart of the unit starts the program afresh.
#include <errno.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include <mach-o/dyld.h>
#endif
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <deque>
#include <list>
#include <M5Unified.h>
#include <WiFi.h>
#include "../../src/FwVersion.h"
#include "Net.h"
#include "Sim.h"
#include "World.h"

void setup();
void loop();

namespace Sim {
std::string data = "data", boardDir;
bool restarted = false;
int  port = 8080;
static std::string windowFile;
static bool off = false;               // the unit has no power
static double t0 = World::now();
static double lastWeb = -1e9;
static volatile sig_atomic_t quit = 0;

double   upSeconds() { return World::now() - t0; }
void     webRequest() { lastWeb = World::now(); }
uint32_t webRequestAge() { return (uint32_t)min(1e9, (World::now() - lastWeb) * 1000); }

#ifdef __EMSCRIPTEN__
EM_JS(void, jsRestart, (const char* how), { simRestart(UTF8ToString(how)); });
void relaunch(const char* how) {
  world.save();
  jsRestart(how);                      // the page ends this one and starts the next
  for (;;) netSleep(1);
}
#else
void relaunch(const char* how) {
  world.save();
  char self[4096];
  uint32_t n = sizeof(self);
  _NSGetExecutablePath(self, &n);
  const std::string p = std::to_string(port);
  execl(self, self, "--data", data.c_str(), "--window", windowFile.c_str(), "--port", p.c_str(), how, (char*)nullptr);
  perror(self);
  _exit(1);
}
#endif

// --- The window's server: small requests, one reply, close -----------------
struct Conn { int fd; std::string in; double since; };
static std::list<Conn> conns;
static std::deque<int> forUnit;        // connections with a request for the unit
static std::string next;               // what to do once the reply is out: "off", "on", "restart"

int nextClient(bool take) {
  if (forUnit.empty()) return -1;
  const int c = forUnit.front();
  if (take) forUnit.pop_front();
  return c;
}

static void reply(int fd, const char* status, const char* type, const std::string& body) {
  std::string o = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
                  "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + body;
  for (size_t at = 0; at < o.size();) {
    const ssize_t n = send(fd, o.data() + at, o.size() - at, MSG_DONTWAIT);
    if (n > 0) { at += n; continue; }
    if ((errno != EAGAIN && errno != EWOULDBLOCK) || !netWritable(fd, 200)) break;
  }
}

static uint32_t frameHash() {
  if (off || !M5.Display.getBuffer()) return 1;
  const uint32_t* p = (const uint32_t*)M5.Display.getBuffer();
  uint32_t h = 2166136261u;
  for (int i = 0; i < 320 * 240 / 2; i++) h = (h ^ p[i]) * 16777619u;
  return h | 2;
}

static std::string stateJson() {
  const WorldState& s = world.s;
  char b[700];
  std::string j;
  snprintf(b, sizeof(b), "{\"fw\":\"%s\",\"on\":%d,\"up\":%.1f,\"frame\":%u,\"dldo\":%.1f,\"wifi\":%d,"
           "\"run\":%d,\"rpmSet\":%.0f,\"rpm\":%.0f,\"td\":%.1f,\"bus\":%.1f,\"dimmer\":%.1f,\"lux\":%.0f,\"hand\":%d,\"card\":%d,\"full\":%d,"
           "\"revb\":%d,\"so\":%d,\"p\":[",
           FW_VERSION, !off, upSeconds(), frameHash(), world.cd, WiFi.getMode(),
           s.run, s.rpmSet, s.rpm, s.td, s.bus, s.dimmer, s.lux, s.hand, s.cardIn, s.cardFull, s.revB, world.statusOut);
  j = b;
  for (int i = 0; i < 2; i++) {
    const PMagState& p = s.p[i];
    snprintf(b, sizeof(b), "%s{\"power\":%d,\"ign\":%d,\"tach\":%d,\"late\":%d,\"loss\":%d,\"stream\":%d,"
             "\"ram\":[%d,%d,%d,%d,%d,%d],\"flash\":[%d,%d,%d,%d,%d,%d]}", i ? "," : "", p.power, p.ign, p.tach, p.late, p.loss, p.stream,
             p.ram[0], p.ram[1], p.ram[2], p.ram[3], p.ram[4], p.ram[5], p.flash[0], p.flash[1], p.flash[2], p.flash[3], p.flash[4], p.flash[5]);
    j += b;
  }
  j += "],\"tones\":[";
  for (size_t i = 0; i < world.tones.size(); i++) {
    snprintf(b, sizeof(b), "%s[%u,%.0f,%u]", i ? "," : "", world.tones[i].n, world.tones[i].hz, world.tones[i].ms);
    j += b;
  }
  return j + "]}";
}

static std::string readFile(const std::string& f) {
  std::string s;
  if (FILE* h = fopen(f.c_str(), "rb")) {
    char b[8192];
    for (size_t n; (n = fread(b, 1, sizeof(b), h)) > 0;) s.append(b, n);
    fclose(h);
  }
  return s;
}

static void request(int fd, const std::string& in, size_t head) {
  const std::string line = in.substr(0, in.find("\r\n")), body = in.substr(head);
  std::string low = in.substr(0, head);
  for (char& c : low) c = (char)tolower((unsigned char)c);
  const std::string p = ":" + std::to_string(port) + "\r\n";
  // Only this Mac's own window may use it: no other page open in the browser.
  if (low.find("\r\nhost: 127.0.0.1" + p) == low.npos && low.find("\r\nhost: localhost" + p) == low.npos)
    return reply(fd, "403 Forbidden", "text/plain", "Wrong host");
  auto is = [&](const char* s) { return line.compare(0, strlen(s), s) == 0; };
  if (is("GET / ")) return reply(fd, "200 OK", "text/html; charset=utf-8", readFile(windowFile));
  if (is("GET /state ")) return reply(fd, "200 OK", "application/json", stateJson());
  if (is("GET /frame ")) return reply(fd, "200 OK", "application/octet-stream", off ? std::string(320 * 240 * 2, 0)
                                       : std::string((const char*)M5.Display.getBuffer(), 320 * 240 * 2));
  if (is("GET /usb ")) return reply(fd, "200 OK", "text/plain", world.usbOut);
  if (is("GET /wire ")) {
    std::string t;
    for (auto& w : world.wire) t += w + "\n";
    return reply(fd, "200 OK", "text/plain", t);
  }
  if (!is("POST ") || low.find("\r\nx-ign-mc-sim: 1\r\n") == low.npos) return reply(fd, "404 Not Found", "text/plain", "Not found");
  if (is("POST /touch ")) {             // "x y down" per line
    int x, y, d, n;
    for (const char* c = body.c_str(); sscanf(c, "%d %d %d%n", &x, &y, &d, &n) == 3; c += n)
      if (world.touches.size() < 200) world.touches.push_back({min(319, max(0, x)), min(279, max(0, y)), d != 0});
  } else if (is("POST /set ")) {        // "key=value" per line
    for (size_t a = 0; a < body.size();) {
      size_t e = body.find('\n', a);
      if (e == body.npos) e = body.size();
      const std::string kv = body.substr(a, e - a);
      const size_t q = kv.find('=');
      if (q == kv.npos || !world.set(kv.substr(0, q), kv.substr(q + 1))) return reply(fd, "400 Bad Request", "text/plain", "Can't set " + kv);
      a = e + 1;
    }
    world.save();
  } else if (is("POST /usb ")) {
    world.usbIn += body;
  } else if (is("POST /unit ")) {
    if (body != "off" && body != "on" && body != "restart") return reply(fd, "400 Bad Request", "text/plain", "What?");
    next = body;
  } else {
    return reply(fd, "404 Not Found", "text/plain", "Not found");
  }
  reply(fd, "204 No Content", "text/plain", "");
}

static void serve() {
  for (int c; (c = netAccept()) >= 0;) conns.push_back({c, "", World::now()});
  for (auto i = conns.begin(); i != conns.end();) {
    char b[8192];
    if (i->in.empty()) {               // whose is it? Looked at without taking it.
      const ssize_t n = recv(i->fd, b, 16, MSG_PEEK | MSG_DONTWAIT);
      const std::string l(b, max<ssize_t>(n, 0));
      if (l.find(" /api/") != l.npos || l.compare(0, 9, "GET /web ") == 0) {
        if (off || WiFi.getMode() == WIFI_OFF || forUnit.size() > 20) netClose(i->fd); else forUnit.push_back(i->fd);
        i = conns.erase(i);
        continue;
      }
    }
    const ssize_t n = recv(i->fd, b, sizeof(b), MSG_DONTWAIT);
    bool done = n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) || World::now() - i->since > 10 || i->in.size() > 100000;
    if (n > 0) i->in.append(b, n);
    const size_t h = i->in.find("\r\n\r\n");
    if (!done && h != std::string::npos) {
      size_t len = 0;
      const char* cl = strcasestr(i->in.c_str(), "\r\ncontent-length:");
      if (cl && cl < i->in.c_str() + h) len = strtoul(cl + 17, nullptr, 10);
      if (i->in.size() >= h + 4 + len) { request(i->fd, i->in, h + 4); done = true; }
    }
    if (done) { netClose(i->fd); i = conns.erase(i); } else ++i;
  }
}

void tick() {
  static bool inside = false;
  if (inside) return;
  inside = true;
  world.tick();
  serve();
  inside = false;
  if (quit) { world.save(); _exit(0); }
  if (next.size()) {
    const std::string n = next;
    next.clear();
    netSleep(0.02);                      // the reply leaves first
    relaunch(n == "off" ? "--off" : "--on");   // the restart button: like switching off and on
  }
}

// Sample firmware for the Setup page and the web upload: right header and version tag, no program.
static void sample(const char* prefix, uint8_t chip, const char* version) {
  const std::string f = data + "/sd/" + prefix + version + ".m5fw";
  if (access(f.c_str(), F_OK) == 0) return;
  FILE* h = fopen(f.c_str(), "wb");
  if (!h) return;
  std::string s(400000, 0);
  for (size_t i = 0; i < s.size(); i++) s[i] = (char)(i * 7);
  s[0] = (char)0xE9;
  s[12] = (char)chip;
  s[13] = 0;
  s.replace(5000, 33, std::string("IGN-MC-FW-VERSION:") + version);
  fwrite(s.data(), 1, s.size(), h);
  fclose(h);
}
}  // namespace Sim

int main(int argc, char** argv) {
  bool resume = false;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : "";
    if (a == "--data") { Sim::data = v; i++; }
    else if (a == "--window") { Sim::windowFile = v; i++; }
    else if (a == "--port") { Sim::port = atoi(v); i++; }
    else if (a == "--off") Sim::off = resume = true;
    else if (a == "--on") resume = true;
    else if (a == "--restart") Sim::restarted = resume = true;
  }
  signal(SIGPIPE, SIG_IGN);
  for (int s : {SIGINT, SIGTERM}) signal(s, [](int) { Sim::quit = 1; });
  srand48(getpid());
  Sim::boardDir = Sim::data + "/cores3";
  for (const std::string& d : {Sim::data, Sim::data + "/sd", Sim::boardDir}) mkdir(d.c_str(), 0755);
  if (!resume) {
    for (const char* v : {"2026-01-01-0000", "2030-01-01-0000"}) {
      Sim::sample("ign-mc-", 0, v);     // the Core2's: has to be refused
      Sim::sample("ign-mc-cores3-", 9, v);
    }
  }
  world.load(Sim::data, resume);

  if (!Sim::netListen(Sim::port)) return 1;

  if (Sim::off) for (;;) { Sim::tick(); Sim::netSleep(0.002); }
  setup();
  for (;;) { loop(); Sim::tick(); Sim::netSleep(0.0005); }
}
