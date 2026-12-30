// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
inline int usb_serial_jtag_ll_rxfifo_data_available() { return 0; }
inline int usb_serial_jtag_ll_read_rxfifo(uint8_t*, uint32_t) { return 0; }
