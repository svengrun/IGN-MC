// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include <string.h>
#define WIFI_IF_AP 1
struct wifi_config_t { struct { uint8_t channel, authmode, password[64]; } ap; };
int esp_wifi_get_config(int, wifi_config_t*);
