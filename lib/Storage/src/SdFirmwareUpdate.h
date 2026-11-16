// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Installs a firmware image (the build's firmware.bin, named *.m5fw) from the
// SD card into the spare OTA slot. The boot slot is only switched once the
// whole image is written and verified (esp_ota_end checks it), so a bad file
// or a pulled card leaves the running firmware in place. Blocking (~10 s).

#include "SdStorage.h"

namespace SdFirmwareUpdate {

enum class Result : uint8_t { Ok, OpenFailed, NotFirmware, TooBig, ReadError, WriteError, Verify };

using Progress = void (*)(void* ctx, int percent);

Result      install(SdStorage& sd, const char* name, Progress progress, void* ctx);
const char* message(Result r);   // short, for the screen

}  // namespace SdFirmwareUpdate
