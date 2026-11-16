// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Engine turning = either tach above the limit. Pages that talk to the
// ignitions' settings or flash firmware (Config, Setup) are unavailable then.
#include "TachInput.h"

class EngineLock {
public:
  EngineLock(TachInput& left, TachInput& right, float rpm)
      : _left(left), _right(right), _rpm(rpm) {}

  bool  locked() const { return _left.rpm() > _rpm || _right.rpm() > _rpm; }
  float rpm() const { return _rpm; }

private:
  TachInput& _left;
  TachInput& _right;
  float      _rpm;
};
