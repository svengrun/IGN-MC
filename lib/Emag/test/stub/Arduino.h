// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Just enough of Arduino for poller_test.cpp: a clock the test moves by hand.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
extern uint32_t simMs;
inline uint32_t millis() { return simMs; }
void delay(uint32_t ms);
