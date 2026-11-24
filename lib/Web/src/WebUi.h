// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Web page over Wi-Fi (port 80): ignition settings (read / write through
// ConfigPoller), firmware update (.m5fw upload), and the RS-232 / console log.
// No device password (user's choice): settings only change while someone has
// opened the Config page on the device by hand (the web page can't switch to
// it), and the AP itself is WPA2.
// Settings writes and installs are refused while the engine lock is set.
// Every upload and install step is logged as an "FW:" line (SD, USB, web log).
// Runs in loop() like everything else (Arduino WebServer, no extra task).
//
//   GET  /             the page
//   GET  /api/state    JSON: engine, power, settings of both sides, write state
//   POST /api/config   l=1&lc=..&ln=..&lm=..&ld=..&lt=..  (and/or r=1&rc=..)
//   GET  /api/log?from=N   text lines, X-Next header = next position
//   POST /api/update   multipart .m5fw upload, X-Size header = file size. The image is
//                      written to the spare slot, then waits (STAGE_MS) for someone to
//                      confirm it on the device: confirmInstall() / cancelInstall().
//   POST /api/wifi     ssid, pass, client=1 (switch to client mode)
// Every POST needs the header X-IGN-MC: 1, else 403 (cross-site request protection),
// and every request a Host that is the device's address or ign-mc.local (DNS
// rebinding). A refused upload is answered at once and its connection dropped.

#include <Arduino.h>
#include <WebServer.h>
#include <functional>
#include "ConfigPoller.h"
#include "FwImage.h"
#include "EngineLock.h"
#include "SerialLogger.h"
#include "WifiManager.h"

class WebUi {
public:
  struct Hooks {
    std::function<void()> installBegin;                     // flush logs, draw progress
    std::function<void(int pct)> installProgress;
    std::function<void(bool ok, const char* msg)> installEnd;  // ok: restart follows
    std::function<void(const char* version, size_t size)> installAsk;   // ask on the device
    std::function<void(String& json)> statusExtra;          // appends ,"key":value pairs
  };

  WebUi(WifiManager& wifi, ConfigPoller& poller, const EngineLock& lock, SerialLogger& log,
        const char* version, const Hooks& hooks)
      : _wifi(wifi), _poller(poller), _lock(lock), _log(log), _version(version), _hooks(hooks) {}

  static constexpr uint32_t STAGE_MS = 120000;   // an upload waits this long for the device

  void update();   // every loop: starts the server once Wi-Fi is on, handles requests

  // An uploaded image waiting for confirmation on the device.
  bool        installWaiting() const { return _staged; }
  const char* stagedVersion() const { return _img.version(); }
  size_t      stagedSize() const { return _upDone; }
  void        confirmInstall();          // switches the boot slot and restarts (unless it fails)
  void        cancelInstall(const char* why);

private:
  void begin();
  void sendError(int code, const char* msg);
  bool fromPage();   // the request carries X-IGN-MC: 1 (sent by the page's own scripts)
  bool hostOk();     // Host is the device (address or mDNS name)
  void handlePage();
  void refuseUpload(const char* why);
  void handleState();
  void handleConfig();
  void handleLog();
  void handleWifi();
  void handleUpload();
  void finishUpload();
  bool readSide(char prefix, ConfigPoller::Settings& s);

  WifiManager&        _wifi;
  ConfigPoller&       _poller;
  const EngineLock&   _lock;
  SerialLogger&       _log;
  const char*         _version;
  Hooks               _hooks;
  WebServer           _server{80};
  bool                _started = false;
  char*               _logBuf = nullptr;

  // Upload
  bool     _upOk = false;
  bool     _upBegun = false;
  char     _upMsg[64] = "";
  char     _upFrom[16] = "";           // uploader's IP address, for the log
  bool     _upRequest = false;         // the current request has a file part
  bool     _upRefused = false;         // refused and answered in handleUpload()
  size_t   _upSize = 0, _upDone = 0;
  uint8_t  _upHead[16] = {};            // first bytes of the upload: the image header's chip id
  size_t   _upTotal = 0;   // for the progress bar: X-Size, else the request's Content-Length
  int      _upPct = -1;
  FwImage  _img;                       // version tag found in the upload
  bool     _staged = false;            // written, waiting for the device
  uint32_t _stagedAt = 0;

  // Deferred switch to client mode (after the reply went out)
  uint32_t _clientAt = 0;
};
