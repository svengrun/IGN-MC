// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
inline bool psramFound() { return false; }
inline void* ps_malloc(size_t n) { return malloc(n); }
