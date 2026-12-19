// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "VibrationLog.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)

void VibrationLog::begin(const char* whyNot) {
  if (_accel.begin() &&
      _calc.begin(_accel.sampleHz(), min(VibrationCalc::MAX_SAMPLES, (int)lroundf(_accel.sampleHz()))))
    _log.console("Vibration: BMI270, %.0f samples/s", _accel.sampleHz());
  else
    _log.console("Vibration: off (%s)", whyNot ? whyNot : _accel.why());
}

void VibrationLog::update() {
  // Every READ_MS, not every loop: polling the FIFO length each pass cost ~650 ms/s.
  if (!_accel.present() || millis() - _readAt < READ_MS) return;
  _readAt = millis();
  bool sure;
  const float rpm = _rpm.crank(&sure);
  if (_rpmN == 0) { _rpmSum = 0; _rpmLow = _rpmHigh = rpm; _rpmSure = true; }
  _rpmSum += rpm;
  _rpmLow = fminf(_rpmLow, rpm);
  _rpmHigh = fmaxf(_rpmHigh, rpm);
  _rpmSure = _rpmSure && sure;
  _rpmN++;
  static float buf[3 * 64];
  int n;
  do {
    bool gap;
    n = _accel.read(buf, 64, &gap);
    if (gap) { _calc.clear(); _rpmN = 0; _lost++; _lostSinceLine++; }
    for (int i = 0; i < n; i++) {
      _calc.add(buf[3 * i], buf[3 * i + 1], buf[3 * i + 2]);
      if (_calc.full()) windowDone(rpm);
    }
  } while (n == 64);
}

void VibrationLog::windowDone(float rpmNow) {
  const float rpm = rpmNow <= 0 ? 0 : _rpmN ? _rpmSum / _rpmN : rpmNow;
  const bool steady = _rpmN && _rpmSure && _rpmHigh - _rpmLow <= RPM_SPREAD;
  _rpmN = 0;
  _last = _calc.compute(rpm);
  // Not in the first ~3 s (sample rate not counted yet), nor with the rpm in doubt or moving.
  if (_rateUsed == 0 || !steady) _last.orders = false;
  _lastRpm = rpm;
  _calc.clear();
  countedRate();
  _windows++;
  if (rpm <= 0) {   // stopped: every IDLE_LOG_MS (the first stopped window at once)
    if (_idleLogged && millis() - _idleLineAt < IDLE_LOG_MS) return;
    _idleLogged = true;
    _idleLineAt = millis();
  } else {
    _idleLogged = false;
  }
  char orders[40] = "1x -- 2x --";
  if (_last.orders) snprintf(orders, sizeof(orders), "1x %.3f 2x %.3f", _last.x1, _last.x2);
  char lost[20] = "";
  if (_lostSinceLine) snprintf(lost, sizeof(lost), " lost %lu", (unsigned long)_lostSinceLine);
  _log.record("VB", "rpm %d rms %.3f %s g%s", (int)rpm, _last.rms, orders, lost);
  _lostSinceLine = 0;
}

// The sample rate as counted: exact order frequencies, and windows of 1.00 s.
void VibrationLog::countedRate() {
  if (!_accel.rateMeasured() || fabsf(_accel.sampleHz() - _rateUsed) <= 0.2f) return;
  if (_rateUsed == 0) _log.console("Vibration: %.1f samples/s counted", _accel.sampleHz());
  _rateUsed = _accel.sampleHz();
  _calc.begin(_rateUsed, min(VibrationCalc::MAX_SAMPLES, (int)lroundf(_rateUsed)));
}

void VibrationLog::printStatus(Print& out) const {
  if (!_accel.present()) { out.println("VIB: no accelerometer"); return; }
  out.printf("VIB: %.0f Hz, windows %lu, lost %lu, rms %.4f 1x %.4f 2x %.4f g%s\n", _accel.sampleHz(),
             (unsigned long)_windows, (unsigned long)_lost, _last.rms, _last.x1, _last.x2,
             _last.orders ? "" : " (no orders)");
}

void VibrationLog::appendJson(String& j) const {
  if (!_accel.present()) return;
  char b[200];
  snprintf(b, sizeof(b), ",\"vib\":{\"n\":%lu,\"rpm\":%d,\"rms\":%.4f,\"x1\":%.4f,\"x2\":%.4f,"
           "\"o\":%d,\"lost\":%lu}", (unsigned long)_windows, (int)_lastRpm, _last.rms, _last.x1, _last.x2,
           _last.orders ? 1 : 0, (unsigned long)_lost);
  j += b;
}

#endif
