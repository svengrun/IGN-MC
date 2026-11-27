// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Factory reset: clears the settings kept in NVS, so the next start uses the
// defaults. Restart right after (the running code still holds the old values).
// Cleared: brightness, touch sound, log switches, tach ppr, E-Mag display options,
// the stored-check records ("as written"); with wifi also the Wi-Fi settings (mode
// Off, saved network gone, a new AP password at the next start).
// Kept: the firmware trial record ("fw"), the ignitions' own settings, SD files.

namespace FactoryReset {
// Returns how many namespaces were cleared.
int run(bool wifi);
}
