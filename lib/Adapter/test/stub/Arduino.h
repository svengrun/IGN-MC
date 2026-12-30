// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Just enough Arduino for StatusOutput in the host test.
#pragma once
#define HIGH 1
#define LOW 0
void digitalWrite(int pin, int level);
