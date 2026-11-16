// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WebUi.h"
#include <Update.h>
#include <esp32-hal-psram.h>
#include "WebPage.h"

namespace {
constexpr size_t   LOG_CHUNK = 16384;     // per /api/log reply
constexpr uint32_t CLIENT_SWITCH_MS = 800;   // reply first, then drop the AP
const char* HEADERS[] = {"X-Size"};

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
  _server.collectHeaders(HEADERS, 1);
  _server.on("/", HTTP_GET, [this] {
    _server.sendHeader("Cache-Control", "no-cache");
    _server.send_P(200, "text/html", WEB_PAGE);
  });
  _server.on("/api/state", HTTP_GET, [this] { handleState(); });
  _server.on("/api/config", HTTP_POST, [this] { handleConfig(); });
  _server.on("/api/log", HTTP_GET, [this] { handleLog(); });
  _server.on("/api/wifi", HTTP_POST, [this] { handleWifi(); });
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
  if (_clientAt && (int32_t)(millis() - _clientAt) >= 0) {
    _clientAt = 0;
    _wifi.setMode(WifiManager::Mode::Client);
  }
}

void WebUi::sendError(int code, const char* msg) {
  _server.send(code, "text/plain", msg);
}

void WebUi::handleState() {
  String j;
  j.reserve(900);
  j += "{\"fw\":";
  jsonStr(j, _version);
  j += ",\"locked\":";
  j += _lock.locked() ? "true" : "false";
  j += ",\"lockRpm\":";
  j += (int)_lock.rpm();
  if (_hooks.statusExtra) _hooks.statusExtra(j);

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
    ConfigPoller::Settings cur;
    j += ",\"fresh\":";
    j += _poller.settings(s, cur) ? "true" : "false";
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
    j += '}';
  }
  j += "]},\"wifi\":{\"mode\":";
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

void WebUi::handleConfig() {
  if (_lock.locked()) return sendError(423, "Engine turning: settings are blocked");
  ConfigPoller::Settings l, r;
  const bool wl = _server.hasArg("l"), wr = _server.hasArg("r");
  if ((wl && !readSide('l', l)) || (wr && !readSide('r', r))) return sendError(400, "Bad values");
  const char* why = "";
  if (!_poller.write(wl ? &l : nullptr, wr ? &r : nullptr, &why)) return sendError(409, why);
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
  const String ssid = _server.arg("ssid"), pass = _server.arg("pass");
  if (pass.length() > 0 && pass.length() < 8) return sendError(400, "Password needs 8 or more characters");
  if (!_wifi.setClient(ssid.c_str(), pass.c_str())) return sendError(400, "Bad network name or password");
  if (_server.hasArg("client")) _clientAt = millis() + CLIENT_SWITCH_MS;
  _server.send(204);
}

// Streams the .m5fw into the spare OTA slot, like SdFirmwareUpdate.
void WebUi::handleUpload() {
  HTTPUpload& up = _server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      _upOk = false;
      _upBegun = false;
      _upDone = 0;
      _upPct = -1;
      _upSize = strtoul(_server.header("X-Size").c_str(), nullptr, 10);
      if (_lock.locked()) { strcpy(_upMsg, "Engine turning: update blocked"); return; }
      if (!Update.begin(_upSize ? _upSize : UPDATE_SIZE_UNKNOWN)) {
        strcpy(_upMsg, _upSize ? "File too big for the firmware slot" : "Can't start the update");
        return;
      }
      _upBegun = true;
      _upOk = true;
      strcpy(_upMsg, "");
      if (_hooks.installBegin) _hooks.installBegin();
      break;
    }
    case UPLOAD_FILE_WRITE:
      if (!_upOk) return;
      if (_upDone == 0 && (up.currentSize == 0 || up.buf[0] != 0xE9)) {
        strcpy(_upMsg, "Not an ESP32 firmware image");
        _upOk = false;
        Update.abort();
        return;
      }
      if (Update.write(up.buf, up.currentSize) != up.currentSize) {
        strcpy(_upMsg, "Write to flash failed");
        _upOk = false;
        Update.abort();
        return;
      }
      _upDone += up.currentSize;
      if (_upSize && _hooks.installProgress) {
        const int pct = (int)(_upDone * 100 / _upSize);
        if (pct != _upPct) { _upPct = pct; _hooks.installProgress(pct); }
      }
      break;
    case UPLOAD_FILE_END:
      if (!_upOk) return;
      if (!Update.end(true)) {
        strcpy(_upMsg, "Image check failed: running firmware kept");
        _upOk = false;
      }
      break;
    case UPLOAD_FILE_ABORTED:   // connection lost: the server won't call finishUpload()
      if (_upBegun && _upOk) Update.abort();
      strcpy(_upMsg, "Upload aborted");
      _upOk = false;
      if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
      _upBegun = false;
      break;
  }
}

void WebUi::finishUpload() {
  if (!_upOk) {
    if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
    return sendError(_upMsg[0] ? 400 : 500, _upMsg[0] ? _upMsg : "Upload failed");
  }
  _server.send(200, "text/plain", "Installed. Restarting");
  if (_hooks.installEnd) _hooks.installEnd(true, "Installed. Restarting");
  delay(500);
  ESP.restart();
}
