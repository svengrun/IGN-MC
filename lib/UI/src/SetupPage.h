// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "EngineLock.h"
#include "Page.h"
#include "SdStorage.h"
#include "SerialLogger.h"

// Setup: firmware update from the SD card (*.m5fw files, pick one, confirm,
// install, restart) and the two serial-log switches (SD card, USB serial).
// Unavailable while the engine lock is set, like the Config page.
class SetupPage : public Page {
public:
  SetupPage(SdStorage& sd, SerialLogger& log, const EngineLock& lock, const char* version)
      : _sd(sd), _log(log), _lock(lock), _version(version) {}

  void onEnter() override;
  void onLeave() override { _mode = Mode::Main; }
  // Redraw only (recolor / install messages / screenshots): no rescan, an open dialog
  // stays. The default (onEnter) would mount the card again: 2 s without a card.
  void repaint() override;
  void update() override;
  void onTap(int x, int y) override;
  bool available() const override { return !_lock.locked(); }

private:
  static constexpr int MAX_FILES = 32;
  static constexpr int ROWS = 3;
  enum class Mode : uint8_t { Main, Confirm, ConfirmOlder, Result };

  void scan();
  void drawMain();
  void drawList();
  void drawLogRows();
  void drawDialog();
  void tapMain(int x, int y);
  void tapDialog(int x, int y);
  void install();
  static void onProgress(void* self, int pct);

  SdStorage&           _sd;
  SerialLogger&     _log;
  const EngineLock& _lock;
  const char*       _version;

  SdStorage::Name _files[MAX_FILES];
  int      _count = 0;
  int      _top = 0;          // first row shown
  int      _sel = -1;         // selected file, -1 = none
  uint32_t _size = 0;         // selected file's size (confirm dialog)
  char     _newVersion[16] = "";   // selected file's version (confirm dialog)
  Mode     _mode = Mode::Main;
  char     _result[48] = "";
  int      _lastPct = -1;
  uint8_t  _shownSd = 0xFF;   // logger state last drawn
  uint32_t _lastCheck = 0;
  uint32_t _lastCard = 0;
  bool     _scanPending = false;   // card not checked yet since onEnter (drawn first)
};
