// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Wi-Fi that always works. The web page is on 127.0.0.1 in every mode but Off; the screen shows
// the addresses a unit has (WebServer::hostHeader() translates).
#include <Arduino.h>
#include <IPAddress.h>
enum { WIFI_OFF = 0, WIFI_STA = 1, WIFI_AP = 2, WIFI_MODE_AP = 2 };
enum wl_status_t { WL_IDLE_STATUS, WL_NO_SSID_AVAIL, WL_CONNECTED, WL_CONNECT_FAILED, WL_DISCONNECTED };
enum arduino_event_id_t { ARDUINO_EVENT_WIFI_AP_START, ARDUINO_EVENT_WIFI_AP_STOP, ARDUINO_EVENT_WIFI_AP_STACONNECTED,
  ARDUINO_EVENT_WIFI_AP_STADISCONNECTED, ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED, ARDUINO_EVENT_WIFI_STA_CONNECTED,
  ARDUINO_EVENT_WIFI_STA_DISCONNECTED, ARDUINO_EVENT_WIFI_STA_GOT_IP };
struct arduino_event_info_t {
  struct { uint8_t mac[6]; } wifi_ap_staconnected, wifi_ap_stadisconnected;
  struct { struct { uint32_t addr; } ip; } wifi_ap_staipassigned;
  struct { uint8_t reason; } wifi_sta_disconnected;
  struct { struct { struct { uint32_t addr; } ip; } ip_info; } got_ip;
};
class WiFiClass {
public:
  void persistent(bool) {}
  void onEvent(void (*f)(arduino_event_id_t, arduino_event_info_t)) { _cb = f; }
  void mode(int m);
  int  getMode() const { return _mode; }
  void disconnect(bool = false) { _joinAt = 0; _up = false; }
  bool softAP(const char*, const char* pw) { snprintf(apPw, sizeof(apPw), "%s", pw); return true; }
  void softAPdisconnect(bool) {}
  IPAddress softAPIP() const { return IPAddress(192, 168, 4, 1); }
  IPAddress localIP() const { return IPAddress(192, 168, 1, 50); }
  int  softAPgetStationNum() const;
  void setHostname(const char*) {}
  void setAutoReconnect(bool) {}
  void begin(const char* ssid, const char* pass);
  wl_status_t status();
  char apPw[64] = "";
private:
  void event(arduino_event_id_t id);
  void (*_cb)(arduino_event_id_t, arduino_event_info_t) = nullptr;
  int  _mode = WIFI_OFF;
  uint32_t _joinAt = 0;
  bool _up = false;
};
extern WiFiClass WiFi;
