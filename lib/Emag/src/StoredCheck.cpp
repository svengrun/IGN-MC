// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "StoredCheck.h"
#include <Arduino.h>
#include <Preferences.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace {
constexpr const char* NS = "cfgrec";
constexpr const char* KEY[2] = {"L", "R"};
constexpr const char* SIDE[2] = {"Left", "Right"};

// " on 2026-11-25 15:58 UTC", or "" without a time.
void when(char* out, size_t n, uint32_t t) {
  out[0] = 0;
  if (!t) return;
  time_t tt = t;
  struct tm tm;
  gmtime_r(&tt, &tm);
  snprintf(out, n, " on %04d-%02d-%02d %02d:%02d UTC", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
           tm.tm_hour, tm.tm_min);
}

void describe(char* out, size_t n, int8_t shift, uint8_t adv, uint8_t rpm, uint8_t delay,
              uint8_t ppr, uint8_t led) {
  snprintf(out, n, "shift %d, max ADV %u, max RPM %u, delay %u, ppr %u, LED %u",
           shift, adv, rpm, delay, ppr, led);
}
}  // namespace

void StoredCheck::begin(ConfigPoller& poller, const char* fwVersion, LogFn log, void* ctx) {
  _poller = &poller;
  _fw = fwVersion;
  _log = log;
  _ctx = ctx;
  Preferences p;
  p.begin(NS, true);
  _count = p.getUShort("n", 0);
  for (int i = 0; i < 2; i++) {
    Side& s = _side[i];
    s.rec = {};
    s.haveRec = p.getBytesLength(KEY[i]) == sizeof(Record) &&
                p.getBytes(KEY[i], &s.rec, sizeof(Record)) == sizeof(Record) &&
                s.rec.version == REC_VERSION;
    if (!s.haveRec) s.rec = {};
    s.rec.fw[sizeof(s.rec.fw) - 1] = 0;
    s.result = s.haveRec ? Result::Waiting : Result::None;
  }
  p.end();
  poller.setFlashListener(onFlash, this);
}

void StoredCheck::onFlash(void* ctx, int side, const ConfigPoller::Settings& s, uint8_t led) {
  static_cast<StoredCheck*>(ctx)->flashed(side, s, led);
}

// /W confirmed (echoed) after every value was read back: keep what was stored.
void StoredCheck::flashed(int side, const ConfigPoller::Settings& v, uint8_t led) {
  Side& s = _side[side];
  s.rec = {};
  s.rec.version = REC_VERSION;
  s.rec.shift = v.shift;
  s.rec.maxAdv = v.maxAdv;
  s.rec.maxRpm = v.maxRpm;
  s.rec.delay = v.delay;
  s.rec.ppr = v.ppr;
  s.rec.led = led;
  s.rec.kind = 0;
  s.rec.writeNo = ++_count;
  s.rec.time = _nextTime;
  strncpy(s.rec.fw, _fw, sizeof(s.rec.fw) - 1);
  s.haveRec = true;
  s.result = Result::Written;
  s.diff[0] = 0;
  s.mask = 0;
  _changes++;
  Preferences p;
  p.begin(NS, false);
  p.putBytes(KEY[side], &s.rec, sizeof(Record));
  p.putUShort("n", _count);
  p.end();
  char d[96];
  describe(d, sizeof(d), v.shift, v.maxAdv, v.maxRpm, v.delay, v.ppr, led);
  char w[32];
  when(w, sizeof(w), s.rec.time);
  log("%s settings stored by write %u%s: %s", SIDE[side], _count, w, d);
}

void StoredCheck::update() {
  if (!_poller || !_poller->running()) return;
  const ConfigPoller::WriteState w = _poller->writeState();
  if (w == ConfigPoller::WriteState::Writing || w == ConfigPoller::WriteState::Verifying) return;
  for (int i = 0; i < 2; i++)
    if (_side[i].result == Result::Waiting && _poller->writable(i)) check(i);
}

// First complete read of this side since power-up: compare with the record.
void StoredCheck::check(int side) {
  Side& s = _side[side];
  ConfigPoller::Settings cur;
  if (!_poller->settings(side, cur)) return;
  const uint8_t led = _poller->raw(side, ConfigPoller::LED);
  const Record& r = s.rec;
  s.diff[0] = 0;
  s.mask = 0;
  s.read = {};
  s.read.shift = cur.shift;
  s.read.maxAdv = cur.maxAdv;
  s.read.maxRpm = cur.maxRpm;
  s.read.delay = cur.delay;
  s.read.ppr = cur.ppr;
  s.read.led = led;
  auto add = [&](bool differs, int field, const char* name) {
    if (!differs) return;
    s.mask |= 1 << field;
    if (s.diff[0]) strncat(s.diff, ", ", sizeof(s.diff) - strlen(s.diff) - 1);
    strncat(s.diff, name, sizeof(s.diff) - strlen(s.diff) - 1);
  };
  add(cur.shift != r.shift, ConfigPoller::SHIFT, "ADV shift");   // settings() gives steps (00 = FF)
  add(cur.maxAdv != r.maxAdv, ConfigPoller::MAX_ADV, "max ADV");
  add(cur.maxRpm != r.maxRpm, ConfigPoller::MAX_RPM, "max RPM");
  add(cur.delay != r.delay, ConfigPoller::DELAY, "start delay");
  add(cur.ppr != r.ppr, ConfigPoller::PPR, "ppr");
  add(led != r.led, ConfigPoller::LED, "LED mode");
  _changes++;
  s.result = s.diff[0] ? Result::Differs : Result::Same;
  char w[32];
  when(w, sizeof(w), r.time);
  const char* by = r.kind == 1 ? "values accepted" : "IGN-MC write";
  if (s.result == Result::Same) {
    log("%s settings as stored by %s %u%s (%s)", SIDE[side], by, r.writeNo, w, r.fw);
  } else {
    char now[96], then[96];
    describe(now, sizeof(now), cur.shift, cur.maxAdv, cur.maxRpm, cur.delay, cur.ppr, led);
    describe(then, sizeof(then), r.shift, r.maxAdv, r.maxRpm, r.delay, r.ppr, r.led);
    log("%s settings differ from %s %u%s: %s", SIDE[side], by, r.writeNo, w, s.diff);
    log("%s read now: %s", SIDE[side], now);
    log("%s %s:  %s", SIDE[side], r.kind == 1 ? "accepted" : "written", then);
  }
}

bool StoredCheck::accept(int side, uint32_t unixTime, const char** why) {
  const char* dummy;
  if (!why) why = &dummy;
  Side& s = _side[side];
  if (s.result != Result::Differs) { *why = "Nothing to accept"; return false; }
  if (!_poller || !_poller->running()) { *why = "Config page not shown on the device"; return false; }
  const ConfigPoller::WriteState ws = _poller->writeState();
  if (ws == ConfigPoller::WriteState::Writing || ws == ConfigPoller::WriteState::Verifying) {
    *why = "Write running"; return false;
  }
  ConfigPoller::Settings cur;
  if (!_poller->writable(side) || !_poller->settings(side, cur)) {
    *why = side ? "Right settings not read recently" : "Left settings not read recently";
    return false;
  }
  const uint16_t was = s.rec.writeNo;
  const uint8_t wasKind = s.rec.kind;
  s.rec = {};
  s.rec.version = REC_VERSION;
  s.rec.shift = cur.shift;
  s.rec.maxAdv = cur.maxAdv;
  s.rec.maxRpm = cur.maxRpm;
  s.rec.delay = cur.delay;
  s.rec.ppr = cur.ppr;
  s.rec.led = _poller->raw(side, ConfigPoller::LED);
  s.rec.kind = 1;
  s.rec.writeNo = ++_count;
  s.rec.time = unixTime;
  strncpy(s.rec.fw, _fw, sizeof(s.rec.fw) - 1);
  s.result = Result::Same;
  s.diff[0] = 0;
  s.mask = 0;
  _changes++;
  Preferences p;
  p.begin(NS, false);
  p.putBytes(KEY[side], &s.rec, sizeof(Record));
  p.putUShort("n", _count);
  p.end();
  char d[96], w[32];
  describe(d, sizeof(d), s.rec.shift, s.rec.maxAdv, s.rec.maxRpm, s.rec.delay, s.rec.ppr, s.rec.led);
  when(w, sizeof(w), unixTime);
  log("%s settings read now accepted as %u%s (replaces %s %u): %s", SIDE[side], _count, w,
      wasKind == 1 ? "accepted" : "write", was, d);
  return true;
}

bool StoredCheck::forget(int side, const char** why) {
  Side& s = _side[side];
  if (!s.haveRec) { if (why) *why = "Nothing to forget"; return false; }
  const uint16_t was = s.rec.writeNo;
  const uint8_t wasKind = s.rec.kind;
  s.rec = {};
  s.haveRec = false;
  s.result = Result::None;
  s.diff[0] = 0;
  s.mask = 0;
  _changes++;
  Preferences p;
  p.begin(NS, false);
  p.remove(KEY[side]);
  p.end();
  log("%s %s %u forgotten: not checked until the next write", SIDE[side],
      wasKind == 1 ? "accepted values" : "IGN-MC write", was);
  return true;
}

void StoredCheck::log(const char* fmt, ...) {
  if (!_log) return;
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  _log(_ctx, buf);
}
