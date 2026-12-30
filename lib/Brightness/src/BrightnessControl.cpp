// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BrightnessControl.h"
#include "BacklightMap.h"

namespace {
constexpr uint32_t READ_MS = 500;   // the sensor's light repeat rate
constexpr uint32_t PROX_MS = 50;    // the sensor's proximity repeat rate
constexpr uint32_t FIRST_READ_MS = 250;   // at begin(): wait this long for the first light reading
}  // namespace

BrightnessControl::BrightnessControl(const char* nvsNamespace) : _ns(nvsNamespace) {}

void BrightnessControl::begin() {
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  // CoreS3 and CoreS3 SE: same AXP2101 DLDO1 backlight (M5GFX uses one light class for both).
  _direct = M5.getBoard() == m5::board_t::board_M5StackCoreS3
         || M5.getBoard() == m5::board_t::board_M5StackCoreS3SE;
#endif
  _started = _prefs.begin(_ns, false);
  const int low = _started ? (int)_prefs.getUChar("min", LOWEST_DEFAULT) : LOWEST_DEFAULT;
  _lowest = validLowest(low) ? low : LOWEST_DEFAULT;
  int saved = _started ? (int)_prefs.getUChar("pct", MAX_PCT) : MAX_PCT;
  _manual = constrain(saved, _lowest, MAX_PCT);
  _calc.setOffset(_started ? (int)_prefs.getChar("off", 0) : 0);
  _calc.setHoldEnabled(!_started || _prefs.getUChar("hold", 1));
  if (_lbAvail && _started) {
    _lbOn = _prefs.getUChar("lb", 0);
    _lbOffset = constrain((int)_prefs.getChar("lbo", 0), MIN_OFFSET, MAX_OFFSET);
    uint8_t b[1 + 3 * DimmerCurve::MAX_POINTS];
    const size_t len = _prefs.getBytesLength("dim");
    if (len >= 1 && len <= sizeof(b) && _prefs.getBytes("dim", b, len) == len && len == 1u + 3u * b[0]) {
      DimmerCurve::Point p[DimmerCurve::MAX_POINTS];
      const int n = b[0] <= DimmerCurve::MAX_POINTS ? b[0] : 0;
      for (int i = 0; i < n; i++) p[i] = {(b[1 + 3 * i] | b[2 + 3 * i] << 8) / 1000.0f, b[3 + 3 * i]};
      char err[96];
      _curve.set(p, n, err, sizeof(err));
    }
    if (!_curve.valid()) _lbOn = false;
  }
  if (_sensor) _sensor->begin();
  _auto = hasSensor() && _started && _prefs.getUChar("auto", 0);
  // Auto: start from the sensor's first real reading. Right after begin() its data registers
  // still hold 0 (first integration takes ~110 ms), which would start the screen at 5 % and
  // let the smoothing climb from there. Without a reading in time, the manual level until
  // update() takes one (the first reading is taken as it is, not smoothed). A reading that is
  // left out still tells dark from very bright: never the manual level in a dark cockpit.
  int start = _manual;
  if (_auto) {
    for (const uint32_t t0 = millis(); millis() - t0 < FIRST_READ_MS; delay(10)) {
      float lux;
      if (_sensor->newLight()) {
        const uint32_t before = _sensor->invalidCount();
        if (_sensor->read(&lux)) { _calc.light(millis(), lux, _pct); start = _calc.target(); }
        else if (_sensor->invalidCount() != before)   // not an I2C error
          start = BrightnessCalc::percentFor(LightGain::guess(_sensor->raw().ch0, _sensor->raw().ch1), _calc.offset());
        break;
      }
    }
    _lastRead = millis();
  }
  apply(start);
}

void BrightnessControl::update() {
  if (_preview >= 0 && millis() - _previewAt >= PREVIEW_MS) endPreview();
  if (!hasSensor()) return;
  const uint32_t now = millis();
  if (_pct < _sPctMin) _sPctMin = _pct;
  if (_pct > _sPctMax) _sPctMax = _pct;
  if (held()) _sHeld = true;
  if (_auto && _calc.holdEnabled() && now - _lastProx >= PROX_MS) {
    _lastProx = now;
    Proximity p;
    if (_sensor->readProximity(&p)) {
      _sProx.any = true;
      if (p.kind == Proximity::Kind::Ok) {
        _calc.proximity(now, p.counts);
        _sProx.last = p.counts;
        if (_sProx.min < 0 || p.counts < _sProx.min) _sProx.min = p.counts;
        if (p.counts > _sProx.max) _sProx.max = p.counts;
      } else if (p.kind == Proximity::Kind::Overloaded) {
        _calc.proximityOverloaded(now);
        _sProx.overloaded++;
      } else {
        _sProx.garbled++;                // left out, the next one comes in 50 ms
      }
    }
  }
  if (now - _lastRead < READ_MS) return;
  _lastRead = now;
  float lux;
  if (!_sensor->read(&lux)) return;
  _sLux = lux;
  if (_sLuxMin < 0 || lux < _sLuxMin) _sLuxMin = lux;
  if (lux > _sLuxMax) _sLuxMax = lux;
  if (!_auto) return;                    // manual: read for the log only
  const int pct = _calc.light(now, lux, _pct);
  if (pct >= 0 && !controlled()) {
    _fromSensor = true;
    apply(pct);
    _fromSensor = false;
  }
}

BrightnessControl::Stats BrightnessControl::take() {
  Stats s = {_sLux, _sLuxMin, _sLuxMax, _sPctMin, _sPctMax,
             _sensor->invalidCount() - _sInvalid, _sHeld, _sProx, _sensor->raw()};
  _sLux = _sLuxMin = _sLuxMax = -1;
  _sPctMin = _sPctMax = _pct;
  _sInvalid = _sensor->invalidCount();
  _sHeld = false;
  _sProx = ProxStats();
  return s;
}

void BrightnessControl::setAuto(bool on) {
  if (on && !hasSensor()) return;
  if (on == _auto) return;
  _auto = on;
  if (_started) _prefs.putUChar("auto", on ? 1 : 0);
  if (on) {
    _calc.restart();                     // start smoothing from the next reading
    _lastRead = millis() - READ_MS;
    update();
  } else if (!controlled()) {
    apply(_manual);
  }
}

void BrightnessControl::setHandHold(bool on) {
  if (on == _calc.holdEnabled()) return;
  _calc.setHoldEnabled(on);
  if (_started) _prefs.putUChar("hold", on ? 1 : 0);
}

bool BrightnessControl::setLowest(int pct) {
  if (!validLowest(pct)) return false;
  _lowest = pct;
  if (_started) _prefs.putUChar("min", (uint8_t)pct);
  if (_manual < pct) { _manual = pct; save(); }
  reapply();
  return true;
}

bool BrightnessControl::set(int pct) {
  pct = constrain(pct, _lowest, MAX_PCT);
  if (pct == _manual) return false;
  _manual = pct;
  if (!_auto && !controlled()) apply(pct);
  return true;
}

bool BrightnessControl::setOffset(int points) {
  const int before = _calc.offset();
  _calc.setOffset(points);
  if (_calc.offset() == before) return false;
  if (_auto && !controlled()) apply(_calc.target());
  return true;
}

int BrightnessControl::baseTarget() const {
  if (!_auto) return _manual;
  return _calc.lux() >= 0 ? _calc.target() : _pct;
}

void BrightnessControl::reapply() {
  if (_preview >= 0) apply(_preview);
  else if (_dimActive) { _dimPct = dimTarget(_curve.shownVolts()); apply(_dimPct); }
  else apply(baseTarget());
}

void BrightnessControl::dimmer(uint32_t now, float volts, float raw) {
  _dimV = volts;
  if (!_lbAvail) return;
  const bool act = _lbOn && _curve.follow(now, volts, raw);
  if (act != _dimActive) {
    _dimActive = act;
    _dimChanged = true;
    if (_preview < 0) reapply();   // takes over, or back to Manual / Auto
    return;
  }
  if (!act || _preview >= 0) return;
  // Small steps of noise left out (on the CoreS3 a new content level redraws the page).
  const int pct = dimTarget(_curve.shownVolts());
  if (pct != _dimPct && (abs(pct - _dimPct) >= 2 || pct == dimTarget(0) || pct == dimTarget(DimmerCurve::MAX_VOLTS))) {
    _dimPct = pct;
    apply(pct);
  }
}

int BrightnessControl::dimTarget(float volts) const {
  return constrain(_curve.percentAt(volts) + _lbOffset, MIN_PCT, MAX_PCT);
}

bool BrightnessControl::setLbOffset(int points) {
  points = constrain(points, MIN_OFFSET, MAX_OFFSET);
  if (points == _lbOffset) return false;
  _lbOffset = points;
  if (_dimActive && _preview < 0) { _dimPct = dimTarget(_curve.shownVolts()); apply(_dimPct); }
  return true;
}

bool BrightnessControl::setLightingBus(bool on, char* err, size_t errLen) {
  if (!_lbAvail) { snprintf(err, errLen, "No lighting bus input on this adapter board"); return false; }
  if (on && !_curve.valid()) { snprintf(err, errLen, "Calibrate the lighting bus first"); return false; }
  if (on != _lbOn) {
    _lbOn = on;
    if (_started) _prefs.putUChar("lb", on ? 1 : 0);
    _curve.restart();
    if (!on && _dimActive) { _dimActive = false; _dimChanged = true; if (_preview < 0) reapply(); }
  }
  return true;
}

bool BrightnessControl::setCurve(const DimmerCurve::Point* pts, int n, bool on, char* err, size_t errLen) {
  if (!_lbAvail) { snprintf(err, errLen, "No lighting bus input on this adapter board"); return false; }
  for (int i = 0; i < n; i++)
    if (pts[i].pct < _lowest) {
      snprintf(err, errLen, "Brightness %d %% is below the lowest brightness (%d %%)", pts[i].pct, _lowest);
      return false;
    }
  if (!_curve.set(pts, n, err, errLen)) return false;
  saveCurve();
  const bool was = _dimActive;
  _dimActive = false;          // follow() starts over with the new off point
  if (on != _lbOn) { _lbOn = on; if (_started) _prefs.putUChar("lb", on ? 1 : 0); }
  if (was) { _dimChanged = true; if (_preview < 0) reapply(); }
  return true;
}

void BrightnessControl::saveCurve() {
  if (!_started) return;
  uint8_t b[1 + 3 * DimmerCurve::MAX_POINTS];
  const int n = _curve.count();
  b[0] = (uint8_t)n;
  for (int i = 0; i < n; i++) {
    const uint16_t mv = (uint16_t)(_curve.point(i).volts * 1000.0f + 0.5f);
    b[1 + 3 * i] = mv & 0xFF;
    b[2 + 3 * i] = mv >> 8;
    b[3 + 3 * i] = (uint8_t)_curve.point(i).pct;
  }
  _prefs.putBytes("dim", b, 1 + 3 * n);
}

bool BrightnessControl::preview(int pct) {
  if (!_lbAvail) return false;
  pct = constrain(pct, _lowest, MAX_PCT);
  _previewAt = millis();
  if (pct == _preview) return true;
  _preview = pct;
  apply(pct);
  return true;
}

void BrightnessControl::endPreview() {
  if (_preview < 0) return;
  _preview = -1;
  _dimPct = -1;
  reapply();
}

void BrightnessControl::save() {
  if (!_started) return;
  _prefs.putUChar("pct", (uint8_t)_manual);
  _prefs.putChar("off", (int8_t)_calc.offset());
  if (_lbAvail) _prefs.putChar("lbo", (int8_t)_lbOffset);
}

void BrightnessControl::apply(int pct) {
  if (pct < _lowest) pct = _lowest;
  if (!_direct) {
    _pct = pct;
    M5.Display.setBrightness((uint8_t)(_pct * 255 / 100));
    return;
  }
  const BacklightMap::Plan p = BacklightMap::plan(BacklightMap::targetCd(pct));
  // Auto: a content level change redraws the page, so only for a clear change in light and not
  // too often (a hand lamp, clouds). Settings and the slider apply at once.
  if (_fromSensor && p.level != _level && _cd > 0) {
    const float ratio = p.cd > _cd ? p.cd / _cd : _cd / p.cd;
    if (ratio < LEVEL_HYST || millis() - _levelAt < LEVEL_GAP_MS) return;
  }
  _pct = pct;   // only now: a skipped change keeps the shown percent (the next reading retries)
  _cd = p.cd;
  const bool newLevel = p.level != _level;
  if (newLevel) _levelAt = millis();
  if (newLevel) {
    _level = p.level;
    if (_contentHook) _contentHook(_level);
  }
  // A brighter step only once the content is redrawn at its new (darker) level; a darker
  // step at once (the redraw then brightens the content: briefly too dark, never too bright).
  // Still waiting for that redraw (loop() skips it while the install prompt is up): a brighter
  // step keeps waiting even if this reading gives the same level again.
  if (p.code > _code && (newLevel || _waitCode) && _code && _contentHook) _waitCode = p.code;
  else { _waitCode = 0; writeCode(p.code); }
}

void BrightnessControl::contentShown() {
  if (_waitCode) { writeCode(_waitCode); _waitCode = 0; }
}

// AXP2101 DLDO1: reg 0x99 = (V - 0.5 V) / 0.1 V, reg 0x90 bit 7 = on (what M5GFX writes too).
void BrightnessControl::writeCode(uint8_t code) {
  if (code == _code) return;
  M5.In_I2C.bitOn(0x34, 0x90, 0x80, 400000);
  M5.In_I2C.writeRegister8(0x34, 0x99, code, 400000);
  _code = code;
}
