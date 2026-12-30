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

mcpwm_cap_timer_handle_t TachInput::s_timer = nullptr;

bool TachInput::begin() {
  if (_channel < 0 || _channel > 1 || _chan) return false;
  if (!s_timer) {
    mcpwm_capture_timer_config_t tc = {};
    tc.group_id      = 0;
    tc.clk_src       = MCPWM_CAPTURE_CLK_SRC_DEFAULT;   // APB, 80 MHz
    tc.resolution_hz = TICKS_PER_S;
    if (mcpwm_new_capture_timer(&tc, &s_timer) != ESP_OK) { s_timer = nullptr; return false; }
    uint32_t res = 0;
    // TdCalc and the rpm math count in 80 MHz ticks.
    if (mcpwm_capture_timer_get_resolution(s_timer, &res) != ESP_OK || res != TICKS_PER_S ||
        mcpwm_capture_timer_enable(s_timer) != ESP_OK ||
        mcpwm_capture_timer_start(s_timer) != ESP_OK) {
      mcpwm_del_capture_timer(s_timer);
      s_timer = nullptr;
      return false;
    }
  }

  mcpwm_capture_channel_config_t cc = {};
  cc.gpio_num       = _pin;
  cc.prescale       = 1;
  cc.flags.pos_edge = 1;   // the PCBA inverts: tach trailing (falling) edge
  cc.flags.neg_edge = 0;
  if (mcpwm_new_capture_channel(s_timer, &cc, &_chan) != ESP_OK) { _chan = nullptr; return false; }
  // The PCBA drives the pin; the internal pull-up only keeps an open one quiet.
  gpio_pullup_en((gpio_num_t)_pin);

  mcpwm_capture_event_callbacks_t cbs = {};
  cbs.on_cap = onCapture;
  if (mcpwm_capture_channel_register_event_callbacks(_chan, &cbs, this) != ESP_OK ||
      mcpwm_capture_channel_enable(_chan) != ESP_OK) {
    mcpwm_del_capture_channel(_chan);
    _chan = nullptr;
    return false;
  }
  return true;
}

bool IRAM_ATTR TachInput::onCapture(mcpwm_cap_channel_handle_t,
                                    const mcpwm_capture_event_data_t* e, void* self) {
  TachInput* t = static_cast<TachInput*>(self);
  uint32_t tick = e->cap_value;
  portENTER_CRITICAL_ISR(&t->_mux);
  if (t->_haveLast) {
    uint32_t d = tick - t->_lastTick;   // wraps correctly
    if (d < MIN_TICKS) {                // glitch: drop this edge entirely
      t->_glitches = t->_glitches + 1;
      portEXIT_CRITICAL_ISR(&t->_mux);
      return false;
    }
    if (d <= MAX_TICKS) {
      t->_sumTicks += d;
      t->_periods = t->_periods + 1;
    }
  }
  t->_lastTick = tick;
  t->_haveLast = true;
  t->_edges[t->_edgeHead % EDGE_BUF] = tick;
  t->_edgeHead = t->_edgeHead + 1;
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
