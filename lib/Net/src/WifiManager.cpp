// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WifiManager.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <bootloader_random.h>
#include <freertos/FreeRTOS.h>
#include <stdarg.h>
#include <string.h>

namespace {
constexpr uint32_t CHECK_MS = 500;
constexpr const char* PW_CHARS = "abcdefghjkmnpqrstuvwxyz23456789";   // no 0/o, 1/l/i

// Event ring: written by the Wi-Fi event task and by loop() (note()), read by
// loop(). Two writers, so a push takes a slot under a spinlock (formatted first,
// outside it). A full ring drops new events.
struct Event { char text[72]; };
constexpr uint8_t RING = 16;
Event ring[RING];
volatile uint8_t head = 0, tail = 0;
portMUX_TYPE ringMux = portMUX_INITIALIZER_UNLOCKED;

void push(const char* fmt, ...) {
  char t[sizeof(Event::text)];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t, sizeof(t), fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&ringMux);
  const uint8_t next = (head + 1) % RING;
  if (next != tail) {
    memcpy(ring[head].text, t, sizeof(t));
    head = next;
  }
  portEXIT_CRITICAL(&ringMux);
}

void onWifiEvent(arduino_event_id_t id, arduino_event_info_t info) {
  switch (id) {
    case ARDUINO_EVENT_WIFI_AP_START: push("Wi-Fi AP started"); break;
    case ARDUINO_EVENT_WIFI_AP_STOP:  push("Wi-Fi AP stopped"); break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED: {
      const uint8_t* m = info.wifi_ap_staconnected.mac;
      push("Wi-Fi AP: device %02X:%02X:%02X:%02X:%02X:%02X joined", m[0], m[1], m[2], m[3], m[4], m[5]);
      break;
    }
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: {
      const uint8_t* m = info.wifi_ap_stadisconnected.mac;
      push("Wi-Fi AP: device %02X:%02X:%02X:%02X:%02X:%02X left", m[0], m[1], m[2], m[3], m[4], m[5]);
      break;
    }
    case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
      push("Wi-Fi AP: gave address %s", IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
      break;
    case ARDUINO_EVENT_WIFI_STA_CONNECTED: push("Wi-Fi client: connected to the network"); break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      push("Wi-Fi client: disconnected, reason %u", info.wifi_sta_disconnected.reason);
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      push("Wi-Fi client: address %s", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str());
      break;
    default: break;
  }
}
}  // namespace

bool WifiManager::nextEvent(char* buf, size_t n) {
  char t[sizeof(Event::text)];
  portENTER_CRITICAL(&ringMux);
  const bool any = tail != head;
  if (any) {
    memcpy(t, ring[tail].text, sizeof(t));
    tail = (tail + 1) % RING;
  }
  portEXIT_CRITICAL(&ringMux);
  if (any) snprintf(buf, n, "%s", t);
  return any;
}

void WifiManager::note(const char* fmt, ...) {
  char t[72];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t, sizeof(t), fmt, ap);
  va_end(ap);
  push("%s", t);
}

void WifiManager::begin() {
  // From the eFuses: Arduino core 4.0's WiFi.macAddress() gives nothing before Wi-Fi
  // has started (every unit was IGN-MC-0000); the old core fell back to this itself.
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(_apSsid, sizeof(_apSsid), "IGN-MC-%02X%02X", mac[4], mac[5]);

  _prefsOk = _prefs.begin("wifi", false);
  if (_prefsOk) {
    _mode = (Mode)_prefs.getUChar("mode", 0);
    if ((uint8_t)_mode > 2) _mode = Mode::Off;
    if (_prefs.isKey("appw")) _prefs.getString("appw", _apPw, sizeof(_apPw));
    if (_prefs.isKey("ssid")) _prefs.getString("ssid", _ssid, sizeof(_ssid));
    if (_prefs.isKey("pass")) _prefs.getString("pass", _pass, sizeof(_pass));
  }
  if (strlen(_apPw) < 8) makeApPassword(false);
  WiFi.persistent(false);       // our own NVS keys, not the SDK's
  WiFi.onEvent(onWifiEvent);
  apply();
}

// 8 random characters. With the radio off esp_random() alone isn't truly random, so the
// hardware entropy source is switched on for it (it uses the ADC / RF, so it is off again
// before anything else reads them; it must not be used while Wi-Fi runs). With the radio
// on, esp_random() is truly random by itself.
void WifiManager::makeApPassword(bool radioOn) {
  if (!radioOn) bootloader_random_enable();
  for (int i = 0; i < 8; i++) _apPw[i] = PW_CHARS[esp_random() % strlen(PW_CHARS)];
  if (!radioOn) bootloader_random_disable();
  _apPw[8] = 0;
  if (_prefsOk) _prefs.putString("appw", _apPw);
}

void WifiManager::newApPassword() {
  if (_mode != Mode::Ap) return;   // the radio runs: esp_random() is good
  makeApPassword(true);
  note("Wi-Fi AP: new password made on the device");
  _changes++;
  apply();                         // joined devices drop and join again with the new one
}

void WifiManager::setMode(Mode m) {
  if (m == _mode) return;
  _mode = m;
  if (_prefsOk) _prefs.putUChar("mode", (uint8_t)m);
  apply();
}

bool WifiManager::setClient(const char* ssid, const char* pass, bool applyNow) {
  if (!ssid || !*ssid || strlen(ssid) >= sizeof(_ssid) || strlen(pass) >= sizeof(_pass)) return false;
  strcpy(_ssid, ssid);
  strcpy(_pass, pass);
  if (_prefsOk) {
    _prefs.putString("ssid", _ssid);
    _prefs.putString("pass", _pass);
  }
  _changes++;
  if (applyNow && _mode == Mode::Client) apply();
  return true;
}

void WifiManager::rejoin() {
  if (_mode == Mode::Client) apply();
}

void WifiManager::forgetClient() {
  memset(_ssid, 0, sizeof(_ssid));
  memset(_pass, 0, sizeof(_pass));
  if (_prefsOk) {
    _prefs.remove("ssid");
    _prefs.remove("pass");
  }
  _changes++;
  if (_mode == Mode::Client) setMode(Mode::Off);   // nothing left to join
}

void WifiManager::apply() {
  if (_mdns) { MDNS.end(); _mdns = false; }
  switch (_mode) {
    case Mode::Off:
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      break;
    case Mode::Ap:
      WiFi.disconnect(true);
      WiFi.mode(WIFI_AP);
      if (!WiFi.softAP(_apSsid, _apPw)) {
        note("Wi-Fi AP %s: start failed", _apSsid);
      } else {
        wifi_config_t c = {};
        esp_wifi_get_config(WIFI_IF_AP, &c);
        note("Wi-Fi AP %s: channel %u, auth %u, password %u chars, %s", _apSsid, c.ap.channel,
             (unsigned)c.ap.authmode, (unsigned)strlen((const char*)c.ap.password),
             WiFi.softAPIP().toString().c_str());
      }
      break;
    case Mode::Client:
      // Only if the AP runs: core 4.0's softAPdisconnect() switches the AP on first to clear
      // its config, so it briefly started an AP at every client-mode boot.
      if (WiFi.getMode() & WIFI_MODE_AP) WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      WiFi.setHostname(hostName());
      WiFi.setAutoReconnect(true);
      if (clientConfigured()) WiFi.begin(_ssid, _pass);
      break;
  }
  if (_mode != Mode::Off) {
    _everOn = true;
    _mdns = MDNS.begin(hostName());
    if (_mdns) MDNS.addService("http", "tcp", 80);
  }
  _link = readLink();
  _changes++;
}

WifiManager::Link WifiManager::readLink() const {
  switch (_mode) {
    case Mode::Off: return Link::Off;
    case Mode::Ap:  return Link::ApReady;
    default: break;
  }
  if (!clientConfigured()) return Link::NotFound;
  switch (WiFi.status()) {
    case WL_CONNECTED:      return Link::Connected;
    case WL_NO_SSID_AVAIL:  return Link::NotFound;
    case WL_CONNECT_FAILED: return Link::Failed;
    default:                return Link::Connecting;
  }
}

IPAddress WifiManager::ip() const {
  if (_mode == Mode::Ap) return WiFi.softAPIP();
  if (_mode == Mode::Client && _link == Link::Connected) return WiFi.localIP();
  return IPAddress();
}

int WifiManager::stations() const {
  return _mode == Mode::Ap ? WiFi.softAPgetStationNum() : 0;
}

void WifiManager::update() {
  if (millis() - _lastCheck < CHECK_MS) return;
  _lastCheck = millis();
  const Link l = readLink();
  const int st = stations();
  const uint32_t ipRaw = (uint32_t)ip();
  if (l != _link || st != _stations || ipRaw != _ipRaw) {
    _link = l;
    _stations = st;
    _ipRaw = ipRaw;
    _changes++;
  }
}
