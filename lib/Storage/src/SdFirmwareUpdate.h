// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Installs a firmware image (the build's firmware.bin, named *.m5fw) from the SD card with
// FwInstaller, which has all the checks: a bad file or a pulled card leaves the running
// firmware in place. Blocking (~10 s).

#include "FwInstaller.h"
#include "SdStorage.h"

namespace SdFirmwareUpdate {

using Result = FwInstaller::Result;
using Progress = void (*)(void* ctx, int percent);

// Reads the file up to its version tag (about 1 s) for the confirm dialog: size and version.
Result check(SdStorage& sd, const char* name, uint32_t* size, char* version, size_t len);
// Writes it, verifies, and switches the boot slot.
Result install(SdStorage& sd, const char* name, Progress progress, void* ctx);

}  // namespace SdFirmwareUpdate
