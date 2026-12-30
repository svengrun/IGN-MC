// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DisplaySettings.h"
#include <Preferences.h>

namespace DisplaySettings {
namespace {
constexpr const char* NS = "display";
Values   cur;
uint32_t ver = 0;

bool valid(const Values& v) {
  return v.fitted >= 1 && v.fitted <= 3 && (uint8_t)v.volt <= (uint8_t)Volt::Never && (uint8_t)v.rpmSrc <= (uint8_t)RpmSrc::Hybrid &&
         (uint8_t)v.status <= (uint8_t)Status::AlarmOrSettings && v.voltRpm >= VOLT_RPM_MIN &&
         v.voltRpm <= VOLT_RPM_MAX && v.voltRpm % VOLT_RPM_STEP == 0 && v.cutRpm >= CUT_RPM_MIN &&
         v.cutRpm <= CUT_RPM_MAX && v.cutRpm % CUT_RPM_STEP == 0;
}
}  // namespace

void begin() {
  Preferences p;
  if (!p.begin(NS, true)) return;   // nothing stored yet: defaults
  Values v;
  v.coilAllRpm = p.getUChar("coil", 0) != 0;
  v.volt = (Volt)p.getUChar("vm", (uint8_t)Volt::Always);
  v.voltRpm = p.getUShort("vr", 2000);
  v.rpmSrc = (RpmSrc)p.getUChar("rs", (uint8_t)RpmSrc::Tach);
  v.status = (Status)p.getUChar("so", (uint8_t)Status::Alarm);
  v.cutRpm = p.getUShort("rc", 1400);
  v.fitted = p.getUChar("fit", 3);
  p.end();
  if (valid(v)) cur = v;
  ver++;
}

bool check(const Values& v) { return valid(v); }

const Values& get() { return cur; }
uint32_t version() { return ver; }

bool set(const Values& v) {
  if (!valid(v)) return false;
  Preferences p;
  if (p.begin(NS, false)) {
    p.putUChar("coil", v.coilAllRpm ? 1 : 0);
    p.putUChar("vm", (uint8_t)v.volt);
    p.putUShort("vr", v.voltRpm);
    p.putUChar("rs", (uint8_t)v.rpmSrc);
    p.putUChar("so", (uint8_t)v.status);
    p.putUShort("rc", v.cutRpm);
    p.putUChar("fit", v.fitted);
    p.end();
  }
  cur = v;
  ver++;
  return true;
}
}  // namespace DisplaySettings
