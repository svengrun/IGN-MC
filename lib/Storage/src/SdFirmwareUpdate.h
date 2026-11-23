// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Installs a firmware image (the build's firmware.bin, named *.m5fw) from the
// SD card into the spare OTA slot. The boot slot is only switched once the
// whole image is written and verified (esp_ota_end checks it), so a bad file
// or a pulled card leaves the running firmware in place. Blocking (~10 s).
// Only IGN-MC images are accepted: the file must hold the version tag (FwImage).

#include "FwImage.h"
#include "SdStorage.h"

namespace SdFirmwareUpdate {

enum class Result : uint8_t { Ok, OpenFailed, NotFirmware, NotIgnMc, WrongBoard, TooBig, ReadError, WriteError, Verify };

using Progress = void (*)(void* ctx, int percent);

// Reads the whole file (about 1 s) for the confirm dialog: size and version.
Result      check(SdStorage& sd, const char* name, uint32_t* size, char* version, size_t len);
// Writes it, checks the tag again, verifies, and switches the boot slot.
Result      install(SdStorage& sd, const char* name, Progress progress, void* ctx);
const char* message(Result r);   // short, for the screen

}  // namespace SdFirmwareUpdate
