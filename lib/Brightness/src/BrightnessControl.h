// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Screen brightness with persistence in NVS. No UI code in here.
// Manual: a fixed percentage. Auto (only with a light sensor, CoreS3): the percentage
// follows the ambient light, with an offset and the hand hold (switchable, on by
// default); the logic is in BrightnessCalc (host-tested), this class adds the sensor,
// the backlight and NVS.
// NVS namespace "brightness": pct (manual), auto (0/1), off (offset), hold (0/1), min (lowest
// percent, set on the web page: Manual and Auto never go below it, so the screen stays readable).
// CoreS3: the percent is light on a log scale (BacklightMap: 1.3..1000 cd/m²), shown as a
// backlight step (DLDO1, written here, not through M5GFX) plus a content level that the UI
// applies to every colour (setContentHook). Going up a backlight step waits for the UI to
// redraw at the new, darker content level first (contentShown), so the screen never flashes
// bright. Core2: M5GFX's setBrightness.
// Lighting bus (rev B only, enableLightingBus()): the aircraft's panel dimmer sets the percent
// through a calibration curve (DimmerCurve) while it is above the off point; below it Manual or
// Auto as chosen (so a dead lighting bus never leaves a dark screen). While it is in control, or a
// calibration preview from the web page runs, Manual and Auto keep their values but don't apply.
// The slider shifts the curve while it is in control (offset -50..+50 points, like Auto's).
// NVS: lb (0/1), dim (curve: count, then mV (u16) + percent (u8) per point), lbo (offset).

#include <M5Unified.h>
#include <Preferences.h>
#include "BrightnessCalc.h"
#include "LightSensor.h"
#include "DimmerCurve.h"

class BrightnessControl {
public:
  static constexpr int MIN_PCT = BrightnessCalc::MIN_PCT;     // never allow a fully dark screen
  static constexpr int MAX_PCT = BrightnessCalc::MAX_PCT;
  static constexpr int MIN_OFFSET = BrightnessCalc::MIN_OFFSET, MAX_OFFSET = BrightnessCalc::MAX_OFFSET;
  // Lowest brightness (web Configuration card): MIN_PCT..LOWEST_MAX in steps of LOWEST_STEP.
  static constexpr int LOWEST_DEFAULT = 15, LOWEST_MAX = 50, LOWEST_STEP = 5;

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

  int  lowest() const { return _lowest; }   // Manual and Auto stay at or above this percent
  // Checks the range (false = refused), saves, applies; a manual value below it is raised to it.
  bool setLowest(int pct);

  int  offset() const { return _calc.offset(); }
  bool setOffset(int points);           // auto offset: clamps, applies; true if changed
  bool adjustOffset(int delta) { return setOffset(offset() + delta); }

  bool handHold() const { return _calc.holdEnabled(); }
  void setHandHold(bool on);            // saves
  bool held() const { return _auto && _calc.held(); }   // holding right now

  float lux() const { return _calc.lux(); }   // smoothed reading, < 0 before the first one
  // Proximity, only read in Auto with the hand hold on.
  struct ProxStats {
    bool any = false;                   // it was read at all
    int  last = -1, min = -1, max = -1; // counts, -1 = no usable reading
    int  overloaded = 0, garbled = 0;   // readings that weren't usable
  };
  // For the log, since the last take(): the light as read (not smoothed) and the percent shown.
  struct Stats {
    float    lux, luxMin, luxMax;       // latest, lowest, highest; < 0 = no usable reading
    int      pctMin, pctMax;
    uint32_t invalid;                   // readings left out
    bool     held;                      // the hand hold was on at some time
    ProxStats prox;
    LightSensor::Raw raw;               // the latest reading's counts and status
  };
  Stats take();                         // only with a sensor
  void save();                          // write the manual value and offset to flash

  // CoreS3 content level: hook(level) when it changes (set it and redraw); then contentShown().
  using ContentHook = void (*)(uint8_t level);
  void setContentHook(ContentHook hook) { _contentHook = hook; }
  void contentShown();
  float lightCd() const { return _cd; }   // the screen's light now (CoreS3), cd/m²

  // Lighting bus (rev B). enableLightingBus() before begin(); dimmer() with every reading.
  void enableLightingBus() { _lbAvail = true; }
  bool lightingBusAvailable() const { return _lbAvail; }
  bool lightingBusOn() const { return _lbOn; }
  bool setLightingBus(bool on, char* err, size_t errLen);   // on needs a calibration; saves
  // New calibration (2..10 points); saves; switches the lighting bus on if asked.
  bool setCurve(const DimmerCurve::Point* pts, int n, bool on, char* err, size_t errLen);
  const DimmerCurve& curve() const { return _curve; }
  void  dimmer(uint32_t nowMs, float volts, float raw);   // smoothed and raw
  float dimmerVolts() const { return _dimV; }
  bool  dimmerActive() const { return _dimActive; }   // the lighting bus sets the brightness now
  int   lbOffset() const { return _lbOffset; }
  bool  setLbOffset(int points);        // clamps, applies; true if changed (save() keeps it)
  bool  adjustLbOffset(int delta) { return setLbOffset(_lbOffset + delta); }
  bool  takeDimmerChange() { const bool c = _dimChanged; _dimChanged = false; return c; }   // for the log
  // Calibration preview (web page): pct (at least lowest()) until endPreview() or PREVIEW_MS
  // after the last call.
  static constexpr uint32_t PREVIEW_MS = 60000;
  bool preview(int pct);                // false without the lighting bus (rev A)
  void endPreview();
  bool previewing() const { return _preview >= 0; }
  bool controlled() const { return _preview >= 0 || _dimActive; }   // Manual / Auto don't apply now

private:
  void apply(int pct);
  int  baseTarget() const;              // Manual or Auto
  void reapply();                       // whatever is in control now
  void saveCurve();
  int  dimTarget(float volts) const;    // curve + offset
  static bool validLowest(int pct) {
    return pct >= MIN_PCT && pct <= LOWEST_MAX && pct % LOWEST_STEP == 0;
  }

  const char*    _ns;
  Preferences    _prefs;
  LightSensor*   _sensor = nullptr;
  BrightnessCalc _calc;
  int            _pct = MAX_PCT;        // shown now
  int            _manual = MAX_PCT;
  int            _lowest = LOWEST_DEFAULT;
  bool           _auto = false;
  bool           _started = false;
  uint32_t       _lastRead = 0;
  uint32_t       _lastProx = 0;
  // CoreS3 backlight
  bool           _direct = false;       // writing DLDO1 ourselves
  ContentHook    _contentHook = nullptr;
  uint8_t        _code = 0;             // DLDO1 code now
  uint8_t        _level = 255;          // content level now
  uint8_t        _waitCode = 0;         // brighter step waiting for contentShown(), 0 = none
  bool           _fromSensor = false;   // apply() called by an auto light reading
  uint32_t       _levelAt = 0;          // last content level change
  static constexpr float    LEVEL_HYST = 1.25f;     // auto: a new content level only for >25 % ...
  static constexpr uint32_t LEVEL_GAP_MS = 5000;    // ... more or less light, at most every 5 s
  float          _cd = 0;
  void writeCode(uint8_t code);
  // Lighting bus
  DimmerCurve    _curve;
  bool           _lbAvail = false;
  bool           _lbOn = false;
  bool           _dimActive = false;
  bool           _dimChanged = false;
  float          _dimV = 0;
  int            _dimPct = -1;          // last percent applied from the curve
  int            _lbOffset = 0;
  int            _preview = -1;
  uint32_t       _previewAt = 0;
  // take()
  float          _sLux = -1, _sLuxMin = -1, _sLuxMax = -1;
  int            _sPctMin = MAX_PCT, _sPctMax = 0;
  uint32_t       _sInvalid = 0;         // the sensor's count at the last take()
  bool           _sHeld = false;
  ProxStats      _sProx;
};
