// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Tach capture: World.cpp calls the callbacks with 80 MHz time stamps.
#include <Arduino.h>
#include "../esp_system.h"
struct SimCap;
typedef SimCap* mcpwm_cap_channel_handle_t;
typedef int* mcpwm_cap_timer_handle_t;
#define MCPWM_CAPTURE_CLK_SRC_DEFAULT 0
struct mcpwm_capture_timer_config_t { int group_id, clk_src; uint32_t resolution_hz; };
struct mcpwm_capture_channel_config_t { int gpio_num; uint32_t prescale; struct { uint32_t pos_edge : 1, neg_edge : 1; } flags; };
struct mcpwm_capture_event_data_t { uint32_t cap_value; };
struct mcpwm_capture_event_callbacks_t { bool (*on_cap)(mcpwm_cap_channel_handle_t, const mcpwm_capture_event_data_t*, void*); };
struct SimCap { int pin; mcpwm_capture_event_callbacks_t cb; void* ctx; };
int mcpwm_new_capture_channel(mcpwm_cap_timer_handle_t, const mcpwm_capture_channel_config_t*, mcpwm_cap_channel_handle_t*);
inline int mcpwm_new_capture_timer(const mcpwm_capture_timer_config_t*, mcpwm_cap_timer_handle_t* t) { static int x; *t = &x; return 0; }
inline int mcpwm_capture_timer_get_resolution(mcpwm_cap_timer_handle_t, uint32_t* r) { *r = 80000000; return 0; }
inline int mcpwm_capture_timer_enable(mcpwm_cap_timer_handle_t) { return 0; }
inline int mcpwm_capture_timer_start(mcpwm_cap_timer_handle_t) { return 0; }
inline int mcpwm_del_capture_timer(mcpwm_cap_timer_handle_t) { return 0; }
inline int mcpwm_del_capture_channel(mcpwm_cap_channel_handle_t) { return 0; }
inline int mcpwm_capture_channel_enable(mcpwm_cap_channel_handle_t) { return 0; }
inline int mcpwm_capture_channel_register_event_callbacks(mcpwm_cap_channel_handle_t c, const mcpwm_capture_event_callbacks_t* cb, void* ctx) { c->cb = *cb; c->ctx = ctx; return 0; }
