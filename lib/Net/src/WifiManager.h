// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Wi-Fi: off, own access point (AP) or client on an existing network.
// Remembered in NVS (namespace "wifi"):
//   mode  0 off, 1 AP, 2 client
//   appw  AP password, made once at random (8 chars, WPA2)
//   ssid / pass  client network, set from the web page
// AP name "IGN-MC-XXXX" (end of the MAC). Host name "ign-mc" (mDNS: ign-mc.local).
// No UI code in here.

#include <Arduino.h>
#include <IPAddress.h>
#include <Preferences.h>

class WifiManager {
public:
  enum class Mode : uint8_t { Off, Ap, Client };
  enum class Link : uint8_t { Off, ApReady, Connecting, Connected, NotFound, Failed };

  void begin();                 // loads the settings and starts the saved mode
  void update();                // every loop: notices link changes

  Mode mode() const { return _mode; }
  void setMode(Mode m);         // saved; restarts Wi-Fi
  // Saved; in client mode joined at once (applyNow), or later with rejoin().
  bool setClient(const char* ssid, const char* pass, bool applyNow = true);
  void rejoin();                // client mode: join the saved network again
  void forgetClient();          // deletes the client network (NVS too); client mode -> Off
  void newApPassword();         // AP mode only: a new random AP password (NVS too), AP restarted

  bool        everOn() const { return _everOn; }        // Wi-Fi was started at least once
  Link        link() const { return _link; }
  IPAddress   ip() const;
  int         stations() const;                         // devices on the AP
  const char* apSsid() const { return _apSsid; }
  const char* apPassword() const { return _apPw; }
  const char* clientSsid() const { return _ssid; }
  bool        clientConfigured() const { return _ssid[0] != 0; }
  uint32_t    changes() const { return _changes; }      // bumps when anything shown changes

  static const char* hostName() { return "ign-mc"; }

  // Wi-Fi events as text (AP start, a phone joining / leaving, address given,
  // client disconnect reason), for the log. Collected in the Wi-Fi task, read
  // from loop(): false when there is none.
  bool nextEvent(char* buf, size_t n);

private:
  void makeApPassword(bool radioOn);
  void apply();
  Link readLink() const;
  void note(const char* fmt, ...);   // queue a text event (loop() side)

  Preferences _prefs;
  bool     _prefsOk = false;
  Mode     _mode = Mode::Off;
  Link     _link = Link::Off;
  bool     _everOn = false;
  bool     _mdns = false;
  char     _apSsid[16] = "";
  char     _apPw[12] = "";
  char     _ssid[33] = "";
  char     _pass[65] = "";
  int      _stations = -1;
  uint32_t _ipRaw = 0;
  uint32_t _changes = 0;
  uint32_t _lastCheck = 0;
};
