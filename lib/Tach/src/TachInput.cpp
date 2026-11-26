// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TachInput.h"
#include <Arduino.h>
#include <driver/gpio.h>

namespace {
constexpr uint32_t TICKS_PER_S = 80000000;            // APB clock
// Edges closer than this are noise: 2 ms = 15000 rpm at 2 ppr.
constexpr uint32_t MIN_TICKS   = TICKS_PER_S / 500;
// Periods longer than this aren't counted (first edge after a pause).
constexpr uint32_t MAX_TICKS   = TICKS_PER_S / 1000 * TachInput::TIMEOUT_MS;
}  // namespace

bool TachInput::begin() {
  if (_channel < 0 || _channel > 1) return false;
  mcpwm_io_signals_t sig = _channel == 0 ? MCPWM_CAP_0 : MCPWM_CAP_1;
  if (mcpwm_gpio_init(MCPWM_UNIT_0, sig, _pin) != ESP_OK) return false;
  // The PCBA has 4.7k pull-ups; the internal one only keeps an open pin quiet.
  gpio_pullup_en((gpio_num_t)_pin);

  mcpwm_capture_config_t conf = {};
  conf.cap_edge     = MCPWM_POS_EDGE;   // H11L1 inverts: tach trailing (falling) edge
  conf.cap_prescale = 1;
  conf.capture_cb   = onCapture;
  conf.user_data    = this;
  mcpwm_capture_channel_id_t ch = _channel == 0 ? MCPWM_SELECT_CAP0 : MCPWM_SELECT_CAP1;
  return mcpwm_capture_enable_channel(MCPWM_UNIT_0, ch, &conf) == ESP_OK;
}

bool IRAM_ATTR TachInput::onCapture(mcpwm_unit_t, mcpwm_capture_channel_id_t,
                                    const cap_event_data_t* e, void* self) {
  TachInput* t = static_cast<TachInput*>(self);
  uint32_t tick = e->cap_value;
  portENTER_CRITICAL_ISR(&t->_mux);
  if (t->_haveLast) {
    uint32_t d = tick - t->_lastTick;   // wraps correctly
    if (d < MIN_TICKS) {                // glitch: drop this edge entirely
      t->_glitches++;
      portEXIT_CRITICAL_ISR(&t->_mux);
      return false;
    }
    if (d <= MAX_TICKS) {
      t->_sumTicks += d;
      t->_periods++;
    }
  }
  t->_lastTick = tick;
  t->_haveLast = true;
  t->_edges[t->_edgeHead % EDGE_BUF] = tick;
  t->_edgeHead++;
  portEXIT_CRITICAL_ISR(&t->_mux);
  return false;
}

// Averages all periods since the last call. At low rpm there may be none in
// one call; the last value is kept until TIMEOUT_MS without a pulse.
void TachInput::update() {
  portENTER_CRITICAL(&_mux);
  uint32_t sum = _sumTicks, n = _periods;
  _sumTicks = 0;
  _periods = 0;
  const uint16_t head = _edgeHead;
  portEXIT_CRITICAL(&_mux);

  // The capture counter wraps every ~54 s, so an edge older than TIMEOUT_MS must
  // never be paired with the next one: it could look like a short period after a
  // wrap. Checked on every edge, also single ones that never made a period (prop
  // turned by hand, a noise edge), not only after a counted run.
  if (head != _seenHead) {
    _seenHead = head;
    _lastEdgeMs = millis();
  } else if (millis() - _lastEdgeMs > TIMEOUT_MS) {
    portENTER_CRITICAL(&_mux);
    if (_edgeHead == head) _haveLast = false;   // still no new edge
    portEXIT_CRITICAL(&_mux);
  }

  if (n > 0) {
    _rpm = 60.0f * TICKS_PER_S * n / ((float)_ppr * sum);
    _lastPulseMs = millis();
    _active = true;
  } else if (_active && millis() - _lastPulseMs > TIMEOUT_MS) {
    _rpm = 0.0f;
    _active = false;
  }
}

uint16_t TachInput::readEdges(uint32_t* out, uint16_t max, bool* lost) {
  portENTER_CRITICAL(&_mux);
  uint16_t head = _edgeHead;
  uint16_t avail = head - _edgeTail;
  *lost = avail > EDGE_BUF;
  if (avail > EDGE_BUF) {
    _edgeTail = head - EDGE_BUF;
    avail = EDGE_BUF;
  }
  uint16_t n = avail < max ? avail : max;
  for (uint16_t i = 0; i < n; i++) out[i] = _edges[(_edgeTail + i) % EDGE_BUF];
  _edgeTail += n;
  portEXIT_CRITICAL(&_mux);
  return n;
}
