// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EngineRpm.h"
#include <math.h>

void EngineRpm::update(const In& left, const In& right, const DisplaySettings::Values& v, uint32_t nowMs) {
  _in[0] = left;
  _in[1] = right;
  float top = 0;
  for (int i = 0; i < 2; i++) {
    _live[i] = _in[i].frameMs != 0 && nowMs - _in[i].frameMs < LIVE_MS;
    if (_live[i]) top = fmaxf(top, _in[i].stream);
  }
  if (v.rpmSrc != DisplaySettings::RpmSrc::Hybrid) {
    _tach = _above = v.rpmSrc == DisplaySettings::RpmSrc::Tach;
  } else if (!_live[0] && !_live[1]) {
    _tach = true;
    _above = false;          // once the stream is back: the tach only from cutRpm
  } else {
    _above = top >= (_above ? v.cutRpm - DisplaySettings::CUT_BAND : v.cutRpm);
    _tach = _above;
  }
}

float EngineRpm::rpm(int side) const {
  return _tach ? _in[side].tach : _live[side] ? _in[side].stream : 0.0f;
}

float EngineRpm::crank(bool* sure) const {
  *sure = true;
  float stream = 0;
  int n = 0;
  for (int i = 0; i < 2; i++)
    if (_live[i] && _in[i].stream > 0) { stream += _in[i].stream; n++; }
  if (n) stream /= n;
  const float hi = fmaxf(_in[0].tach, _in[1].tach), lo = fminf(_in[0].tach, _in[1].tach);
  if (n && (!_tach || hi <= 0)) return stream;
  if (lo <= 0) return hi;
  if (hi - lo <= TACHS_AGREE * hi) return (hi + lo) / 2;
  if (n) return stream;
  *sure = false;
  return hi;
}
