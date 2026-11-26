// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <stdint.h>
#include "EngineLock.h"
#include "Page.h"
#include "WifiManager.h"

// Wi-Fi: Off / AP / Client buttons, the network, password (also the web
// page's device password), address and a QR code (AP: join the network,
// client: open the page). Blocked above 50 rpm like Setup; Wi-Fi itself keeps
// running. In AP / Off mode a Forget button (two taps) deletes the saved client
// network; in AP mode New (two taps) makes a new AP password. Also draws the progress of a firmware update from the web page.
class WifiPage : public Page {
public:
  WifiPage(WifiManager& wifi, const EngineLock& lock) : _wifi(wifi), _lock(lock) {}

  void onEnter() override;
  void update() override;
  void onTap(int x, int y) override;
  bool available() const override { return !_lock.locked(); }

  // Web firmware update, drawn over whatever page is shown (blocking install).
  static void drawInstall(int pct);
  static void drawInstallEnd(const char* msg, bool ok);

private:
  void drawButtons();
  void drawInfo();
  bool forgetShown() const;        // AP / Off with a client network saved
  void drawForget();
  void drawNew();                  // New AP password (AP mode)

  WifiManager&      _wifi;
  const EngineLock& _lock;
  uint32_t _shown = 0xFFFFFFFF;    // WifiManager::changes() last drawn
  uint32_t _lastCheck = 0;
  enum class Armed : uint8_t { None, Forget, New };
  Armed    _armed = Armed::None;   // tapped once, waiting for the second tap
  uint32_t _armedAt = 0;           // when (millis)
};
