// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Screen brightness with persistence in NVS. No UI code in here.
// Manual: a fixed percentage. Auto (only with a light sensor, CoreS3): the percentage
// follows the ambient light on a log scale (1 lux = 5 %, 16000 lux = 100 %), plus
// an offset of -50..+50 percentage points. The light is smoothed (3 s time constant)
// and the screen only changes by 2 points or more, so it doesn't flicker.
// NVS namespace "brightness": pct (manual), auto (0/1), off (offset).

#include <M5Unified.h>
#include <Preferences.h>
#include "LightSensor.h"

class BrightnessControl {
public:
  static constexpr int MIN_PCT = 5;     // never allow a fully dark screen
  static constexpr int MAX_PCT = 100;
  static constexpr int MIN_OFFSET = -50, MAX_OFFSET = 50;

  explicit BrightnessControl(const char* nvsNamespace = "brightness");

  // Optional, before begin(): with a sensor that answers, auto mode is offered.
  void setSensor(LightSensor* sensor) { _sensor = sensor; }
  void begin();                         // call after M5.begin(): loads + applies saved values
  void update();                        // call often from loop(); auto mode reads the sensor

  bool hasSensor() const { return _sensor && _sensor->present(); }
  bool autoMode() const { return _auto; }
  void setAuto(bool on);                // applies and saves; ignored without a sensor

  int  percent() const { return _pct; } // brightness now (manual or auto)
  bool set(int pct);                    // manual value: clamps, applies; true if changed
  bool adjust(int delta) { return set(_manual + delta); }

  int  offset() const { return _offset; }
  bool setOffset(int points);           // auto offset: clamps, applies; true if changed
  bool adjustOffset(int delta) { return setOffset(_offset + delta); }

  float lux() const { return _lux; }    // smoothed reading, < 0 before the first one
  void save();                          // write the manual value and offset to flash

private:
  void apply(int pct);
  int  autoPercent() const;

  const char*  _ns;
  Preferences  _prefs;
  LightSensor* _sensor = nullptr;
  int          _pct = MAX_PCT;          // shown now
  int          _manual = MAX_PCT;
  int          _offset = 0;
  bool         _auto = false;
  bool         _started = false;
  float        _logLux = 0;             // smoothed log10(lux)
  float        _lux = -1;
  uint32_t     _lastRead = 0;
};
