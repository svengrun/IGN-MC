// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FwInstaller.h"
#include <Arduino.h>
#include <Update.h>
#include <sdkconfig.h>
#include "FwTrial.h"

FwInstaller::Result FwInstaller::checkHead(const uint8_t* head, size_t n) {
  const int chip = FwImage::chipId(head, n);   // < 0: no image header
  return chip < 0 ? Result::NotFirmware : chip != CONFIG_IDF_FIRMWARE_CHIP_ID ? Result::WrongBoard : Result::Ok;
}

FwInstaller::Result FwInstaller::begin(const uint8_t* head, size_t n, size_t size) {
  abort();
  _img.reset();
  _done = 0;
  const Result r = checkHead(head, n);
  if (r != Result::Ok) return r;
  FwTrial::confirm();
  if (!Update.begin(size ? size : UPDATE_SIZE_UNKNOWN, U_FLASH)) return Result::TooBig;
  _open = true;
  return Result::Ok;
}

FwInstaller::Result FwInstaller::write(const uint8_t* data, size_t n) {
  if (!_open) return Result::WriteError;
  _img.feed(data, n);
  if (Update.write(const_cast<uint8_t*>(data), n) != n) return fail(Result::WriteError);
  _done += n;
  return Result::Ok;
}

FwInstaller::Result FwInstaller::finish() {
  if (!_open) return Result::WriteError;
  return _img.found() ? Result::Ok : fail(Result::NotIgnMc);
}

FwInstaller::Result FwInstaller::activate() {
  if (!_open) return Result::Verify;
  _open = false;
  if (!Update.end(true)) return Result::Verify;
  FwTrial::installed(_img.version());
  return Result::Ok;
}

void FwInstaller::abort() {
  if (_open) Update.abort();
  _open = false;
}

const char* FwInstaller::message(Result r) {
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
