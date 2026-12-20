// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// One LTR-553 proximity reading from its two registers (0x8D, 0x8E). No Arduino or hardware
// code (host-tested: lib/Brightness/test).
// High byte: bits 2..0 = counts 10..8, bits 6..3 reserved (0), bit 7 = overloaded: the sensor
// couldn't measure (strong light), the counts mean nothing. A reserved bit set means the
// reading was garbled on the way (another project saw 0xFF there now and then): leave it out.

#include <stdint.h>

struct Proximity {
  enum class Kind : uint8_t { Ok, Overloaded, Garbled };
  Kind     kind = Kind::Garbled;
  uint16_t counts = 0;               // 0..2047, more = closer; only with Ok

  static Proximity decode(uint8_t low, uint8_t high) {
    Proximity p;
    if (high & 0x78) return p;
    if (high & 0x80) { p.kind = Kind::Overloaded; return p; }
    p.kind = Kind::Ok;
    p.counts = (uint16_t)(low | (high & 0x07) << 8);
    return p;
  }
};
