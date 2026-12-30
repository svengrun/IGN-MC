// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#define ESP_MAC_WIFI_STA 0
inline int esp_read_mac(uint8_t* m, int) { const uint8_t a[6] = {0x02, 0, 0, 0, 0x51, 0x4D}; for (int i = 0; i < 6; i++) m[i] = a[i]; return 0; }
