// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SdFirmwareUpdate.h"
#include <Arduino.h>
#include <Update.h>
#include "FwTrial.h"
#include "FwImage.h"
#include <sdkconfig.h>

namespace SdFirmwareUpdate {

namespace {
constexpr uint8_t IMAGE_MAGIC = 0xE9;   // first byte of every ESP32 app image
constexpr size_t CHUNK = 4096;
// Images built for another chip (a Core2 image on a CoreS3 or the other way round).
bool otherChip(const uint8_t* head, size_t n) {
  return FwImage::chipId(head, n) != CONFIG_IDF_FIRMWARE_CHIP_ID;
}
}  // namespace

namespace {
uint8_t buf[CHUNK];
}  // namespace

Result check(SdStorage& sd, const char* name, uint32_t* size, char* version, size_t len) {
  version[0] = 0;
  *size = 0;
  if (!sd.mount() || !sd.openRead(name, size)) return Result::OpenFailed;
  if (*size < 1024) { sd.closeRead(); return Result::NotFirmware; }
  FwImage img;
  img.reset();
  uint32_t done = 0;
  int n = 0;
  while (!img.found() && done < *size && (n = sd.read(buf, CHUNK)) > 0) {
    if (done == 0 && buf[0] != IMAGE_MAGIC) { sd.closeRead(); return Result::NotFirmware; }
    if (done == 0 && otherChip(buf, n)) { sd.closeRead(); return Result::WrongBoard; }
    img.feed(buf, n);
    done += n;
    yield();
  }
  sd.closeRead();
  if (!img.found()) return n < 0 || done < *size ? Result::ReadError : Result::NotIgnMc;
  snprintf(version, len, "%s", img.version());
  return Result::Ok;
}

Result install(SdStorage& sd, const char* name, Progress progress, void* ctx) {
  uint32_t size = 0;
  if (!sd.mount() || !sd.openRead(name, &size)) return Result::OpenFailed;

  int n = sd.read(buf, CHUNK);
  if (n <= 0 || buf[0] != IMAGE_MAGIC || size < 1024) { sd.closeRead(); return Result::NotFirmware; }
  if (otherChip(buf, n)) { sd.closeRead(); return Result::WrongBoard; }
  FwTrial::confirm();   // the IDF refuses an install while the running image is on trial
  if (!Update.begin(size, U_FLASH)) { sd.closeRead(); return Result::TooBig; }
  FwImage img;
  img.reset();

  uint32_t done = 0;
  int lastPct = -1;
  while (n > 0) {
    img.feed(buf, n);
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
  if (!img.found()) { Update.abort(); return Result::NotIgnMc; }   // file changed since check()
  if (!Update.end(true)) return Result::Verify;
  FwTrial::installed(img.version());
  return Result::Ok;
}

const char* message(Result r) {
  switch (r) {
    case Result::Ok:          return "Installed";
    case Result::OpenFailed:  return "Can't open the file";
    case Result::NotFirmware: return "Not a firmware file";
    case Result::NotIgnMc:    return "Not an IGN-MC firmware";
    case Result::WrongBoard:  return "Firmware for another board";
    case Result::TooBig:      return "File too big";
    case Result::ReadError:   return "SD read error";
    case Result::WriteError:  return "Flash write error";
    case Result::Verify:      return "Image check failed";
  }
  return "";
}

}  // namespace SdFirmwareUpdate
