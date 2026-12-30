// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
typedef int gpio_num_t;
inline int gpio_pullup_en(gpio_num_t) { return 0; }
