// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Writes a firmware image (*.m5fw) into the spare OTA slot, for both ways in: the SD card
// (SdFirmwareUpdate) and the web page (WebUi). begin() looks at the image's first bytes
// before anything is touched; only then is a firmware on trial confirmed (the IDF refuses
// an install while it is pending) and the spare slot erased. The boot slot is switched by
// activate() alone, once the whole image is verified, so a bad or cut-off file leaves the
// running firmware in place. Only IGN-MC images for this board: the image must hold the
// version tag (FwImage). Every failure ends the install (nothing left open).

#include <stddef.h>
#include <stdint.h>
#include "FwImage.h"

class FwInstaller {
public:
  enum class Result : uint8_t { Ok, OpenFailed, NotFirmware, NotIgnMc, WrongBoard, TooBig,
                                ReadError, WriteError, Verify };
  static const char* message(Result r);   // short, for the screen and the web page

  // An ESP32 image for this board? head = the file's first bytes (16 or more).
  static Result checkHead(const uint8_t* head, size_t n);

  Result begin(const uint8_t* head, size_t n, size_t size);   // size 0 = unknown
  Result write(const uint8_t* data, size_t n);                // all of it in order, the head too
  Result finish();     // everything written: does it hold the version tag?
  Result activate();   // verify, switch the boot slot; the caller restarts
  void   abort();      // nothing happens if none is open

  const char* version() const { return _img.version(); }   // "" until found
  size_t      written() const { return _done; }

private:
  Result fail(Result r) { abort(); return r; }

  FwImage _img;
  size_t  _done = 0;
  bool    _open = false;
};
