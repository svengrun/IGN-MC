// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WifiPage.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Feedback.h"
#include "Widgets.h"

namespace {
constexpr Rect BTN[3] = {{4, 28, 76, 30}, {84, 28, 76, 30}, {164, 28, 76, 30}};
// Touch areas, larger than the drawn buttons: on the device most taps landed
// 1..10 px below a button (y 58..68) and were missed. Gaps split in the middle.
constexpr Rect HIT[3] = {{0, 18, 82, 56}, {82, 18, 80, 56}, {162, 18, 82, 56}};
constexpr const char* BTN_LABEL[3] = {"Off", "AP", "Client"};
constexpr Rect INFO = {0, 62, 222, 120};          // text lines, left of the QR code
constexpr Rect QR = {226, 64, 90, 90};
constexpr int LINE_X = 8, LINE_Y = 74, LINE_STEP = 24, VALUE_X = 94;
constexpr int VALUE_W = QR.x - 4 - VALUE_X;       // value width that clears the QR code
constexpr int FOOT_Y = 204;
// Forget the saved client network (AP / Off only: in client mode the footer shows the
// web page hint, and forgetting would drop the link). Two taps, like the Config banner.
constexpr Rect BTN_FORGET = {240, 191, 74, 26};
constexpr Rect HIT_FORGET = {228, 184, 92, 42};    // touches land low and at x = 319 on the right
constexpr Rect FOOT_TEXT  = {0, 192, 234, 26};     // footer text clip, left of the button
constexpr uint32_t ARM_MS = 3000;                  // second Forget / New tap within this
// New AP password (AP mode only): right of the password, left of the QR code. Two taps.
constexpr Rect BTN_NEW = {176, 87, 46, 22};
constexpr Rect HIT_NEW = {170, 82, 56, 30};        // touches land low; the next line starts lower
constexpr Rect BOX = {20, 70, 280, 100};          // install progress
constexpr Rect BAR = {34, 130, 252, 18};

const uint16_t COL_BLUE      = 0x2A73;
const uint16_t COL_BLUE_LINE = 0x2BFC;
const uint16_t COL_GREEN     = 0x2DE9;

using Widgets::text;

// A value too long for the larger font (long network name) falls back to Font2.
void line(int i, const char* label, const char* value, uint16_t color = TFT_WHITE,
          int maxW = VALUE_W) {
  const int y = LINE_Y + i * LINE_STEP;
  text(&fonts::FreeSans9pt7b, label, LINE_X, y, middle_left, TFT_DARKGREY);
  const lgfx::IFont* font = &fonts::FreeSans9pt7b;
  if (M5.Display.textWidth(value) > maxW) font = &fonts::Font2;
  text(font, value, VALUE_X, y, middle_left, color);
}
}  // namespace

void WifiPage::onEnter() {
  text(&fonts::FreeSansBold9pt7b, "Wi-Fi", 4, 12, middle_left, TFT_WHITE);
  _shown = 0xFFFFFFFF;
  _lastCheck = 0;
  _armed = Armed::None;
  update();
}

void WifiPage::drawNew() {
  if (_wifi.mode() != WifiManager::Mode::Ap) return;
  const bool armed = _armed == Armed::New;
  const Rect& r = BTN_NEW;
  const uint16_t bg = armed ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_BLACK;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 4, bg);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 4, armed ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_DARKGREY);
  text(&fonts::Font2, armed ? "Sure?" : "New", r.x + r.w / 2, r.y + r.h / 2, middle_center,
       armed ? (uint16_t)TFT_BLACK : (uint16_t)TFT_WHITE, bg);
}

bool WifiPage::forgetShown() const {
  return _wifi.mode() != WifiManager::Mode::Client && _wifi.clientConfigured();
}

void WifiPage::drawForget() {
  if (!forgetShown()) return;
  const Rect& r = BTN_FORGET;
  const bool armed = _armed == Armed::Forget;
  const uint16_t bg = armed ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_BLACK;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 4, bg);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 4, armed ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_DARKGREY);
  text(&fonts::Font2, armed ? "Sure?" : "Forget", r.x + r.w / 2, r.y + r.h / 2, middle_center,
       armed ? (uint16_t)TFT_BLACK : (uint16_t)TFT_WHITE, bg);
}

void WifiPage::update() {
  if (millis() - _lastCheck < 250) return;
  _lastCheck = millis();
  if (_armed != Armed::None && millis() - _armedAt >= ARM_MS) {   // second tap didn't come
    _armed = Armed::None;
    drawForget();
    drawNew();
  }
  if (_wifi.changes() == _shown) return;
  _shown = _wifi.changes();
  drawButtons();
  drawInfo();
}

void WifiPage::drawButtons() {
  const int sel = (int)_wifi.mode();
  for (int i = 0; i < 3; i++) {
    const Rect& r = BTN[i];
    const uint16_t fill = i == sel ? COL_BLUE : (uint16_t)TFT_BLACK;
    M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
    M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, i == sel ? COL_BLUE_LINE : (uint16_t)TFT_LIGHTGREY);
    text(&fonts::Font2, BTN_LABEL[i], r.x + r.w / 2, r.y + r.h / 2, middle_center, TFT_WHITE, fill);
  }
}

void WifiPage::drawInfo() {
  using Mode = WifiManager::Mode;
  using Link = WifiManager::Link;
  M5.Display.fillRect(0, INFO.y, Layout::SCREEN_W, Layout::CONTENT_H - INFO.y, TFT_BLACK);
  char buf[56], name[24];   // "Client network: " + a 32-character network name
  snprintf(name, sizeof(name), "%s.local", WifiManager::hostName());
  const String ip = _wifi.ip().toString();
  const char* qr = nullptr;
  char qrBuf[120];

  switch (_wifi.mode()) {
    case Mode::Off:
      text(&fonts::Font2, "Wi-Fi is off.", LINE_X, LINE_Y, middle_left, TFT_WHITE);
      text(&fonts::Font2, "AP: the unit makes its own network.", LINE_X, LINE_Y + LINE_STEP, middle_left, TFT_DARKGREY);
      text(&fonts::Font2, "Client: joins the saved network.", LINE_X, LINE_Y + 2 * LINE_STEP, middle_left, TFT_DARKGREY);
      break;
    case Mode::Ap: {
      line(0, "Network", _wifi.apSsid());
      line(1, "Password", _wifi.apPassword(), TFT_WHITE, BTN_NEW.x - 4 - VALUE_X);
      drawNew();
      line(2, "Address", ip.c_str());
      line(3, "Name", name);
      const int n = _wifi.stations();
      snprintf(buf, sizeof(buf), n == 1 ? "1 device connected" : "%d devices connected", n);
      text(&fonts::Font2, n ? buf : "No device connected", LINE_X, LINE_Y + 4 * LINE_STEP, middle_left,
           n ? COL_GREEN : (uint16_t)TFT_DARKGREY);
      snprintf(qrBuf, sizeof(qrBuf), "WIFI:T:WPA;S:%s;P:%s;;", _wifi.apSsid(), _wifi.apPassword());
      qr = qrBuf;
      break;
    }
    case Mode::Client: {
      const Link l = _wifi.link();
      line(0, "Network", _wifi.clientConfigured() ? _wifi.clientSsid() : "not set up");
      const char* st = "Connecting...";
      uint16_t c = TFT_YELLOW;
      if (!_wifi.clientConfigured()) { st = "Set it up in AP mode"; c = TFT_RED; }
      else if (l == Link::Connected) { st = "Connected"; c = COL_GREEN; }
      else if (l == Link::NotFound)  { st = "Network not found"; c = TFT_RED; }
      else if (l == Link::Failed)    { st = "Wrong password?"; c = TFT_RED; }
      line(1, "Status", st, c, Layout::SCREEN_W - 4 - VALUE_X);   // long ones only without a QR code
      line(2, "Address", l == Link::Connected ? ip.c_str() : "--");
      line(3, "Name", name);
      if (l == Link::Connected) {
        snprintf(qrBuf, sizeof(qrBuf), "http://%s/", ip.c_str());
        qr = qrBuf;
      }
      break;
    }
  }
  if (qr) M5.Display.qrcode(qr, QR.x, QR.y, QR.w, 1, true);

  M5.Display.drawFastHLine(4, FOOT_Y - 12, Layout::SCREEN_W - 8, TFT_DARKGREY);
  if (_wifi.mode() == Mode::Client)
    text(&fonts::Font2, "Web page: open the address above", LINE_X, FOOT_Y, middle_left, TFT_DARKGREY);
  else {
    if (_wifi.clientConfigured()) snprintf(buf, sizeof(buf), "Client network: %s", _wifi.clientSsid());
    else snprintf(buf, sizeof(buf), "Client network: set it on the web page");
    if (forgetShown()) M5.Display.setClipRect(FOOT_TEXT.x, FOOT_TEXT.y, FOOT_TEXT.w, FOOT_TEXT.h);   // long names
    text(&fonts::Font2, buf, LINE_X, FOOT_Y, middle_left, TFT_DARKGREY);
    M5.Display.clearClipRect();
    drawForget();
  }
}

void WifiPage::onTap(int x, int y) {
  for (int i = 0; i < 3; i++)
    if (Feedback::hit(HIT[i], x, y)) { _armed = Armed::None; _wifi.setMode((WifiManager::Mode)i); return; }
  Armed which = Armed::None;
  if (_wifi.mode() == WifiManager::Mode::Ap && Feedback::hit(HIT_NEW, x, y)) which = Armed::New;
  else if (forgetShown() && Feedback::hit(HIT_FORGET, x, y))           which = Armed::Forget;
  if (which == Armed::None) return;
  if (_armed != which) {                           // first tap: ask again
    _armed = which;
    _armedAt = millis();
    drawForget();
    drawNew();
    return;
  }
  _armed = Armed::None;                            // changes() bumps: update() redraws the page
  if (which == Armed::New) _wifi.newApPassword();
  else                     _wifi.forgetClient();
}

void WifiPage::drawInstall(int pct) {
  static int last = -2;
  if (pct < 0 || last < 0 || pct < last) {   // first call: the box
    M5.Display.fillRoundRect(BOX.x, BOX.y, BOX.w, BOX.h, 8, TFT_BLACK);
    M5.Display.drawRoundRect(BOX.x, BOX.y, BOX.w, BOX.h, 8, COL_BLUE_LINE);
    text(&fonts::FreeSansBold9pt7b, "Installing from Wi-Fi", BOX.x + BOX.w / 2, BOX.y + 22, middle_center, TFT_WHITE);
    text(&fonts::Font2, "Don't switch off", BOX.x + BOX.w / 2, BOX.y + 44, middle_center, TFT_DARKGREY);
    M5.Display.drawRect(BAR.x, BAR.y, BAR.w, BAR.h, TFT_LIGHTGREY);
  }
  last = pct;
  if (pct < 0) return;
  const int w = (BAR.w - 4) * (pct > 100 ? 100 : pct) / 100;
  M5.Display.fillRect(BAR.x + 2, BAR.y + 2, w, BAR.h - 4, COL_BLUE_LINE);
}

void WifiPage::drawInstallEnd(const char* msg, bool ok) {
  M5.Display.fillRect(BOX.x + 4, BAR.y - 4, BOX.w - 8, BAR.h + 8, TFT_BLACK);
  text(&fonts::Font2, msg, BOX.x + BOX.w / 2, BAR.y + BAR.h / 2, middle_center, ok ? COL_GREEN : (uint16_t)TFT_RED);
}
