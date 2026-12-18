// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WebUi.h"
#include <Update.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <esp32-hal-psram.h>
#include "FwTrial.h"
#include "FactoryReset.h"
#include "WebPage.h"

namespace {
constexpr size_t   LOG_CHUNK = 16384;     // per /api/log reply
constexpr uint32_t CLIENT_SWITCH_MS = 800;   // reply first, then drop the AP / the old network
// X-IGN-MC: 1 on every POST. A browser sends a custom header on another site's
// request only after a CORS preflight, which this server never answers, so other
// pages open in a browser on the same network can't post to the device (CSRF).
const char* HEADERS[] = {"X-Size", "X-IGN-MC", "Content-Type"};

const char* writeStateName(ConfigPoller::WriteState s) {
  switch (s) {
    case ConfigPoller::WriteState::Writing:   return "writing";
    case ConfigPoller::WriteState::Verifying: return "verifying";
    case ConfigPoller::WriteState::Done:      return "done";
    case ConfigPoller::WriteState::Failed:    return "failed";
    default:                                  return "idle";
  }
}

void jsonStr(String& j, const char* s) {
  j += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') j += '\\';
    if ((uint8_t)*s >= 0x20) j += *s;
  }
  j += '"';
}
}  // namespace

void WebUi::begin() {
  _logBuf = (char*)(psramFound() ? ps_malloc(LOG_CHUNK) : malloc(LOG_CHUNK));
  const size_t listBytes = LOGS_MAX * sizeof(SdStorage::LogInfo);
  _logList = (SdStorage::LogInfo*)(psramFound() ? ps_malloc(listBytes) : malloc(listBytes));
  _server.collectHeaders(HEADERS, sizeof(HEADERS) / sizeof(HEADERS[0]));
  // Every request must name the device as its host (DNS rebinding guard).
  auto guarded = [this](void (WebUi::*h)()) {
    return [this, h] {
      if (!hostOk()) return sendError(403, "Wrong host name");
      (this->*h)();
    };
  };
  _server.on("/", HTTP_GET, guarded(&WebUi::handlePage));
  _server.on("/api/state", HTTP_GET, guarded(&WebUi::handleState));
  _server.on("/api/config", HTTP_POST, guarded(&WebUi::handleConfig));
  _server.on("/api/stored", HTTP_POST, guarded(&WebUi::handleStored));
  _server.on("/api/log", HTTP_GET, guarded(&WebUi::handleLog));
  _server.on("/api/wifi", HTTP_POST, guarded(&WebUi::handleWifi));
  _server.on("/api/display", HTTP_POST, guarded(&WebUi::handleDisplay));
  _server.on("/api/reset", HTTP_POST, guarded(&WebUi::handleReset));
  _server.on("/api/logs", HTTP_GET, guarded(&WebUi::handleLogs));
  _server.on("/api/logfile", HTTP_GET, guarded(&WebUi::handleLogFile));
  _server.on("/api/update", HTTP_POST, [this] { finishUpload(); }, [this] { handleUpload(); });
  _server.onNotFound([this] { sendError(404, "Not found"); });
  _server.begin();
  _started = true;
}

void WebUi::update() {
  if (!_started) {
    if (!_wifi.everOn()) return;
    begin();
  }
  _server.handleClient();
  _server.pumpReplies();
  pumpDownload();
  stepStamps();
  if (_staged) {
    if (_lock.locked())                          cancelInstall("Engine turning: update cancelled");
    else if (millis() - _stagedAt >= STAGE_MS)   cancelInstall("Not confirmed on the device in time");
  }
  if (_rstWait) {
    if (_lock.locked())                      cancelReset("Engine turning: reset cancelled");
    else if (millis() - _rstAt >= RESET_MS)  cancelReset("Not confirmed on the device in time");
  }
  if (_clientPending && (int32_t)(millis() - _clientAt) >= 0) {
    _clientPending = false;
    // Dropped if the mode was changed on the device meanwhile (its choice wins).
    if ((uint8_t)_wifi.mode() == _clientFrom) {
      if (_wifi.mode() == WifiManager::Mode::Client) _wifi.rejoin();   // new network saved in client mode
      else _wifi.setMode(WifiManager::Mode::Client);
    }
  }
}

bool WebUi::fromPage() { return _server.header("X-IGN-MC") == "1"; }

// The Host header must be the device: its address, or the mDNS name. A page
// that re-points its own DNS name at the device (DNS rebinding) would otherwise
// count as the same origin and could send X-IGN-MC. No Host at all (very old
// HTTP clients, not browsers) is let through.
bool WebUi::hostOk() {
  String h = _server.hostHeader();
  const int colon = h.indexOf(':');
  if (colon >= 0) h = h.substring(0, colon);
  h.toLowerCase();
  if (h.endsWith(".")) h.remove(h.length() - 1);
  if (h.length() == 0) return true;
  const String name = WifiManager::hostName();
  return h == _wifi.ip().toString() || h == name + ".local" || h == name;
}

void WebUi::handlePage() {
  _server.sendHeader("Cache-Control", "no-cache");
  _server.send_P(200, "text/html", WEB_PAGE);
}

// Refuses an upload at its start or first block: answers at once and drops the
// connection, so the server doesn't read the rest of the file inside loop().
void WebUi::refuseUpload(const char* why) {
  snprintf(_upMsg, sizeof(_upMsg), "%s", why);
  if (_upBegun) Update.abort();
  if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
  _upOk = false;
  _upBegun = false;
  _upRefused = true;
  _log.record("FW", "Web upload from %s refused: %s", _upFrom, why);
  _server.send(400, "text/plain", _upMsg);
  _server.client().stop();
}

void WebUi::sendError(int code, const char* msg) {
  _server.send(code, "text/plain", msg);
}

void WebUi::handleState() {
  String j;
  j.reserve(1200);
  j += "{\"fw\":";
  jsonStr(j, _version);
  j += ",\"locked\":";
  j += _lock.locked() ? "true" : "false";
  j += ",\"lockRpm\":";
  j += (int)_lock.rpm();
  // Why: "turning" (tach / stream above lockRpm) or "unknown" (Hybrid / no tach wires,
  // not yet known stopped); "ovr" = "Engine is stopped" tapped on the device.
  j += ",\"lockWhy\":";
  j += _lock.turning() ? "\"turning\"" : _lock.locked() ? "\"unknown\"" : "\"\"";
  j += ",\"ovr\":";
  j += _lock.overridden() ? "true" : "false";
  if (_hooks.statusExtra) _hooks.statusExtra(j);
  // Configuration card: "disp":{coil,vm,vr,rs,rc,bmin}, "rst":{wait,msg}
  const DisplaySettings::Values& d = DisplaySettings::get();
  j += ",\"disp\":{\"coil\":";
  j += d.coilAllRpm ? 1 : 0;
  j += ",\"vm\":";
  j += (int)d.volt;
  j += ",\"vr\":";
  j += (int)d.voltRpm;
  j += ",\"rs\":";
  j += (int)d.rpmSrc;
  j += ",\"rc\":";
  j += (int)d.cutRpm;
  if (_hooks.lowestBrightness) {
    j += ",\"bmin\":";
    j += _hooks.lowestBrightness();
  }
  j += "},\"rst\":{\"wait\":";
  j += _rstWait ? "true" : "false";
  j += ",\"msg\":";
  jsonStr(j, _rstMsg);
  j += "}";

  j += ",\"cfg\":{\"on\":";
  j += _poller.running() ? "true" : "false";
  j += ",\"w\":\"";
  j += writeStateName(_poller.writeState());
  j += "\",\"msg\":";
  jsonStr(j, _poller.writeMessage());
  j += ",\"sides\":[";
  static constexpr const char* KEY[ConfigPoller::FIELDS] = {"c", "n", "m", "d", "t", "p", "u", "l"};
  for (int s = 0; s < 2; s++) {
    if (s) j += ',';
    j += "{\"live\":";
    j += _poller.live(s) ? "true" : "false";
    j += ",\"fresh\":";
    j += _poller.writable(s) ? "true" : "false";
    for (int f = 0; f < ConfigPoller::FIELDS; f++) {
      j += ",\"";
      j += KEY[f];
      j += "\":";
      // The firmware rev is kept once read; the other values only while the side answers.
      const bool keep = f == ConfigPoller::FW;
      if ((!keep && !_poller.live(s)) || !_poller.have(s, (ConfigPoller::Field)f)) { j += "null"; continue; }
      const uint8_t v = _poller.raw(s, (ConfigPoller::Field)f);
      if (f == ConfigPoller::SHIFT)     j += (int)Emag::shiftSteps(v);
      else if (f == ConfigPoller::PROP) j += String(Emag::propAngleDeg(v), 1);
      else                              j += (int)v;
    }
    // Stored check: were IGN-MC's last written values still there after power-up?
    // w = the written values (as above), x = the keys that differed at the check.
    static constexpr const char* RES[] = {"none", "wait", "same", "differs", "written"};
    j += ",\"st\":{\"r\":\"";
    j += RES[(int)_stored.result(s)];
    j += "\",\"n\":";
    j += (int)_stored.writeNo(s);
    j += ",\"t\":";
    j += _stored.writeTime(s);
    j += ",\"fw\":";
    jsonStr(j, _stored.writeFw(s));
    j += ",\"k\":";
    j += _stored.accepted(s) ? 1 : 0;
    if (_stored.writeNo(s)) {
      const StoredCheck::Values& w = _stored.written(s);
      j += ",\"w\":{\"c\":" + String((int)w.shift) + ",\"n\":" + String(w.maxAdv) + ",\"m\":" +
           String(w.maxRpm) + ",\"d\":" + String(w.delay) + ",\"t\":" + String(w.ppr) + ",\"l\":" +
           String(w.led) + "}";
    }
    j += ",\"x\":[";
    bool first = true;
    for (int f = 0; f < ConfigPoller::FIELDS; f++) {
      if (!((_stored.diffMask(s) >> f) & 1)) continue;
      if (!first) j += ',';
      first = false;
      j += '"';
      j += KEY[f];
      j += '"';
    }
    j += "]}}";
  }
  j += "]},\"upd\":{\"wait\":";
  j += _staged ? "true" : "false";
  j += ",\"ver\":";
  jsonStr(j, _img.version());
  j += ",\"msg\":";
  jsonStr(j, _upMsg);
  j += "},\"wifi\":{\"mode\":";
  j += (int)_wifi.mode();
  j += ",\"ssid\":";
  jsonStr(j, _wifi.clientSsid());
  j += "}}";
  _server.sendHeader("Cache-Control", "no-cache");
  _server.send(200, "application/json", j);
}

bool WebUi::readSide(char prefix, ConfigPoller::Settings& s) {
  char k[3] = {prefix, 0, 0};
  auto get = [&](char c, long& out) {
    k[1] = c;
    String a = _server.arg(k);
    if (a.length() == 0) return false;
    char* end;
    out = strtol(a.c_str(), &end, 10);
    return *end == 0;
  };
  long c, n, m, d, t;
  if (!get('c', c) || !get('n', n) || !get('m', m) || !get('d', d) || !get('t', t)) return false;
  if (c < -128 || c > 127 || n < 0 || n > 255 || m < 0 || m > 255 || d < 0 || d > 255 || t < 0 || t > 255)
    return false;
  s = {(int8_t)c, (uint8_t)n, (uint8_t)m, (uint8_t)d, (uint8_t)t};
  return true;
}

// Settings writes need the engine known stopped right now (Hybrid / no tach wires:
// a stream check from the last few seconds, or "Engine is stopped" tapped).
bool WebUi::settingsRefused() {
  if (!_lock.settingsLocked()) return false;
  sendError(423, _lock.turning() ? "Engine turning: settings are blocked"
                                 : "Engine state not known yet: open the Config page on the device");
  return true;
}

void WebUi::handleConfig() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (settingsRefused()) return;
  ConfigPoller::Settings l, r;
  const bool wl = _server.hasArg("l"), wr = _server.hasArg("r");
  if ((wl && !readSide('l', l)) || (wr && !readSide('r', r))) return sendError(400, "Bad values");
  const char* why = "";
  _stored.setWriteTime(_server.hasArg("time") ? strtoul(_server.arg("time").c_str(), nullptr, 10) : 0);
  if (!_poller.write(wl ? &l : nullptr, wr ? &r : nullptr, &why)) return sendError(409, why);
  _server.send(204);
}

// Accept (the values read now become the reference) or forget (no reference) one
// side's stored-check record, after a deliberate change made with another tool.
void WebUi::handleStored() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (settingsRefused()) return;
  const String side = _server.arg("side"), act = _server.arg("act");
  if ((side != "0" && side != "1") || (act != "accept" && act != "forget")) return sendError(400, "Bad request");
  if (!_poller.running()) return sendError(409, "Open the Config page on the device first");
  const int s = side.toInt();
  const char* why = "";
  const bool ok = act == "accept"
      ? _stored.accept(s, _server.hasArg("time") ? strtoul(_server.arg("time").c_str(), nullptr, 10) : 0, &why)
      : _stored.forget(s, &why);
  if (!ok) return sendError(409, why);
  _server.send(204);
}

void WebUi::handleLog() {
  uint32_t from = _server.hasArg("from") ? strtoul(_server.arg("from").c_str(), nullptr, 10) : 0;
  size_t n = _logBuf ? _log.readRing(from, _logBuf, LOG_CHUNK) : 0;
  _server.sendHeader("X-Next", String(from));
  _server.sendHeader("Cache-Control", "no-cache");
  _server.setContentLength(n);
  _server.send(200, "text/plain", "");
  if (n) _server.sendContent(_logBuf, n);
}

void WebUi::handleWifi() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (_lock.locked()) return sendError(423, "Engine turning: Wi-Fi settings are blocked");
  if (_server.hasArg("forget")) {   // AP only: in client mode it would cut this page's link
    if (_wifi.mode() == WifiManager::Mode::Client) return sendError(409, "Switch to AP first");
    if (!_wifi.clientConfigured()) return sendError(409, "No network saved");
    _wifi.forgetClient();
    return _server.send(204);
  }
  const String ssid = _server.arg("ssid"), pass = _server.arg("pass");
  if (pass.length() > 0 && pass.length() < 8) return sendError(400, "Password needs 8 or more characters");
  // In client mode the new network is joined after the reply (the link to this page drops).
  const bool client = _wifi.mode() == WifiManager::Mode::Client;
  if (!_wifi.setClient(ssid.c_str(), pass.c_str(), !client)) return sendError(400, "Bad network name or password");
  if (client || _server.hasArg("client")) {
    _clientAt = millis() + CLIENT_SWITCH_MS;
    _clientPending = true;
    _clientFrom = (uint8_t)_wifi.mode();
  }
  _server.send(204);
}

// E-Mag page options (Configuration card). Allowed with the engine running (user's
// choice): they only change how the E-Mag page draws; the NVS write is like the
// Brightness page's.
void WebUi::handleDisplay() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  DisplaySettings::Values v;
  v.coilAllRpm = _server.arg("coil") == "1";
  v.volt = (DisplaySettings::Volt)_server.arg("vm").toInt();
  v.voltRpm = (uint16_t)_server.arg("vr").toInt();
  // rs missing (a page loaded before this option existed): keep the current source
  v.rpmSrc = _server.hasArg("rs") ? (DisplaySettings::RpmSrc)_server.arg("rs").toInt()
                                  : DisplaySettings::get().rpmSrc;
  // rc missing (an older page): keep the cutover
  v.cutRpm = _server.hasArg("rc") ? (uint16_t)_server.arg("rc").toInt() : DisplaySettings::get().cutRpm;
  // bmin missing (a page loaded before this option existed): keep the lowest brightness
  const bool hasLowest = _server.hasArg("bmin") && _hooks.setLowestBrightness;
  const int lowest = hasLowest ? _server.arg("bmin").toInt() : -1;
  if (!_server.hasArg("vm") || !_server.hasArg("vr") || !DisplaySettings::check(v)
      || (hasLowest && !_hooks.setLowestBrightness(lowest)))
    return sendError(400, "Values out of range");
  DisplaySettings::set(v);
  char volt[24];
  if (v.volt == DisplaySettings::Volt::Below) snprintf(volt, sizeof(volt), "below %u rpm", v.voltRpm);
  else snprintf(volt, sizeof(volt), "%s", v.volt == DisplaySettings::Volt::Always ? "always" : "never");
  char low[32] = "";
  if (hasLowest) snprintf(low, sizeof(low), ", lowest brightness %d %%", lowest);
  char src[48];
  if (v.rpmSrc == DisplaySettings::RpmSrc::Hybrid)
    snprintf(src, sizeof(src), "hybrid (ignition data below %u rpm)", v.cutRpm);
  else snprintf(src, sizeof(src), "%s", v.rpmSrc == DisplaySettings::RpmSrc::Stream
                                          ? "ignition data (no tach wires)" : "tach pulses");
  _log.console("Display options set on the web page: coil bars %s, voltage row %s, rpm from %s%s",
               v.coilAllRpm ? "at all rpm" : "hidden above 2000 rpm", volt, src, low);
  _server.send(204);
}

// Factory reset: only asks the device; nothing changes until someone taps Reset there.
void WebUi::handleReset() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (_lock.locked()) return sendError(423, "Engine turning: reset is blocked");
  if (_rstWait) return sendError(409, "A reset is already waiting on the device");
  if (_staged) return sendError(409, "A firmware update is waiting on the device");
  _rstWifi = _server.arg("wifi") == "1";
  _rstWait = true;
  _rstAt = millis();
  _rstMsg[0] = 0;
  snprintf(_rstFrom, sizeof(_rstFrom), "%s", _server.client().remoteIP().toString().c_str());
  _log.record("FW", "Factory reset%s asked from %s: waiting for the device", _rstWifi ? " with Wi-Fi" : "", _rstFrom);
  if (_hooks.resetAsk) _hooks.resetAsk(_rstWifi);
  _server.send(204);
}

void WebUi::confirmReset() {
  if (!_rstWait) return;
  _rstWait = false;
  _log.record("FW", "Factory reset%s confirmed on the device: restarting", _rstWifi ? " with Wi-Fi" : "");
  _log.flushSd();
  FactoryReset::run(_rstWifi);
  delay(200);   // the log line out over USB
  ESP.restart();
}

void WebUi::cancelReset(const char* why) {
  if (!_rstWait) return;
  _rstWait = false;
  snprintf(_rstMsg, sizeof(_rstMsg), "%s", why);
  _log.record("FW", "Factory reset not done: %s", why);
  if (_hooks.resetEnd) _hooks.resetEnd(_rstMsg);
}

// Streams the .m5fw into the spare OTA slot, like SdFirmwareUpdate.
void WebUi::handleUpload() {
  // The server also calls this for a POST with a plain (non-multipart) body, in
  // its "raw" mode, where there is no upload object: upload() would crash.
  // Such a request has no file part; finishUpload() refuses it.
  String type = _server.header("Content-Type");
  type.toLowerCase();
  if (!type.startsWith("multipart/form-data")) return;
  HTTPUpload& up = _server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      // An Update still open and not staged (a second file part in the same request): refuse
      // and abort it now. Resetting _upBegun below would leave it busy until a restart.
      // (_upOk is true only while an Update is open and good: cleared on every refusal,
      // failure, cancel and confirm.)
      if (_upOk && !_staged) return refuseUpload("One firmware file per upload");
      snprintf(_upFrom, sizeof(_upFrom), "%s", _server.client().remoteIP().toString().c_str());
      _upRequest = true;        // this request has a file part (finishUpload checks it)
      _upRefused = false;
      _upOk = false;
      _upBegun = false;
      if (_staged) return refuseUpload("Another update is waiting on the device");   // leave it alone
      if (_rstWait) return refuseUpload("A factory reset is waiting on the device");
      _upDone = 0;
      _upPct = -1;
      _upSize = strtoul(_server.header("X-Size").c_str(), nullptr, 10);
      // Without X-Size (curl and other clients) the progress follows Content-Length, which
      // includes the multipart wrapping (a few hundred bytes): the bar ends just short of full.
      _upTotal = _upSize ? _upSize : (size_t)max(0, _server.clientContentLength());
      _img.reset();
      if (!hostOk())      return refuseUpload("Wrong host name");
      if (!fromPage())    return refuseUpload("Missing X-IGN-MC header");
      if (_lock.locked()) return refuseUpload("Engine turning: update blocked");
      _upOk = true;             // the update itself starts once the header passed (first chunk)
      strcpy(_upMsg, "");
      break;
    }
    case UPLOAD_FILE_WRITE:
      if (!_upOk) return;
      if (_hooks.tick) _hooks.tick();   // loop() doesn't run during the upload
      if (_lock.locked()) return refuseUpload("Engine turning: update stopped");
      if (!_upBegun) {
        // First chunk: image magic and chip id (header bytes 12..13) before anything is
        // touched. Only then is a firmware on trial confirmed (the IDF refuses an install
        // while it is pending) and the spare slot erased: a wrong file leaves both alone.
        // The server fills its upload buffer (1436 bytes) before the first chunk, so the
        // 16 header bytes are all in it unless the file is shorter.
        if (up.currentSize < sizeof(_upHead) || up.buf[0] != 0xE9)
          return refuseUpload("Not an ESP32 firmware image");
        memcpy(_upHead, up.buf, sizeof(_upHead));
        const int chip = FwImage::chipId(_upHead, sizeof(_upHead));
        if (chip != CONFIG_IDF_FIRMWARE_CHIP_ID) {
          char why[64];
          snprintf(why, sizeof(why), "Firmware for another board (%s, this one is %s)",
                   FwImage::chipName(chip), FwImage::chipName(CONFIG_IDF_FIRMWARE_CHIP_ID));
          return refuseUpload(why);
        }
        FwTrial::confirm();
        if (!Update.begin(_upSize ? _upSize : UPDATE_SIZE_UNKNOWN))
          return refuseUpload(_upSize ? "File too big for the firmware slot" : "Can't start the update");
        _upBegun = true;
        _log.record("FW", "Web upload from %s started (%u KB), running %s", _upFrom,
                    (unsigned)((_upTotal + 512) / 1024), _version);
        if (_hooks.installBegin) _hooks.installBegin();
      }
      _img.feed(up.buf, up.currentSize);
      if (Update.write(up.buf, up.currentSize) != up.currentSize)
        return refuseUpload("Write to flash failed");
      _upDone += up.currentSize;
      if (_upTotal && _hooks.installProgress) {
        const int pct = (int)(_upDone * 100 / _upTotal);
        if (pct != _upPct) { _upPct = pct; _hooks.installProgress(pct); }
      }
      break;
    case UPLOAD_FILE_END:
      if (!_upOk) return;
      if (!_img.found()) {
        strcpy(_upMsg, "Not an IGN-MC firmware");
        _upOk = false;
        Update.abort();
      }
      break;   // Update.end() only once confirmed on the device
    case UPLOAD_FILE_ABORTED:   // connection lost: the server won't call finishUpload()
      if (_upRefused) return;   // we dropped it (refuseUpload), already answered and logged
      if (_staged) return;      // a second upload doesn't touch the waiting one
      if (_upBegun && _upOk) Update.abort();
      strcpy(_upMsg, "Upload aborted");
      _upOk = false;
      _log.record("FW", "Web upload from %s aborted (connection lost)", _upFrom);
      if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
      _upBegun = false;
      break;
  }
}

void WebUi::finishUpload() {
  // Only a request whose file part went through handleUpload() counts: the
  // upload state is per request, so a POST without a file can't act on an old one.
  const bool request = _upRequest;
  _upRequest = false;
  if (_upRefused) { _upRefused = false; return; }   // answered in refuseUpload()
  if (!hostOk()) return sendError(403, "Wrong host name");
  if (!request) return sendError(400, "No firmware file in the request");
  if (!_upOk) {
    _log.record("FW", "Web upload from %s refused: %s", _upFrom, _upMsg[0] ? _upMsg : "upload failed");
    if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
    return sendError(_upMsg[0] ? 400 : 500, _upMsg[0] ? _upMsg : "Upload failed");
  }
  // Written to the spare slot; nothing switches until someone confirms on the device.
  _staged = true;
  _stagedAt = millis();
  snprintf(_upMsg, sizeof(_upMsg), "Uploaded %s: confirm the install on the device", _img.version());
  _server.send(202, "text/plain", _upMsg);
  _log.record("FW", "Web upload from %s: %s (%u KB) in the spare slot, waiting for Install on the device",
              _upFrom, _img.version(), (unsigned)((_upDone + 512) / 1024));
  if (_hooks.installAsk) _hooks.installAsk(_img.version(), _upDone);
}

void WebUi::confirmInstall() {
  if (!_staged) return;
  _staged = false;
  if (_lock.locked()) return cancelInstall("Engine turning: update cancelled");
  _log.record("FW", "Web install of %s confirmed on the device", _img.version());
  _upOk = false;                 // this upload is used up, whatever happens next
  if (!Update.end(true)) {
    strcpy(_upMsg, "Image check failed: running firmware kept");
    _log.record("FW", "Web install of %s failed: image check failed, %s kept", _img.version(), _version);
    if (_hooks.installEnd) _hooks.installEnd(false, _upMsg);
    return;
  }
  FwTrial::installed(_img.version());
  strcpy(_upMsg, "Installed. Restarting");
  _log.record("FW", "Installed %s (was %s), restarting", _img.version(), _version);
  if (_hooks.installEnd) _hooks.installEnd(true, _upMsg);
  delay(500);   // no more requests: an upload now would erase the slot just switched to
  ESP.restart();
}

void WebUi::cancelInstall(const char* why) {
  _staged = false;
  _upOk = false;
  Update.abort();
  snprintf(_upMsg, sizeof(_upMsg), "%s", why);
  _log.record("FW", "Web install of %s not done: %s", _img.version(), why);
  if (_hooks.installEnd) _hooks.installEnd(false, _upMsg);
}

// ---------------------------------------------------------------------------
// Log files on the SD card

void WebUi::handleLogs() {
  if (_lock.locked()) return sendError(423, "Engine turning: log files are blocked");
  if (!_logList) return sendError(500, "Out of memory");
  // A card pulled while nothing was open still counts as mounted: ask it first (CID read),
  // so the list says "No SD card" and not the old card's size with no files.
  if (_sd.mounted()) _sd.checkPresent();
  if (!_sd.mounted()) _sd.mount();   // no card: a quick probe, no 2 s wait
  char info[32];
  _sd.info(info, sizeof(info));
  const int n = _sd.listLogs(_logList, LOGS_MAX);
  _logCount = n;
  _stampAt = 0;
  String j;
  j.reserve(120 + n * 48);
  j += "{\"sd\":";
  jsonStr(j, info);
  j += ",\"cur\":";
  jsonStr(j, _log.fileName());
  j += ",\"busy\":";
  j += _dlActive ? "true" : "false";
  j += ",\"files\":[";
  char b[64];
  for (int i = 0; i < n; i++) {
    snprintf(b, sizeof(b), "%s{\"n\":\"%s\",\"s\":%lu,\"t\":%.0f}", i ? "," : "", _logList[i].name,
             (unsigned long)_logList[i].size, _logList[i].seconds);
    j += b;
  }
  j += "]}";
  _server.sendHeader("Cache-Control", "no-cache");
  _server.send(200, "application/json", j);
}

// After a list: one file from the card per call, newest first. Stops while the engine
// turns; the next list starts over with what is still missing.
void WebUi::stepStamps() {
  if (_stampAt >= _logCount || _lock.locked()) return;
  while (_stampAt < _logCount)
    if (_sd.readStamp(_logList[_stampAt++])) return;
}

void WebUi::handleLogFile() {
  if (_lock.locked()) return sendError(423, "Engine turning: downloads are blocked");
  if (_dlActive) return sendError(503, "Another download is running");
  const String name = _server.arg("n");
  if (!SdStorage::isLogName(name.c_str())) return sendError(400, "Not a log file name");
  if (!_sd.mounted()) _sd.mount();
  uint32_t size = 0;
  if (!_sd.openDownload(name.c_str(), &size)) return sendError(404, "No such log file");
  snprintf(_dlName, sizeof(_dlName), "%s", name.c_str());
  _server.sendHeader("Content-Disposition", String("attachment; filename=\"") + _dlName + "\"");
  _server.sendHeader("Cache-Control", "no-cache");
  _server.setContentLength(size);
  _server.send(200, "text/plain", "");   // headers only; the body follows from pumpDownload()
  _dlClient = _server.client();          // keeps the connection after the server lets go of it
  _dlSize = _dlLeft = size;
  _dlLen = _dlOff = 0;
  _dlAt = _dlStart = millis();
  _dlActive = true;
}

// Every loop: a few KB of the running download, for at most DL_SLICE_US, never waiting on
// the network (a full socket buffer = try again next pass).
void WebUi::pumpDownload() {
  if (!_dlActive) return;
  // Done before the connection check: a client that got every byte may close at once.
  if (_dlLeft == 0 && _dlOff == _dlLen) return endDownload(nullptr);
  if (_lock.locked()) return endDownload("engine turning");
  if (!_dlClient.connected()) return endDownload("connection closed");
  if (_server.sending(_dlClient)) return;   // its headers aren't out yet
  const uint32_t t0 = micros();
  while (micros() - t0 < DL_SLICE_US) {
    if (_dlOff == _dlLen) {
      if (_dlLeft == 0) return endDownload(nullptr);
      const int n = _sd.readDownload(_dlBuf, _dlLeft < DL_CHUNK ? _dlLeft : DL_CHUNK);
      if (n <= 0) return endDownload("SD read error");
      _dlLen = n;
      _dlOff = 0;
      _dlLeft -= n;
    }
    const int r = send(_dlClient.fd(), _dlBuf + _dlOff, _dlLen - _dlOff, MSG_DONTWAIT);
    if (r > 0) { _dlOff += r; _dlAt = millis(); continue; }
    if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return endDownload("send failed");
    break;   // the socket's buffer is full
  }
  if (millis() - _dlAt > DL_IDLE_MS) endDownload("no progress for 20 s");
}

void WebUi::endDownload(const char* why) {
  _sd.closeDownload();
  _dlClient.stop();   // sent data still goes out, then the connection closes
  _dlActive = false;
  const uint32_t ms = millis() - _dlStart;
  if (why) _log.console("Web download %s stopped after %lu of %lu KB: %s", _dlName,
                        (unsigned long)((_dlSize - _dlLeft) / 1024), (unsigned long)(_dlSize / 1024), why);
  else     _log.console("Web download %s, %lu KB in %.1f s", _dlName,
                        (unsigned long)(_dlSize / 1024), ms / 1000.0f);
}
