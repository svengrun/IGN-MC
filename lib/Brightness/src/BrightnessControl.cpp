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
  if (pct >= 0) {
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
  } else {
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
  apply(_auto ? (_calc.lux() >= 0 ? _calc.target() : _pct) : _manual);
  return true;
}

bool BrightnessControl::set(int pct) {
  pct = constrain(pct, _lowest, MAX_PCT);
  if (pct == _manual) return false;
  _manual = pct;
  if (!_auto) apply(pct);
  return true;
}

bool BrightnessControl::setOffset(int points) {
  const int before = _calc.offset();
  _calc.setOffset(points);
  if (_calc.offset() == before) return false;
  if (_auto) apply(_calc.target());
  return true;
}

void BrightnessControl::save() {
  if (!_started) return;
  _prefs.putUChar("pct", (uint8_t)_manual);
  _prefs.putChar("off", (int8_t)_calc.offset());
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
