// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SdFirmwareUpdate.h"
#include <Arduino.h>
#include <Update.h>

namespace SdFirmwareUpdate {

namespace {
constexpr uint8_t IMAGE_MAGIC = 0xE9;   // first byte of every ESP32 app image
constexpr size_t CHUNK = 4096;
}  // namespace

Result install(SdStorage& sd, const char* name, Progress progress, void* ctx) {
  uint32_t size = 0;
  if (!sd.mount() || !sd.openRead(name, &size)) return Result::OpenFailed;

  static uint8_t buf[CHUNK];
  int n = sd.read(buf, CHUNK);
  if (n <= 0 || buf[0] != IMAGE_MAGIC || size < 1024) { sd.closeRead(); return Result::NotFirmware; }
  if (!Update.begin(size, U_FLASH)) { sd.closeRead(); return Result::TooBig; }

  uint32_t done = 0;
  int lastPct = -1;
  while (n > 0) {
    if (Update.write(buf, n) != (size_t)n) { Update.abort(); sd.closeRead(); return Result::WriteError; }
    done += n;
    const int pct = (int)((uint64_t)done * 100 / size);
    if (progress && pct != lastPct) { progress(ctx, pct); lastPct = pct; }
    if (done >= size) break;
    n = sd.read(buf, CHUNK);
    yield();
  }
  sd.closeRead();
  if (done != size) { Update.abort(); return Result::ReadError; }
  return Update.end(true) ? Result::Ok : Result::Verify;
}

const char* message(Result r) {
  switch (r) {
    case Result::Ok:          return "Installed";
    case Result::OpenFailed:  return "Can't open the file";
    case Result::NotFirmware: return "Not a firmware file";
    case Result::TooBig:      return "File too big";
    case Result::ReadError:   return "SD read error";
    case Result::WriteError:  return "Flash write error";
    case Result::Verify:      return "Image check failed";
  }
  return "";
}

}  // namespace SdFirmwareUpdate
