// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SdFirmwareUpdate.h"
#include <Arduino.h>

namespace SdFirmwareUpdate {

namespace {
constexpr size_t CHUNK = 4096;
uint8_t buf[CHUNK];

Result readImage(SdStorage& sd, uint32_t size, char* version, size_t len) {
  FwImage img;
  img.reset();
  for (uint32_t done = 0; done < size && !img.found();) {
    const int n = sd.read(buf, CHUNK);
    if (n <= 0) return Result::ReadError;
    if (done == 0) {
      const Result r = FwInstaller::checkHead(buf, n);
      if (r != Result::Ok) return r;
    }
    img.feed(buf, n);
    done += n;
    yield();
  }
  if (!img.found()) return Result::NotIgnMc;
  snprintf(version, len, "%s", img.version());
  return Result::Ok;
}

Result writeImage(SdStorage& sd, uint32_t size, Progress progress, void* ctx) {
  FwInstaller fw;
  int lastPct = -1;
  while (fw.written() < size) {
    const int n = sd.read(buf, CHUNK);
    if (n <= 0) { fw.abort(); return Result::ReadError; }
    Result r = fw.written() ? Result::Ok : fw.begin(buf, n, size);
    if (r == Result::Ok) r = fw.write(buf, n);
    if (r != Result::Ok) return r;
    const int pct = (int)((uint64_t)fw.written() * 100 / size);
    if (progress && pct != lastPct) { progress(ctx, pct); lastPct = pct; }
    yield();
  }
  const Result r = fw.finish();   // the file may have changed since check()
  return r == Result::Ok ? fw.activate() : r;
}

bool open(SdStorage& sd, const char* name, uint32_t* size) { return sd.mount() && sd.openRead(name, size); }
}  // namespace

Result check(SdStorage& sd, const char* name, uint32_t* size, char* version, size_t len) {
  version[0] = 0;
  *size = 0;
  if (!open(sd, name, size)) return Result::OpenFailed;
  const Result r = *size < 1024 ? Result::NotFirmware : readImage(sd, *size, version, len);
  sd.closeRead();
  return r;
}

Result install(SdStorage& sd, const char* name, Progress progress, void* ctx) {
  uint32_t size = 0;
  if (!open(sd, name, &size)) return Result::OpenFailed;
  const Result r = size < 1024 ? Result::NotFirmware : writeImage(sd, size, progress, ctx);
  sd.closeRead();
  return r;
}

}  // namespace SdFirmwareUpdate
