// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WebUi.h"
#include <lwip/sockets.h>
#include <errno.h>
#include <esp32-hal-psram.h>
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
  _server.on("/api/base", HTTP_POST, guarded(&WebUi::handleBase));
  _server.on("/api/log", HTTP_GET, guarded(&WebUi::handleLog));
  _server.on("/api/wifi", HTTP_POST, guarded(&WebUi::handleWifi));
  _server.on("/api/display", HTTP_POST, guarded(&WebUi::handleDisplay));
  _server.on("/api/presets", HTTP_POST, guarded(&WebUi::handlePresets));
  _server.on("/api/reset", HTTP_POST, guarded(&WebUi::handleReset));
  _server.on("/api/status", HTTP_POST, guarded(&WebUi::handleStatus));
  _server.on("/api/dimmer", HTTP_POST, guarded(&WebUi::handleDimmer));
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
  // Per request (one per call): a refused upload may end without finishUpload().
  _upRequest = _upRefused = false;
  _server.handleClient();
  _server.pumpReplies();
  pumpDownload();
  stepStamps();
  if (waiting()) {
    if (_lock.locked()) cancel(_wait == Wait::Reset ? "Engine turning: reset cancelled" : "Engine turning: update cancelled");
    else if (millis() - _waitAt >= WAIT_MS) cancel("Not confirmed on the device in time");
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
  if (_upBegun) _fw.abort();   // this request's own, not one that waits for the device
  if (_upBegun && _hooks.installEnd) _hooks.installEnd(false, _upMsg);
  _upOk = false;
  _upBegun = false;
  _upRefused = true;
  _log.record("FW", "Web upload from %s refused: %s", _upFrom, why);
  // Not _server.send(): inside the upload the server still holds the last reply's headers
  // (a second, wrong Content-Length; browsers then drop the answer).
  char out[256];
  const int n = snprintf(out, sizeof(out), "HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain\r\n"
                         "Content-Length: %u\r\nConnection: close\r\n\r\n%s", (unsigned)strlen(_upMsg), _upMsg);
  _server.client().write((const uint8_t*)out, min(n, (int)sizeof(out) - 1));
  _server.client().stop();
}

void WebUi::sendError(int code, const char* msg) {
  _server.send(code, "text/plain", msg);
}

void WebUi::handleState() {
  String j;
  j.reserve(1500);
  j += "{\"fw\":";
  jsonStr(j, _version);
  j += ",\"locked\":";
  j += _lock.locked() ? "true" : "false";
  j += ",\"lockRpm\":";
  j += (int)_lock.rpm();
  if (_hooks.statusExtra) _hooks.statusExtra(j);
  // Configuration card: "disp":{coil,vm,vr,rs,so,rc,fit,bmin}, "rst":{wait,msg}
  const DisplaySettings::Values& d = DisplaySettings::get();
  j += ",\"disp\":{\"coil\":";
  j += d.coilAllRpm ? 1 : 0;
  j += ",\"vm\":";
  j += (int)d.volt;
  j += ",\"vr\":";
  j += (int)d.voltRpm;
  j += ",\"rs\":";
  j += (int)d.rpmSrc;
  j += ",\"so\":";
  j += (int)d.status;
  j += ",\"rc\":";
  j += (int)d.cutRpm;
  j += ",\"fit\":";
  j += (int)d.fitted;
  if (_hooks.lowestBrightness) {
    j += ",\"bmin\":";
    j += _hooks.lowestBrightness();
  }
  j += "},\"rst\":{\"wait\":";
  j += _wait == Wait::Reset ? "true" : "false";
  j += ",\"msg\":";
  jsonStr(j, _rstMsg);
  j += "}";

  // BASE (null = none stored) and the timing presets: ok = it fits BASE, nr = one may run unseen
  auto settingsJson = [&](const BaseConfig::Values& v) {
    j += "{\"c\":" + String((int)v.s.shift) + ",\"n\":" + String(v.s.maxAdv) + ",\"m\":" + String(v.s.maxRpm) +
         ",\"d\":" + String(v.s.delay) + ",\"t\":" + String(v.s.ppr) + ",\"l\":" + String(v.led) + "}";
  };
  j += ",\"base\":";
  if (_base.have()) settingsJson(_base.base()); else j += "null";
  j += ",\"tp\":{\"on\":" + String(_base.enabled() ? 1 : 0) + ",\"nr\":" + String(_base.mayRunPreset() ? 1 : 0) +
       ",\"max\":" + String(PresetSwitch::MAX_DIFF) + ",\"p\":[";
  for (int i = 0; i < 2; i++) {
    const BaseConfig::Preset& p = _base.preset(i);
    if (i) j += ',';
    if (!p.used) { j += "null"; continue; }
    j += "{\"name\":";
    jsonStr(j, p.name);
    j += ",\"n\":" + String(p.timing.maxAdv) + ",\"c\":" + String((int)p.timing.shift) + ",\"k\":" + String(p.color) +
         ",\"ok\":" + String(_base.usable(i) ? 1 : 0) + "}";
  }
  j += "]}";

  j += ",\"cfg\":{\"wn\":";
  j += _poller.writeCount();
  j += ",\"bn\":";
  j += (int)_base.number();
  j += ",\"tw\":";   // sides to write BASE to, eq = both the same and complete
  j += (int)_base.toWrite();
  j += ",\"eq\":";
  j += _base.sidesEqual() ? "true" : "false";
  j += ",\"on\":";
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
    const char* why = "";
    const bool fresh = _base.canTake(s, &why);
    j += fresh ? "true" : "false";   // could become BASE
    j += ",\"no\":";   // all read, but it can't: why
    j += fresh || !_poller.complete(s) ? String("null") : "\"" + String(why) + "\"";
    j += ",\"ts\":";   // a write of this side failed: not stored (yet)
    j += _poller.toStore(s) ? "true" : "false";
    j += ",\"un\":";   // not read since BASE was changed
    j += _base.unread(s) ? "true" : "false";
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
    // What it runs, compared with BASE and the presets; x = the keys that aren't BASE's.
    static constexpr const char* RUN[] = {"base", "p1", "p2", "other", "none"};
    j += ",\"run\":\"";
    j += RUN[(int)_base.run(s)];
    j += "\",\"x\":[";
    bool first = true;
    for (int f = 0; f < ConfigPoller::FIELDS; f++) {
      if (!(_base.diffMask(s) >> f & 1)) continue;
      if (!first) j += ',';
      first = false;
      j += '"';
      j += KEY[f];
      j += '"';
    }
    j += "]}";
  }
  j += "]},\"upd\":{\"wait\":";
  j += _wait == Wait::Install ? "true" : "false";
  j += ",\"ver\":";
  jsonStr(j, _fw.version());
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

// The settings that were sent; given: which (the rest is filled in by BaseConfig::set()).
bool WebUi::readSettings(ConfigPoller::Settings& s, uint8_t& given) {
  auto get = [&](const char* k, long& out) {
    String a = _server.arg(k);
    if (a.length() == 0) return false;
    char* end;
    out = strtol(a.c_str(), &end, 10);
    return *end == 0;
  };
  long c = 0, n = 0, m = 0, d = 0, t = 0;
  given = 0;
  auto field = [&](const char* k, long& out, int f) {
    if (!_server.hasArg(k)) return true;
    given |= 1 << f;
    return get(k, out);
  };
  if (!field("c", c, ConfigPoller::SHIFT) || !field("n", n, ConfigPoller::MAX_ADV) || !field("m", m, ConfigPoller::MAX_RPM) ||
      !field("d", d, ConfigPoller::DELAY) || !field("t", t, ConfigPoller::PPR) || !given) return false;
  if (c < -128 || c > 127 || n < 0 || n > 255 || m < 0 || m > 255 || d < 0 || d > 255 || t < 0 || t > 255)
    return false;
  s = {(int8_t)c, (uint8_t)n, (uint8_t)m, (uint8_t)d, (uint8_t)t};
  return true;
}

bool WebUi::settingsRefused() {
  if (!_lock.locked()) return false;
  sendError(423, "Engine turning: settings are blocked");
  return true;
}

// Everything that changes BASE, or an ignition to match it.
void WebUi::handleBase() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (settingsRefused()) return;
  // Confirming those restarts the unit, maybe in the middle of the write.
  if (waiting()) return sendError(409, waitingText());
  if (!_poller.running()) return sendError(409, "Open the Config page on the device first");
  const String act = _server.arg("act");
  const char* why = "";
  if (act == "back") {
    if (!_base.backToBase(&why)) return sendError(409, why);
    return _server.send(200, "text/plain", String(_poller.writeCount()));
  }
  // The page's BASE is an older one (another browser, or the unit's own button).
  if (_server.hasArg("bn") && strtoul(_server.arg("bn").c_str(), nullptr, 10) != _base.number())
    return sendError(409, "BASE was changed meanwhile: check the values and try again");
  if (act == "take") {
    const String side = _server.arg("side");
    if (side != "0" && side != "1") return sendError(400, "Bad request");
    if (!_base.take(side.toInt(), &why)) return sendError(409, why);
    return _server.send(204);
  }
  uint8_t sides = 0;
  if (act == "save") {
    ConfigPoller::Settings s;
    uint8_t given;
    if (!readSettings(s, given)) return sendError(400, "Bad values");
    for (int i = 0; i < 2; i++) if (_poller.live(i)) sides |= 1 << i;
    if (!sides) return sendError(409, "No answer from the ignitions");
    // The user was asked about these sides: not more, not fewer.
    if (_server.hasArg("sides") && _server.arg("sides").toInt() != sides)
      return sendError(409, "An ignition stopped or started answering: try again");
    if (!_base.set(s, &why, given)) return sendError(409, why);   // stored first: an unfinished write then shows
  } else if (act == "write") {
    const long n = _server.arg("sides").toInt();
    if (n < 1 || n > 3) return sendError(400, "Bad request");
    sides = (uint8_t)n;
  } else {
    return sendError(400, "Nothing to do");
  }
  if (!_base.write(sides, &why)) return sendError(409, why);
  _server.send(200, "text/plain", String(_poller.writeCount()));   // cfg.wn of this write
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

// E-Mag page options (Configuration card). Allowed with the engine running:
// they only change how the E-Mag page draws; the NVS write is like the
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
  // so missing (older page): keep the discrete alert output setting
  v.status = _server.hasArg("so") ? (DisplaySettings::Status)_server.arg("so").toInt() : DisplaySettings::get().status;
  // rc missing (an older page): keep the cutover
  v.cutRpm = _server.hasArg("rc") ? (uint16_t)_server.arg("rc").toInt() : DisplaySettings::get().cutRpm;
  // fit missing (an older page): keep the ignitions fitted
  const uint8_t was = DisplaySettings::get().fitted;
  const long fit = _server.hasArg("fit") ? _server.arg("fit").toInt() : was;
  v.fitted = fit < 0 || fit > 3 ? 0 : (uint8_t)fit;   // 0 = refused below
  if (v.fitted != was && _lock.locked()) return sendError(423, "Engine turning: the ignitions fitted can't be changed");
  if (v.fitted != was && _poller.writing()) return sendError(409, "A settings write is running: try again");
  if (v.fitted != was && _hooks.timingSwitching && _hooks.timingSwitching())
    return sendError(409, "A timing switch is running: try again");
  // bmin missing (a page loaded before this option existed): keep the lowest brightness
  const bool hasLowest = _server.hasArg("bmin") && _hooks.setLowestBrightness;
  const int lowest = hasLowest ? _server.arg("bmin").toInt() : -1;
  if (!_server.hasArg("vm") || !_server.hasArg("vr") || !DisplaySettings::check(v)
      || (hasLowest && !_hooks.setLowestBrightness(lowest)))
    return sendError(400, "Values out of range");
  DisplaySettings::set(v);
  _base.setFitted(v.fitted);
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
  _log.console("Display options set on the web page: coil bars %s, voltage row %s, rpm from %s%s, "
               "discrete alert output %s, ignitions fitted: %s",
               v.coilAllRpm ? "at all rpm" : "hidden above 2000 rpm", volt, src, low,
               v.status == DisplaySettings::Status::Never ? "never on" : v.status == DisplaySettings::Status::Alarm ? "TD alarm" : "TD alarm or not on BASE", v.fitted == 3 ? "both" : v.fitted == 1 ? "left" : "right");
  _server.send(204);
}

// Discrete alert output test (rev B): on for StatusOutput::TEST_MS; again = the time starts over.
// Allowed with the engine running: it only switches the light.
void WebUi::handleStatus() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (_server.arg("test") != "1") return sendError(400, "Nothing to do");
  if (!_hooks.statusTest || !_hooks.statusTest())
    return sendError(409, "No discrete alert output on this adapter board");
  _server.send(204);
}

// Lighting bus (rev B): calibration preview, save, switch. Allowed with the engine running: it
// only changes the screen's brightness, like the Brightness page.
void WebUi::handleDimmer() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (!_hooks.dimmerPreview) return sendError(409, "No lighting bus input on this adapter board");
  const String act = _server.arg("act");
  char err[112] = "";
  if (act == "preview") {
    if (!_hooks.dimmerPreview(_server.arg("pct").toInt()))
      return sendError(409, "No lighting bus input on this adapter board");
  } else if (act == "end") {
    _hooks.dimmerEndPreview();
  } else if (act == "save") {
    if (!_hooks.dimmerSave(_server.arg("pts").c_str(), _server.arg("on") == "1", err, sizeof(err)))
      return sendError(err[0] ? 400 : 409, err[0] ? err : "Not saved");
  } else if (act == "lb") {
    if (!_hooks.dimmerSwitch(_server.arg("on") == "1", err, sizeof(err)))
      return sendError(409, err[0] ? err : "Not switched");
  } else {
    return sendError(400, "Nothing to do");
  }
  _server.send(204);
}

// The timing presets: kept on this unit, nothing is sent to the ignitions.
void WebUi::handlePresets() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (settingsRefused()) return;
  if (waiting()) return sendError(409, waitingText());
  BaseConfig::Preset p[2];
  for (int i = 0; i < 2; i++) {
    const String k(i + 1);
    p[i].color = _base.preset(i).color;   // an older page sends none: kept
    if (_server.hasArg("k" + k)) {
      const String a = _server.arg("k" + k);
      char* end;
      const long c = strtol(a.c_str(), &end, 10);
      if (!a.length() || *end || c < 0 || c >= BaseConfig::COLORS) return sendError(400, "Bad colour");
      p[i].color = (uint8_t)c;
    }
    if (!_server.hasArg("n" + k)) continue;
    long v[2];
    for (int f = 0; f < 2; f++) {
      const String a = _server.arg((f ? "s" : "a") + k);
      char* end;
      v[f] = strtol(a.c_str(), &end, 10);
      if (!a.length() || *end || v[f] < -128 || v[f] > 127) return sendError(400, "Bad values");
    }
    if (v[0] < 0) return sendError(400, "Bad values");
    const String name = _server.arg("n" + k);
    if (name.length() > BaseConfig::NAME_LEN) return sendError(400, "Name too long: 8 characters at most");
    p[i].used = true;
    p[i].timing = {(uint8_t)v[0], (int8_t)v[1]};
    strcpy(p[i].name, name.c_str());
  }
  const char* why = "";
  if (!_base.savePresets(p, _server.arg("on") == "1", &why)) return sendError(409, why);
  _server.send(204);
}

// Factory reset: only asks the device; nothing changes until someone taps Reset there.
void WebUi::handleReset() {
  if (!fromPage()) return sendError(403, "Missing X-IGN-MC header");
  if (_lock.locked()) return sendError(423, "Engine turning: reset is blocked");
  if (waiting()) return sendError(409, waitingText());
  if (_poller.writing()) return sendError(409, "A settings write is running: try again");
  _rstWifi = _server.arg("wifi") == "1";
  _wait = Wait::Reset;
  _waitAt = millis();
  _rstMsg[0] = 0;
  _log.record("FW", "Factory reset%s asked from %s: waiting for the device", _rstWifi ? " with Wi-Fi" : "",
              _server.client().remoteIP().toString().c_str());
  if (_hooks.resetAsk) _hooks.resetAsk(_rstWifi, _base.mayRunPreset());
  _server.send(204);
}

const char* WebUi::waitingText() const {
  return _wait == Wait::Install ? "A firmware update is waiting on the device"
         : _wait == Wait::Reset ? "A factory reset is waiting on the device" : nullptr;
}

// Tapped on the device.
void WebUi::confirm() {
  if (!waiting()) return;
  if (_wait == Wait::Reset) {
    _wait = Wait::None;
    _log.record("FW", "Factory reset%s confirmed on the device: restarting", _rstWifi ? " with Wi-Fi" : "");
    _log.flushSd();
    FactoryReset::run(_rstWifi);
    delay(200);   // the log line out over USB
    ESP.restart();
  }
  if (_lock.locked()) return cancel("Engine turning: update cancelled");
  _wait = Wait::None;
  _log.record("FW", "Web install of %s confirmed on the device", _fw.version());
  _upOk = false;                 // this upload is used up, whatever happens next
  const FwInstaller::Result r = _fw.activate();
  if (r != FwInstaller::Result::Ok) {
    snprintf(_upMsg, sizeof(_upMsg), "%s: running firmware kept", FwInstaller::message(r));
    _log.record("FW", "Web install of %s failed: %s, %s kept", _fw.version(), FwInstaller::message(r), _version);
    if (_hooks.installEnd) _hooks.installEnd(false, _upMsg);
    return;
  }
  strcpy(_upMsg, "Installed. Restarting");
  _log.record("FW", "Installed %s (was %s), restarting", _fw.version(), _version);
  if (_hooks.installEnd) _hooks.installEnd(true, _upMsg);
  delay(500);   // no more requests: an upload now would erase the slot just switched to
  ESP.restart();
}

void WebUi::cancel(const char* why) {
  if (!waiting()) return;
  const bool reset = _wait == Wait::Reset;
  _wait = Wait::None;
  if (reset) {
    snprintf(_rstMsg, sizeof(_rstMsg), "%s", why);
    _log.record("FW", "Factory reset not done: %s", why);
  } else {
    _upOk = false;
    _fw.abort();
    snprintf(_upMsg, sizeof(_upMsg), "%s", why);
    _log.record("FW", "Web install of %s not done: %s", _fw.version(), why);
  }
  if (_hooks.installEnd) _hooks.installEnd(false, why);
}

// Streams the .m5fw into the spare OTA slot (FwInstaller, like SdFirmwareUpdate).
void WebUi::handleUpload() {
  // The server also calls this for a POST with a plain (non-multipart) body, in
  // its "raw" mode, where there is no upload object: upload() would crash.
  // Such a request has no file part; finishUpload() refuses it.
  if (!_server.header("Content-Type").startsWith("multipart/form-data")) return;
  HTTPUpload& up = _server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      // An Update still open and not staged (a second file part in the same request): refuse
      // and abort it now. Resetting _upBegun below would leave it busy until a restart.
      // (_upOk is true only while an Update is open and good: cleared on every refusal,
      // failure, cancel and confirm.)
      if (_upOk && !waiting()) return refuseUpload("One firmware file per upload");
      snprintf(_upFrom, sizeof(_upFrom), "%s", _server.client().remoteIP().toString().c_str());
      _upRequest = true;        // this request has a file part (finishUpload checks it)
      _upRefused = false;
      _upOk = false;
      _upBegun = false;
      if (waiting()) return refuseUpload(waitingText());   // leave it alone
      if (_poller.writing()) return refuseUpload("A settings write is running: try again");
      _upPct = -1;
      _upSize = strtoul(_server.header("X-Size").c_str(), nullptr, 10);
      // Without X-Size (curl and other clients) the progress follows Content-Length, which
      // includes the multipart wrapping (a few hundred bytes): the bar ends just short of full.
      _upTotal = _upSize ? _upSize : (size_t)max(0, _server.clientContentLength());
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
        // First chunk: FwInstaller checks the image header before it touches anything. The
        // server fills its upload buffer (1436 bytes) before the first chunk, so the header
        // is all in it unless the file is shorter.
        const FwInstaller::Result r = _fw.begin(up.buf, up.currentSize, _upSize);
        if (r != FwInstaller::Result::Ok) return refuseUpload(FwInstaller::message(r));
        _upBegun = true;
        _log.record("FW", "Web upload from %s started (%u KB), running %s", _upFrom,
                    (unsigned)((_upTotal + 512) / 1024), _version);
        if (_hooks.installBegin) _hooks.installBegin();
      }
      {
        const FwInstaller::Result r = _fw.write(up.buf, up.currentSize);
        if (r != FwInstaller::Result::Ok) return refuseUpload(FwInstaller::message(r));
      }
      if (_upTotal && _hooks.installProgress) {
        const int pct = (int)(_fw.written() * 100 / _upTotal);
        if (pct != _upPct) { _upPct = pct; _hooks.installProgress(pct); }
      }
      break;
    case UPLOAD_FILE_END:
      if (!_upOk) return;
      {
        const FwInstaller::Result r = _fw.finish();
        if (r != FwInstaller::Result::Ok) {
          strcpy(_upMsg, FwInstaller::message(r));
          _upOk = false;
        }
      }
      break;   // activated only once confirmed on the device
    case UPLOAD_FILE_ABORTED:   // connection lost: the server won't call finishUpload()
      if (_upRefused) return;   // we dropped it (refuseUpload), already answered and logged
      if (waiting()) return;    // a second upload doesn't touch the waiting one
      _fw.abort();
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
  _wait = Wait::Install;
  _waitAt = millis();
  snprintf(_upMsg, sizeof(_upMsg), "Uploaded %s: confirm the install on the device", _fw.version());
  _server.send(202, "text/plain", _upMsg);
  _log.record("FW", "Web upload from %s: %s (%u KB) in the spare slot, waiting for Install on the device",
              _upFrom, _fw.version(), (unsigned)((_fw.written() + 512) / 1024));
  if (_hooks.installAsk) _hooks.installAsk(_fw.version(), _fw.written());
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
  pumpDownload();   // the last one may just be done: "Download all" asks for the next file at once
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
