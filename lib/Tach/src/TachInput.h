// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// One P-Mag tach input (through the adapter PCBA's input stage, which inverts).
// Edges are timestamped by MCPWM hardware capture (unit 0, 80 MHz APB clock),
// so the timing has no interrupt jitter. Both channels share one timer, so
// the edge times of the two sides are directly comparable (TD). No UI code.

#include <stdint.h>
#include <driver/mcpwm_cap.h>
#include <freertos/FreeRTOS.h>

class TachInput {
public:
  static constexpr uint32_t TIMEOUT_MS = 1500;   // no pulse this long = 0 rpm

  // channel 0 or 1 = MCPWM capture input CAP0 / CAP1.
  TachInput(int pin, int channel, uint8_t pulsesPerRev = 2)
      : _pin(pin), _channel(channel), _ppr(pulsesPerRev) {}

  bool begin();        // false if the capture channel could not be set up
  void update();       // call from loop; folds new edges into rpm()

  // Pulses per revolution, 1 or 2 (the ignition's /t setting). Others are ignored.
  void     setPpr(uint8_t ppr) { if (ppr == 1 || ppr == 2) _ppr = ppr; }
  uint8_t  ppr() const { return _ppr; }

  float    rpm() const { return _rpm; }
  // Edges dropped as glitches (closer than 2 ms to the previous one) since power-on.
  uint32_t glitches() const { return _glitches; }
  bool     active() const { return _active; }   // a pulse within TIMEOUT_MS

  // Edge times (80 MHz ticks, trailing (falling) edge of the tach pulse) since the last
  // call, oldest first. For one reader only (TdMonitor). Returns the count;
  // *lost is set if edges were dropped because the buffer was full.
  static constexpr uint16_t EDGE_BUF = 64;
  uint16_t readEdges(uint32_t* out, uint16_t max, bool* lost);

private:
  static bool IRAM_ATTR onCapture(mcpwm_cap_channel_handle_t ch,
                                  const mcpwm_capture_event_data_t* e, void* self);

  // One capture timer for both channels (MCPWM group 0), so their edge times compare.
  static mcpwm_cap_timer_handle_t s_timer;
  mcpwm_cap_channel_handle_t _chan = nullptr;

  int     _pin;
  int     _channel;
  volatile uint8_t _ppr;

  // Written by the capture ISR.
  portMUX_TYPE      _mux = portMUX_INITIALIZER_UNLOCKED;
  volatile uint32_t _lastTick = 0;
  volatile bool     _haveLast = false;
  volatile uint32_t _sumTicks = 0;     // periods since the last update()
  volatile uint32_t _periods = 0;
  volatile uint32_t _glitches = 0;    // edges dropped as too close
  uint32_t          _edges[EDGE_BUF];
  volatile uint16_t _edgeHead = 0;     // written by the ISR (free-running)
  uint16_t          _edgeTail = 0;     // read by readEdges()

  float    _rpm = 0.0f;
  bool     _active = false;
  uint32_t _lastPulseMs = 0;
  uint16_t _seenHead = 0;          // _edgeHead at the last update() that saw a new edge
  uint32_t _lastEdgeMs = 0;        // when update() last saw a new edge
};
