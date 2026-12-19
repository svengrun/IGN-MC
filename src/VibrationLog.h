// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Vibration (CoreS3 only): the accelerometer's FIFO is read every READ_MS; each full 1 s window is
// analysed, and logged every window while a tach turns, every IDLE_LOG_MS with the engine
// stopped (that line is the latest window, not an average; rpm 0, "1x -- 2x --"):
//   VB: 123.456 rpm 1800 rms 0.123 1x 0.045 2x 0.067 g   (g RMS; "1x --" below 300 rpm)
// " lost N" = N FIFO overflows (a busy loop(), samples dropped) since the last line;
// a window with a gap is dropped, so every logged window is 1 s without gaps.

#include <sdkconfig.h>
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#include <Arduino.h>
#include "Accelerometer.h"
#include "EngineRpm.h"
#include "SerialLogger.h"
#include "VibrationCalc.h"

class VibrationLog {
public:
  VibrationLog(SerialLogger& log, const EngineRpm& rpm) : _log(log), _rpm(rpm) {}

  void begin(const char* whyNot);      // whyNot: for the log if there is no sensor (nullptr = the driver's)
  void update();                       // every loop
  void printStatus(Print& out) const;  // USB line "vib": the latest window, also with the engine stopped
  // ,"vib":{n windows, rpm, rms, x1, x2, o = orders valid, lost = FIFO overflows since power-on}
  void appendJson(String& j) const;

private:
  static constexpr uint32_t READ_MS = 50;          // ~40 samples per read; the FIFO holds ~0.4 s
  static constexpr float    RPM_SPREAD = 40;       // orders only if the rpm stayed within this during the window
  static constexpr uint32_t IDLE_LOG_MS = 10000;   // engine stopped: one VB line every 10 s

  void windowDone(float rpmNow);
  void countedRate();

  SerialLogger&    _log;
  const EngineRpm& _rpm;
  Accelerometer    _accel;
  VibrationCalc    _calc;
  VibrationCalc::Result _last;         // latest window
  float    _lastRpm = 0;               // the rpm it was measured at
  uint32_t _windows = 0, _lost = 0;    // since power-on: windows, FIFO overflows
  uint32_t _lostSinceLine = 0;
  uint32_t _readAt = 0, _idleLineAt = 0;
  bool     _idleLogged = false;
  float    _rateUsed = 0;              // the counted sample rate, 0 = not counted yet
  // The rpm over the window itself: mean of the readings while it fills (every READ_MS)
  float    _rpmSum = 0, _rpmLow = 0, _rpmHigh = 0;
  int      _rpmN = 0;
  bool     _rpmSure = true;
};
#endif
