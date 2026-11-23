// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Screen brightness with persistence in NVS. No UI code in here.
// Manual: a fixed percentage. Auto (only with a light sensor, CoreS3): the percentage
// follows the ambient light, with an offset and the hand hold (switchable, on by
// default); the logic is in BrightnessCalc (host-tested), this class adds the sensor,
// the backlight and NVS.
// NVS namespace "brightness": pct (manual), auto (0/1), off (offset), hold (0/1).

#include <M5Unified.h>
#include <Preferences.h>
#include "BrightnessCalc.h"
#include "LightSensor.h"

class BrightnessControl {
public:
  static constexpr int MIN_PCT = BrightnessCalc::MIN_PCT;     // never allow a fully dark screen
  static constexpr int MAX_PCT = BrightnessCalc::MAX_PCT;
  static constexpr int MIN_OFFSET = BrightnessCalc::MIN_OFFSET, MAX_OFFSET = BrightnessCalc::MAX_OFFSET;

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

  int  offset() const { return _calc.offset(); }
  bool setOffset(int points);           // auto offset: clamps, applies; true if changed
  bool adjustOffset(int delta) { return setOffset(offset() + delta); }

  bool handHold() const { return _calc.holdEnabled(); }
  void setHandHold(bool on);            // saves
  bool held() const { return _auto && _calc.held(); }   // holding right now

  float lux() const { return _calc.lux(); }   // smoothed reading, < 0 before the first one
  void save();                          // write the manual value and offset to flash

private:
  void apply(int pct);

  const char*    _ns;
  Preferences    _prefs;
  LightSensor*   _sensor = nullptr;
  BrightnessCalc _calc;
  int            _pct = MAX_PCT;        // shown now
  int            _manual = MAX_PCT;
  bool           _auto = false;
  bool           _started = false;
  uint32_t       _lastRead = 0;
  uint32_t       _lastProx = 0;
};
