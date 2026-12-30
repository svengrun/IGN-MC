// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "World.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include "Sim.h"
#include "driver/mcpwm_cap.h"

World world;

namespace {
const char KEYS[] = "cnmdtl";
constexpr double BYTE_S = 10.0 / 9600;       // one byte on the wire
constexpr double REPLY_S = 0.07;             // live capture: 60..90 ms after the command
constexpr double FRAME_S = 1.0;              // real P-Mags stream about once a second
constexpr double LATE_S = 12;                // "late" P-Mag: deaf this long after power-on (seen in an aircraft)
constexpr float  SLEW = 700;                 // rpm per second
constexpr float  MAG_DROP = 75;              // rpm lost with one ignition off
constexpr float  OFF_DEG = 16;               // the switched-off side's tach pulse moves this far
SimCap caps[2];
int    capN = 0;
double rnd() { return drand48() * 2 - 1; }
}  // namespace

int mcpwm_new_capture_channel(mcpwm_cap_timer_handle_t, const mcpwm_capture_channel_config_t* c, mcpwm_cap_channel_handle_t* out) {
  if (capN == 2) return -1;
  caps[capN] = {c->gpio_num, {}, nullptr};   // left first, then right
  *out = &caps[capN++];
  return 0;
}

double World::now() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

void World::load(const std::string& dir, bool resume) {
  _dir = dir;
  bool ok = false;
  if (FILE* f = fopen((dir + "/world.bin").c_str(), "rb")) {
    ok = fread(&s, sizeof(s), 1, f) == 1 && s.magic == MAGIC;
    fclose(f);
  }
  if (!ok) {
    s = {};
    s.magic = MAGIC;
    for (PMagState& p : s.p) {
      const int8_t v[6] = {0, 20, 11, 0, 2, 3};
      memcpy(p.flash, v, sizeof(v));
      p.fw = 41;
      p.prop = 64;
      p.ign = p.tach = 1;
    }
    s.cardIn = s.revB = 1;
    s.rpmSet = 1200;
    s.bus = 13.8f;
    s.lux = 300;
  }
  if (!resume) {                    // the program was started: engine stopped, P-Mags just powered up
    s.run = 0;
    s.rpm = 0;
    for (int i = 0; i < 2; i++) powerPMag(i, true);
  }
  _last = now();
}

void World::save() const {
  const std::string tmp = _dir + "/world.tmp";
  if (FILE* f = fopen(tmp.c_str(), "wb")) {
    const bool ok = fwrite(&s, sizeof(s), 1, f) == 1;
    if (fclose(f) == 0 && ok) rename(tmp.c_str(), (_dir + "/world.bin").c_str());
  }
}

void World::powerPMag(int side, bool on) {
  PMagState& p = s.p[side];
  p.power = on;
  p.stream = 0;
  p.since = now();
  _out[side].clear();
  _line[side].clear();
  if (on) {                         // it runs on what /W stored
    memcpy(p.ram, p.flash, sizeof(p.ram));
    reply(side, "EMAG System - 4cyl\rFW:41.A\rSeries:114\r", 0.3);
  }
}

float World::busNow() const { return s.run && s.rpm < 400 && s.bus > 3 ? s.bus - 2.5f : s.bus; }   // starter
bool World::firing(int i) const { return s.p[i].power && s.p[i].ign; }

void World::reply(int side, const std::string& text, double delay) {
  if (s.p[side].loss && drand48() * 100 < s.p[side].loss) return;
  const double at = std::max(now() + delay, _lineFree[side]);
  _lineFree[side] = at + text.size() * BYTE_S;
  _out[side].push_back({at, text});
}

void World::fromUnit(int side, const uint8_t* d, size_t n) {
  if (!txEnabled) return;           // RS-232 drivers off
  for (size_t i = 0; i < n; i++) {
    if (d[i] == '\r') {
      if (_line[side].size()) {
        wire.push_back(std::string(side ? "R " : "L ") + _line[side]);
        if (wire.size() > 400) wire.erase(wire.begin(), wire.begin() + 200);
        if (s.p[side].power) command(side, _line[side]);
      }
      _line[side].clear();
    } else if (d[i] != '\n' && _line[side].size() < 40) {
      _line[side] += (char)d[i];
    }
  }
}

void World::command(int side, const std::string& c) {
  PMagState& p = s.p[side];
  if (c.size() < 2 || c[0] != '/') return;
  if (p.late) {                     // ignores everything, then answers from the next "/*" on
    if (now() - p.since < LATE_S || c != "/*") return;
    p.late = 0;
  }
  const char k = c[1];
  char b[12] = "";
  if (c == "/*") return reply(side, "/\r", REPLY_S);
  if (k == 'I') {
    p.stream = c.size() > 2 && c[2] == '1';
    _nextFrame[side] = now() + 0.2 + drand48() * 0.8;   // its own clock
  } else if (k == 'W') {
    memcpy(p.flash, p.ram, sizeof(p.flash));
  } else if (const char* at = strchr("CNMDTL", k); at && c.size() > 2) {
    p.ram[at - "CNMDTL" == 0 ? 0 : strchr(KEYS, k + 32) - KEYS] = (int8_t)atoi(c.c_str() + 2);
  } else if (const char* q = strchr(KEYS, k)) {
    const int v = p.ram[q - KEYS];
    snprintf(b, sizeof(b), "%c%02X\r", k, k == 'c' && v < 0 ? 0xFF + v : v);   // one's complement
  } else if (k == 'u') {
    snprintf(b, sizeof(b), "u%02X\r", p.fw);
  } else if (k == 'p') {
    snprintf(b, sizeof(b), "p%02X00\r", (uint8_t)lround(s.crank * 256 + p.prop));
  }
  reply(side, std::string(b) + c + "\r", REPLY_S);      // the echo follows the reply
}

void World::frame(int i) {
  const PMagState& p = s.p[i];
  const float rpm = s.rpm;
  int adv = 0;
  if (rpm > 0) adv = rpm < 400 ? 0 : (int)lround(std::min<double>(p.ram[1], 11 + std::max(0.0f, rpm - 700) * (p.ram[1] - 11) / 1300));
  // Supply: the bus, or its own generator once that gives more.
  const double gen = rpm < 600 ? 0 : 12.6 + rpm / 1000;
  const double v = std::max<double>(busNow(), gen);
  const int coil = rpm > 0 ? (int)lround(19 + rpm / 350 + rnd()) : 0;
  char b[40];
  snprintf(b, sizeof(b), "=%04X%02X%02X%02X%02X%02X%02X%02X\r", (unsigned)lround(rpm), adv, rpm > 0 ? 0x05 : 0x1F,
           p.ign ? 0 : 1, (int)lround((v - 0.5) * 10) & 0xFF, 25, coil, rpm > 0 ? coil + 1 : 0);
  reply(i, b, 0);
}

void World::tick() {
  const double t = now();
  const double dt = std::min(t - _last, 5.0);
  if (dt <= 0) return;

  // Engine: both ignitions off (or without power) stops it.
  const int on = firing(0) + firing(1);
  if (!on) s.run = 0;
  const float target = !s.run ? 0 : std::max(0.0f, s.rpmSet - (on == 1 ? MAG_DROP : 0));
  const float before = s.rpm;
  s.rpm += std::max(-SLEW * (float)dt, std::min(SLEW * (float)dt, target - s.rpm));
  if (s.rpm < 40 && !s.run) s.rpm = 0;
  const double rev0 = s.crank, rev1 = s.crank + (before + s.rpm) / 2 / 60 * dt;

  // Tach pulses: the right one s.td degrees later (+ = LEFT leads, as on the screen).
  for (int i = 0; i < 2; i++) {
    const int ppr = s.p[i].ram[4] == 1 ? 1 : 2;
    const double want = (i ? s.td : 0) - (firing(i) || !on ? 0 : OFF_DEG);
    _offset[i] = want;
    const double k0 = (rev0 - want / 360) * ppr, k1 = (rev1 - want / 360) * ppr;
    if (!_edgeInit) _edge[i] = (int64_t)floor(k0);
    if (_edge[i] > k1 + 1) _edge[i] = (int64_t)floor(k1);        // offset moved back
    if (_edge[i] < k0 - 1) _edge[i] = (int64_t)floor(k0);        // or ahead
    while (_edge[i] + 1 <= k1 && s.rpm > 0) {
      _edge[i]++;
      const double f = k1 > k0 ? std::max(0.0, (_edge[i] - k0) / (k1 - k0)) : 1;
      const mcpwm_capture_event_data_t e = {(uint32_t)(uint64_t)((_last + f * dt) * 80e6)};
      if (s.p[i].tach && s.p[i].power && i < capN && caps[i].cb.on_cap) caps[i].cb.on_cap(&caps[i], &e, caps[i].ctx);
    }
  }
  _edgeInit = true;
  s.crank = rev1 > 1e6 ? rev1 - 1e6 : rev1;
  if (rev1 > 1e6) _edgeInit = false;
  _last = t;

  for (int i = 0; i < 2; i++) {
    PMagState& p = s.p[i];
    if (p.power && p.stream && t >= _nextFrame[i]) {
      frame(i);
      _nextFrame[i] = std::max(t, _nextFrame[i] + FRAME_S);
    }
    while (_out[i].size() && t >= _out[i].front().at) {          // byte by byte at 9600 baud
      Out& o = _out[i].front();
      const size_t n = std::min(o.text.size(), (size_t)((t - o.at) / BYTE_S));
      rx[i].insert(rx[i].end(), o.text.begin(), o.text.begin() + n);
      o.text.erase(0, n);
      o.at += n * BYTE_S;
      if (o.text.size()) break;
      _out[i].pop_front();
    }
    while (rx[i].size() > 2048) rx[i].pop_front();               // the unit's receive buffer
  }
}

bool World::set(const std::string& k, const std::string& v) {
  char* end;
  const double d = strtod(v.c_str(), &end);
  if (end == v.c_str() || *end || !isfinite(d)) return false;
  auto num = [&](auto& to, double lo, double hi) {
    if (d < lo || d > hi) return false;
    to = (std::decay_t<decltype(to)>)d;
    return true;
  };
  if (k == "run") {
    if (d && !(firing(0) || firing(1))) return false;
    return num(s.run, 0, 1);
  }
  if (k == "rpm") return num(s.rpmSet, 500, 2800);
  if (k == "td") return num(s.td, -30, 30);
  if (k == "bus") return num(s.bus, 0, 16);
  if (k == "dimmer") return num(s.dimmer, 0, 16);
  if (k == "lux") return num(s.lux, 0, 100000);
  if (k == "hand") return num(s.hand, 0, 1);
  if (k == "card") return num(s.cardIn, 0, 1);
  if (k == "full") return num(s.cardFull, 0, 1);
  if (k == "revb") return num(s.revB, 0, 1);                     // read at the next start of the unit
  if (k.size() < 3 || (k[0] != 'L' && k[0] != 'R') || k[1] != '.') return false;
  const int side = k[0] == 'R';
  PMagState& p = s.p[side];
  const std::string f = k.substr(2);
  if (f == "power") {
    if (d != 0 && d != 1) return false;
    if (p.power != (d != 0)) powerPMag(side, d != 0);
    return true;
  }
  if (f == "ign") return num(p.ign, 0, 1);
  if (f == "tach") return num(p.tach, 0, 1);
  if (f == "late") return num(p.late, 0, 1);
  if (f == "loss") return num(p.loss, 0, 100);
  // A setting as if stored by someone else (another display): RAM and permanent.
  static const int LO[6] = {-9, 14, 0, 0, 1, 0}, HI[6] = {9, 35, 16, 8, 2, 3};
  const char* at = f.size() == 1 ? strchr(KEYS, f[0]) : nullptr;
  if (!at) return false;
  const int i = (int)(at - KEYS);
  return num(p.ram[i], LO[i], HI[i]) && num(p.flash[i], LO[i], HI[i]);
}
