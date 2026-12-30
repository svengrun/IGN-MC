// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
struct MDNSClass { bool begin(const char*) { return true; } void end() {} void addService(const char*, const char*, int) {} };
extern MDNSClass MDNS;
