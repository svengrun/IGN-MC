// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "esp_system.h"
inline int esp_rom_get_reset_reason(int) { return esp_reset_reason() == ESP_RST_SW ? 12 : 1; }
