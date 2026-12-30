// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The simulated aircraft around the unit: engine, two P-Mags, tach lines, supply and dimmer
// voltage, light. It goes on while the unit is off or restarts (kept in data/world.bin).
#include <stdint.h>
#include <deque>
#include <string>
#include <vector>

struct PMagState {           // plain data: written to world.bin as it is
  int8_t  ram[6], flash[6];  // c n m d t l (c = steps, signed)
  uint8_t fw, prop;          // /u, /p
  uint8_t power, ign, tach, late, loss;   // powered; ignition switch on; tach wire connected; deaf after
                                          // power-on until a late "/*"; replies lost, percent
  uint8_t stream;
  double  since;             // powered since (world time)
};
struct WorldState {
  uint32_t magic;
  PMagState p[2];
  uint8_t run, cardIn, cardFull, revB, hand;
  float rpmSet, td, bus, dimmer, lux;
  float rpm;                 // now
  double crank;              // revolutions
};

class World {
public:
  static constexpr uint32_t MAGIC = 0x494D5304;
  WorldState s;
  struct Touch { int x, y; bool down; };
  std::deque<Touch> touches;            // from the window, one per M5.update()
  struct Tone { uint32_t n; float hz; uint32_t ms; };
  std::vector<Tone> tones;
  uint32_t toneN = 0;
  std::string usbIn, usbOut;            // the USB port: lines in, the last output
  float cd = -1;                        // screen light step, volts of DLDO1 (-1 = not set)
  bool txEnabled = false, statusOut = false;
  std::deque<uint8_t> rx[2];            // to the unit
  std::vector<std::string> wire;        // what the P-Mags received, for tests ("L /I1")

  void load(const std::string& dir, bool resume);
  void save() const;
  void tick();                          // everything up to now
  void fromUnit(int side, const uint8_t* d, size_t n);
  bool set(const std::string& key, const std::string& value);   // a control of the window
  void powerPMag(int side, bool on);
  float busNow() const;
  static double now();                  // seconds, monotonic, across restarts of the unit
private:
  struct Out { double at; std::string text; };
  std::string _dir, _line[2];
  std::deque<Out> _out[2];
  double _last = 0, _nextFrame[2] = {}, _lineFree[2] = {}, _offset[2] = {};
  int64_t _edge[2] = {};
  bool _edgeInit = false;
  void command(int side, const std::string& c);
  void reply(int side, const std::string& text, double delay);
  void frame(int side);
  bool firing(int side) const;
};
extern World world;
