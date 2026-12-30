// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// M5Unified for the simulator: the display is a picture in memory, touches come from the
// window, power chip / light sensor / accelerometer answer on register level (Hw.cpp).
#include <Arduino.h>
#include "lgfx/boards.hpp"
#include "lgfx/v1/LGFX_Sprite.hpp"
#include "lgfx/v1/lgfx_fonts.hpp"
#include "lgfx/v1/misc/enum.hpp"
using namespace lgfx::textdatum;
using lgfx::textdatum_t;

namespace m5 {
using board_t = lgfx::board_t;
enum class imu_t { imu_none, imu_bmi270 };
struct Power_Class { enum pmic_t { pmic_unknown, pmic_axp192, pmic_axp2101 }; };
}  // namespace m5

struct SimI2C {   // every device by address
  uint8_t readRegister8(uint8_t a, uint8_t reg, uint32_t = 0) { uint8_t v = 0; readRegister(a, reg, &v, 1); return v; }
  bool readRegister(uint8_t a, uint8_t reg, uint8_t* b, size_t n, uint32_t = 0);
  bool writeRegister8(uint8_t a, uint8_t reg, uint8_t v, uint32_t = 0);
  bool bitOn(uint8_t a, uint8_t reg, uint8_t m, uint32_t = 0) { return writeRegister8(a, reg, readRegister8(a, reg) | m); }
};
struct SimM5 {
  struct config_t { bool output_power = true; };
  struct Disp : lgfx::LGFX_Sprite { void setBrightness(uint8_t) {} } Display;
  struct TouchT {
    struct Detail { int x = 0, y = 0; bool pressed = false; bool wasPressed() const { return pressed; } };
    int getCount() const { return down ? 1 : 0; }
    const Detail& getDetail(int = 0) const { return d; }
    bool down = false;
    Detail d;
  } Touch;
  struct Btn { bool p = false; bool wasPressed() const { return p; } } BtnA, BtnB, BtnC;   // the Core2's: never pressed here
  struct SpeakerT { bool begin() { return true; } void setVolume(int) {} void tone(float hz, uint32_t ms); } Speaker;
  SimI2C In_I2C;
  struct ImuT { m5::imu_t getType() const; } Imu;
  struct Axp {   // both chips at 0x34
    uint8_t readRegister8(uint8_t r) { SimI2C i; return i.readRegister8(0x34, r); }
    bool readRegister(uint8_t r, uint8_t* b, size_t n) { SimI2C i; return i.readRegister(0x34, r, b, n); }
    bool writeRegister8(uint8_t r, uint8_t v) { SimI2C i; return i.writeRegister8(0x34, r, v); }
    bool bitOn(uint8_t r, uint8_t m) { SimI2C i; return i.bitOn(0x34, r, m); }
  };
  struct PowerT { Axp Axp192, Axp2101; m5::Power_Class::pmic_t getType() const; void setBatteryCharge(bool) {} } Power;
  config_t config() { return {}; }
  void begin(const config_t&);
  void update();
  m5::board_t getBoard() const;
};
extern SimM5 M5;
