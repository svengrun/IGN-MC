// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Web page over Wi-Fi (port 80): ignition settings (read / write through
// ConfigPoller), firmware update (.m5fw upload), and the RS-232 / console log.
// No device password: settings only change while someone has
// opened the Config page on the device by hand (the web page can't switch to
// it), and the AP itself is WPA2.
// Settings writes and installs are refused while the engine lock is set.
// Every upload and install step is logged as an "FW:" line (SD, USB, web log).
// Runs in loop() like everything else (no extra task), without waiting on the network
// (GatedWebServer); only the file in a firmware upload holds loop().
//
//   GET  /             the page
//   GET  /api/state    JSON: engine, power, settings of both sides, write state
//   POST /api/base     BASE (BaseConfig), Config page shown and engine stopped only:
//                      act=save&c=..&n=..&m=..&d=..&t=.. store these as BASE on this unit, then
//                      write them to every ignition that answers; act=take&side=0|1 what this side
//                      runs becomes BASE, nothing is written; act=write&sides=1|2|3 write BASE to
//                      left | right | both; act=back max ADV and shift back to BASE, not stored.
//                      bn=<cfg.bn>: refused if BASE changed since (save, take). Answers a write
//                      with its number (cfg.wn)
//   GET  /api/log?from=N   text lines, X-Next header = next position
//   POST /api/update   multipart .m5fw upload, X-Size header = file size. The image is
//                      written to the spare slot, then waits (WAIT_MS) for someone to
//                      confirm it on the device: confirm() / cancel().
//   POST /api/wifi     ssid, pass, client=1 (switch to client mode); or forget=1 (delete the
//                      saved client network; refused in client mode)
//   POST /api/display  coil=0|1, vm=0|1|2 (voltage row always / below vr rpm / never),
//                      vr=500..2800 (steps of 100): the E-Mag page options (DisplaySettings);
//                      fit=1|2|3: ignitions fitted, left / right / both (changed only with the
//                      engine stopped)
//   POST /api/presets  on=0|1 (switching allowed), and per preset i = 1, 2: n<i> name,
//                      a<i> max ADV, s<i> ADV shift (steps); without n<i> that preset is none.
//                      Kept on this unit only (BaseConfig)
//   POST /api/reset    wifi=0|1: factory reset (FactoryReset), done only once someone taps
//                      Reset on the device within WAIT_MS: confirm() / cancel()
//   POST /api/status   test=1: rev B discrete alert output on for 5 s, engine running or not
//   POST /api/dimmer   rev B lighting bus: act=preview&pct=N (calibration preview on the unit's
//                      screen, ends PREVIEW_MS after the last one), act=end, act=save&pts=V:P,V:P..
//                      &on=0|1 (new calibration, 2..10 points, the lowest = off point),
//                      act=lb&on=0|1 (switch). Allowed with the engine running (screen only).
//   GET  /api/logs     JSON: the SD card's LOGnnnn.TXT files (name, size, last time stamp;
//                      -2 = not read yet, they are read one per loop() after the answer)
//   GET  /api/logfile?n=LOG0001.TXT   one log file. Sent a few KB per loop pass without
//                      waiting on the network, so the display and the TD keep running;
//                      one download at a time. Both refused (423) while the engine turns,
//                      and a running download is stopped when it starts.
// Every POST needs the header X-IGN-MC: 1, else 403 (cross-site request protection),
// and every request a Host that is the device's address or ign-mc.local (DNS
// rebinding). A refused upload is answered at once and its connection dropped.

#include <Arduino.h>
#include <functional>
#include "ConfigPoller.h"
#include "BaseConfig.h"
#include "FwInstaller.h"
#include "GatedWebServer.h"
#include "EngineLock.h"
#include "SdStorage.h"
#include "SerialLogger.h"
#include "WifiManager.h"
#include "DisplaySettings.h"

class WebUi {
public:
  struct Hooks {
    std::function<void()> installBegin;                     // flush logs, draw progress
    std::function<void(int pct)> installProgress;
    std::function<void(bool ok, const char* msg)> installEnd;  // ok: restart follows; false also ends a reset
    std::function<void(const char* version, size_t size)> installAsk;   // ask on the device
    std::function<void(String& json)> statusExtra;          // appends ,"key":value pairs
    std::function<void(bool wifi, bool unread)> resetAsk;   // factory reset: ask on the device; unread = a preset may still run
    std::function<void()> tick;   // during an upload (loop() is held): keep the tach / engine lock fresh
    std::function<int()> lowestBrightness;              // screen's lowest brightness, percent
    std::function<bool(int pct)> setLowestBrightness;   // false = out of range
    std::function<bool()> timingSwitching;   // a switch on the Timing page is running
    std::function<bool()> statusTest;   // rev B discrete alert output test; false = no output (rev A) / not ready
    // Rev B lighting bus (dimmer input): calibration preview, save, switch. false = refused
    // (rev A, or err says why).
    std::function<bool(int pct)> dimmerPreview;
    std::function<void()> dimmerEndPreview;
    std::function<bool(const char* pts, bool on, char* err, size_t errLen)> dimmerSave;
    std::function<bool(bool on, char* err, size_t errLen)> dimmerSwitch;
  };

  WebUi(WifiManager& wifi, ConfigPoller& poller, BaseConfig& base, const EngineLock& lock,
        SerialLogger& log, SdStorage& sd, const char* version, const Hooks& hooks)
      : _wifi(wifi), _poller(poller), _base(base), _lock(lock), _log(log), _sd(sd), _version(version),
        _hooks(hooks) {}

  static constexpr uint32_t WAIT_MS = 120000;   // an upload or a factory reset waits this long for the device

  void update();   // every loop: starts the server once Wi-Fi is on, handles requests

  // An uploaded image or a factory reset requested on the web page waits for the device
  // (one at a time). Both end with a restart, or with Hooks::installEnd and the reason.
  bool waiting() const { return _wait != Wait::None; }
  void confirm();
  void cancel(const char* why);

private:
  enum class Wait : uint8_t { None, Install, Reset };

  void begin();
  const char* waitingText() const;   // what waits for the device, nullptr = nothing
  void sendError(int code, const char* msg);
  bool fromPage();   // the request carries X-IGN-MC: 1 (sent by the page's own scripts)
  bool hostOk();     // Host is the device (address or mDNS name)
  void handlePage();
  void refuseUpload(const char* why);
  void handleState();
  bool settingsRefused();           // 423 sent if a settings write must wait (EngineLock)
  void handleBase();
  void handleLog();
  void handleWifi();
  void handleDisplay();
  void handlePresets();
  void handleReset();
  void handleStatus();
  void handleDimmer();
  void handleLogs();
  void handleLogFile();
  void pumpDownload();
  void stepStamps();   // reads one log file's length
  void endDownload(const char* why);   // nullptr = complete
  void handleUpload();
  void finishUpload();
  bool readSettings(ConfigPoller::Settings& s, uint8_t& given);

  WifiManager&        _wifi;
  ConfigPoller&       _poller;
  BaseConfig&         _base;
  const EngineLock&   _lock;
  SerialLogger&       _log;
  SdStorage&          _sd;
  const char*         _version;
  Hooks               _hooks;
  GatedWebServer      _server{80, "/api/update"};
  bool                _started = false;
  char*               _logBuf = nullptr;

  // Upload
  bool     _upOk = false;
  bool     _upBegun = false;
  char     _upMsg[64] = "";
  char     _upFrom[16] = "";           // uploader's IP address, for the log
  bool     _upRequest = false;         // the current request has a file part
  bool     _upRefused = false;         // refused and answered in handleUpload()
  size_t   _upSize = 0;
  size_t   _upTotal = 0;   // for the progress bar: X-Size, else the request's Content-Length
  int      _upPct = -1;
  FwInstaller _fw;

  Wait     _wait = Wait::None;         // waiting for a tap on the device, since _waitAt
  uint32_t _waitAt = 0;

  // Log file list and download
  static constexpr int      LOGS_MAX = SdStorage::LOG_LIST_MAX;   // newest files listed
  static constexpr size_t   DL_CHUNK = 4096;       // SD read per piece
  static constexpr uint32_t DL_SLICE_US = 4000;    // at most this long per loop pass
  static constexpr uint32_t DL_IDLE_MS = 20000;    // no progress this long: stopped
  SdStorage::LogInfo* _logList = nullptr;
  int                 _logCount = 0, _stampAt = 0;   // log lengths still to read: stepStamps()
  bool       _dlActive = false;
  NetworkClient _dlClient;
  char       _dlName[16] = "";
  uint32_t   _dlLeft = 0, _dlSize = 0, _dlAt = 0, _dlStart = 0;
  uint8_t    _dlBuf[DL_CHUNK];
  size_t     _dlLen = 0, _dlOff = 0;

  // Factory reset
  bool     _rstWifi = false;
  char     _rstMsg[64] = "";

  // Deferred switch to client mode (after the reply went out)
  uint32_t _clientAt = 0;          // when to switch to / rejoin client mode
  bool     _clientPending = false;  // _clientAt is set (it can be 0 at the millis() wrap)
  uint8_t  _clientFrom = 0;         // Wi-Fi mode when it was asked: changed since = dropped
};
