// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SetupPage.h"
#include <M5Unified.h>
#include <string.h>
#include "Geometry.h"
#include "SdFirmwareUpdate.h"
#include "FwImage.h"
#include "Feedback.h"

namespace {
constexpr const char* FW_EXT = ".m5fw";
constexpr uint32_t CHECK_EVERY_MS = 500;  // log status redraw
constexpr uint32_t CARD_EVERY_MS  = 1000; // card inserted / removed

constexpr Rect LIST     = {4, 38, 226, 78};
constexpr int  ROW_H    = 26;
constexpr Rect BTN_UP   = {238, 38, 78, 37};
constexpr Rect BTN_DOWN = {238, 79, 78, 37};
// Touch areas of the arrows, larger than drawn: on the device every press read
// x = 319 (right edge, past the buttons) and Down presses landed up to 24 px
// below it. Split halfway between the two; Down reaches the divider.
constexpr Rect HIT_UP   = {234, 30, 86, 47};
constexpr Rect HIT_DOWN = {234, 77, 86, 80};
constexpr Rect BTN_INST = {4, 122, 226, 30};
constexpr int  DIVIDER_Y = 158;
// Switch rows: checkbox at +5, text centred at +16.
constexpr Rect ROW_SD   = {0, 160, 320, 32};   // log to SD (left half) | touch sound (right half)
constexpr Rect ROW_USB  = {0, 192, 320, 32};   // log to USB; the SD log status at its right end
constexpr Rect HIT_SD   = {0, 160, 160, 32};
constexpr Rect HIT_SND  = {160, 160, 160, 32};
constexpr int  CB_DY = 5, TXT_DY = 16;
constexpr int  SND_X = 168;                    // touch sound checkbox

constexpr Rect DIALOG   = {20, 30, 280, 170};
constexpr Rect BTN_LEFT = {34, 140, 116, 40};    // Cancel / OK
constexpr Rect BTN_RIGHT = {166, 140, 116, 40};  // Install
constexpr Rect PROGRESS = {34, 146, 248, 20};

const uint16_t COL_BLUE      = 0x2A73;   // ~ #2a4f97, selection / primary button fill
const uint16_t COL_BLUE_LINE = 0x2BFC;   // ~ #2f7fe0
const uint16_t COL_GREEN     = 0x2DE9;   // ~ #2fbf4f

void text(const lgfx::IFont* font, const char* s, int x, int y, uint8_t datum,
          uint16_t fg, uint16_t bg = TFT_BLACK, int pad = 0) {
  M5.Display.setFont(font);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(datum);
  M5.Display.setTextColor(fg, bg);
  M5.Display.setTextPadding(pad);
  M5.Display.drawString(s, x, y);
  M5.Display.setTextPadding(0);
}

void button(const Rect& r, const char* label, bool primary, bool enabled = true) {
  const uint16_t fill = primary && enabled ? COL_BLUE : (uint16_t)TFT_BLACK;
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, !enabled ? (uint16_t)TFT_DARKGREY
                                                 : primary ? COL_BLUE_LINE : (uint16_t)TFT_LIGHTGREY);
  text(&fonts::Font2, label, r.x + r.w / 2, r.y + r.h / 2, middle_center,
       enabled ? (uint16_t)TFT_WHITE : (uint16_t)TFT_DARKGREY, fill);
}

void arrowButton(const Rect& r, bool up, bool enabled) {
  M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 5, TFT_BLACK);
  const uint16_t c = enabled ? (uint16_t)TFT_WHITE : (uint16_t)TFT_DARKGREY;
  M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 5, enabled ? (uint16_t)TFT_LIGHTGREY : (uint16_t)TFT_DARKGREY);
  const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
  if (up) M5.Display.fillTriangle(cx - 9, cy + 5, cx + 9, cy + 5, cx, cy - 6, c);
  else    M5.Display.fillTriangle(cx - 9, cy - 5, cx + 9, cy - 5, cx, cy + 6, c);
}

void checkbox(int x, int y, bool on) {
  M5.Display.fillRect(x, y, 22, 22, on ? COL_GREEN : (uint16_t)TFT_BLACK);
  M5.Display.drawRect(x, y, 22, 22, on ? COL_GREEN : (uint16_t)TFT_LIGHTGREY);
  M5.Display.drawRect(x + 1, y + 1, 20, 20, on ? COL_GREEN : (uint16_t)TFT_LIGHTGREY);
  if (on) {   // tick
    for (int d = 0; d < 3; d++) {
      M5.Display.drawLine(x + 5, y + 11 + d, x + 9, y + 15 + d, TFT_BLACK);
      M5.Display.drawLine(x + 9, y + 15 + d, x + 17, y + 6 + d, TFT_BLACK);
    }
  }
}

// "2026-11-07-1432" -> "2026-11-07 14:32"
void readable(const char* v, char* out, size_t len) {
  if (FwImage::validVersion(v)) snprintf(out, len, "%.10s %.2s:%.2s", v, v + 11, v + 13);
  else                          snprintf(out, len, "%s", v);
}

// Copies s into out, shortened with ".." to fit maxW pixels in the current font.
void fit(const char* s, char* out, size_t len, int maxW) {
  strncpy(out, s, len - 1);
  out[len - 1] = 0;
  if (M5.Display.textWidth(out) <= maxW) return;
  size_t n = strlen(out);
  while (n > 0) {
    out[--n] = 0;
    char tmp[SdStorage::NAME_LEN + 3];
    snprintf(tmp, sizeof(tmp), "%s..", out);
    if (M5.Display.textWidth(tmp) <= maxW) { strncpy(out, tmp, len - 1); out[len - 1] = 0; return; }
  }
}
}  // namespace

// The page is drawn first; the card is checked in the next update(), because
// without a card SdFat retries for its 2 s init timeout.
void SetupPage::onEnter() {
  _mode = Mode::Main;
  _count = 0;
  _top = 0;
  _sel = -1;
  _scanPending = true;
  drawMain();
  _lastCheck = millis();
}

void SetupPage::scan() {
  _sd.mount();
  _count = _sd.listFiles(FW_EXT, _files, MAX_FILES);
  _top = 0;
  _sel = _count > 0 ? 0 : -1;
}

// --- Drawing ---------------------------------------------------------------

void SetupPage::drawMain() {
  M5.Display.fillRect(0, 0, Layout::SCREEN_W, Layout::CONTENT_H, TFT_BLACK);
  text(&fonts::FreeSansBold9pt7b, "SETUP", 6, 2, top_left, TFT_WHITE);

  char info[32];
  if (_scanPending) snprintf(info, sizeof(info), "Checking SD...");
  else             _sd.info(info, sizeof(info));
  text(&fonts::Font2, "Firmware (*.m5fw)", 6, 28, middle_left, TFT_LIGHTGREY);
  text(&fonts::Font2, info, 316, 28, middle_right,
       _scanPending || _sd.mounted() ? (uint16_t)TFT_LIGHTGREY : (uint16_t)TFT_RED);

  drawList();

  // Running version: "2026-11-07-1432" -> "2026-11-07" / "14:32"
  char date[11] = "", time[6] = "";
  if (strlen(_version) >= 15) {
    memcpy(date, _version, 10);
    snprintf(time, sizeof(time), "%.2s:%.2s", _version + 11, _version + 13);
  }
  text(&fonts::Font0, "Running:", BTN_UP.x, BTN_INST.y + 2, top_left, TFT_LIGHTGREY);
  text(&fonts::Font0, date[0] ? date : _version, BTN_UP.x, BTN_INST.y + 12, top_left, TFT_LIGHTGREY);
  text(&fonts::Font0, time, BTN_UP.x, BTN_INST.y + 22, top_left, TFT_LIGHTGREY);

  M5.Display.drawFastHLine(4, DIVIDER_Y, 312, TFT_DARKGREY);
  _shownSd = 0xFF;
  drawLogRows();
}

void SetupPage::drawList() {
  M5.Display.fillRect(LIST.x, LIST.y, LIST.w, LIST.h, TFT_BLACK);
  M5.Display.drawRect(LIST.x, LIST.y, LIST.w, LIST.h, TFT_DARKGREY);
  M5.Display.setFont(&fonts::Font2);
  if (_count == 0) {
    text(&fonts::Font2, _scanPending ? "Checking SD card..." : _sd.mounted() ? "No *.m5fw files" : "Insert an SD card", LIST.x + 8,
         LIST.y + ROW_H / 2, middle_left, TFT_DARKGREY);
  }
  for (int r = 0; r < ROWS && _top + r < _count; r++) {
    const int i = _top + r;
    const int y = LIST.y + 1 + r * ROW_H;
    const bool sel = i == _sel;
    if (sel) M5.Display.fillRect(LIST.x + 1, y, LIST.w - 2, ROW_H - (r == ROWS - 1 ? 2 : 0), COL_BLUE);
    else if (r > 0) M5.Display.drawFastHLine(LIST.x + 1, y - 1, LIST.w - 2, 0x2945);
    char name[SdStorage::NAME_LEN];
    M5.Display.setFont(&fonts::Font2);
    fit(_files[i], name, sizeof(name), LIST.w - 14);
    text(&fonts::Font2, name, LIST.x + 7, y + ROW_H / 2 - 1, middle_left, TFT_WHITE,
         sel ? COL_BLUE : (uint16_t)TFT_BLACK);
  }
  arrowButton(BTN_UP, true, _sel > 0);
  arrowButton(BTN_DOWN, false, _sel >= 0 && _sel < _count - 1);
  button(BTN_INST, "Install selected", true, _sel >= 0);
}

void SetupPage::drawLogRows() {
  const SerialLogger::SdState st = _log.sdState();
  _shownSd = (uint8_t)st;

  checkbox(8, ROW_SD.y + CB_DY, _log.sdEnabled());
  text(&fonts::Font2, "Log to SD card", 40, ROW_SD.y + TXT_DY, middle_left, TFT_WHITE);
  checkbox(SND_X, ROW_SD.y + CB_DY, Feedback::sound());
  text(&fonts::Font2, "Touch sound", SND_X + 32, ROW_SD.y + TXT_DY, middle_left, TFT_WHITE);

  checkbox(8, ROW_USB.y + CB_DY, _log.usbEnabled());
  text(&fonts::Font2, "Log to USB serial", 40, ROW_USB.y + TXT_DY, middle_left, TFT_WHITE);

  // SD log status at the right end of the USB row (no room left in the SD row).
  const char* status = "";
  uint16_t col = TFT_DARKGREY;
  switch (st) {
    case SerialLogger::SdState::Off:     status = ""; break;
    case SerialLogger::SdState::NoCard:  status = "No SD card"; col = TFT_RED; break;
    case SerialLogger::SdState::Error:   status = "SD error"; col = TFT_RED; break;
    case SerialLogger::SdState::Logging: status = _log.fileName(); col = COL_GREEN; break;
  }
  M5.Display.fillRect(180, ROW_USB.y + 6, 136, 20, TFT_BLACK);
  text(&fonts::Font2, status, 316, ROW_USB.y + TXT_DY, middle_right, col);
}

void SetupPage::drawDialog() {
  M5.Display.fillRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, 0x0841);
  M5.Display.drawRoundRect(DIALOG.x, DIALOG.y, DIALOG.w, DIALOG.h, 8, COL_BLUE_LINE);
  M5.Display.drawRoundRect(DIALOG.x + 1, DIALOG.y + 1, DIALOG.w - 2, DIALOG.h - 2, 7, COL_BLUE_LINE);
  const int cx = DIALOG.x + DIALOG.w / 2;
  const uint16_t bg = 0x0841;
  char name[SdStorage::NAME_LEN], line[48];
  M5.Display.setFont(&fonts::Font2);
  fit(_sel >= 0 ? _files[_sel] : "", name, sizeof(name), DIALOG.w - 24);

  switch (_mode) {
    case Mode::Confirm: {
      const int cmp = FwImage::compare(_newVersion, _version);
      char v[20];
      text(&fonts::FreeSansBold9pt7b, cmp == 0 ? "Reinstall firmware?" : "Install firmware?", cx,
           DIALOG.y + 20, middle_center, TFT_WHITE, bg);
      text(&fonts::Font2, name, cx, DIALOG.y + 42, middle_center, TFT_WHITE, bg);
      readable(_newVersion, v, sizeof(v));
      snprintf(line, sizeof(line), "New: %s  (%lu KB)", v, (unsigned long)((_size + 512) / 1024));
      text(&fonts::Font2, line, cx, DIALOG.y + 60, middle_center, TFT_WHITE, bg);
      readable(_version, v, sizeof(v));
      snprintf(line, sizeof(line), "Running: %s", v);
      text(&fonts::Font2, line, cx, DIALOG.y + 77, middle_center, TFT_LIGHTGREY, bg);
      text(&fonts::Font2, "Keep power on 30 s after the restart.", cx, DIALOG.y + 95, middle_center,
           TFT_LIGHTGREY, bg);
      button(BTN_LEFT, "Cancel", false);
      button(BTN_RIGHT, "Install", true);
      break;
    }
    case Mode::ConfirmOlder: {
      char v[20];
      text(&fonts::FreeSansBold9pt7b, "Install OLDER firmware?", cx, DIALOG.y + 20, middle_center,
           TFT_YELLOW, bg);
      readable(_newVersion, v, sizeof(v));
      snprintf(line, sizeof(line), "%s is older than", v);
      text(&fonts::Font2, line, cx, DIALOG.y + 48, middle_center, TFT_WHITE, bg);
      readable(_version, v, sizeof(v));
      snprintf(line, sizeof(line), "the running %s.", v);
      text(&fonts::Font2, line, cx, DIALOG.y + 66, middle_center, TFT_WHITE, bg);
      text(&fonts::Font2, "Install it anyway?", cx, DIALOG.y + 92, middle_center, TFT_YELLOW, bg);
      button(BTN_LEFT, "Cancel", false);
      button(BTN_RIGHT, "Install", true);
      break;
    }
    case Mode::Result:
      text(&fonts::FreeSansBold9pt7b, "Not installed", cx, DIALOG.y + 24, middle_center, TFT_RED, bg);
      text(&fonts::Font2, name, cx, DIALOG.y + 56, middle_center, TFT_WHITE, bg);
      text(&fonts::Font2, _result, cx, DIALOG.y + 80, middle_center, TFT_WHITE, bg);
      text(&fonts::Font2, "The current firmware is unchanged.", cx, DIALOG.y + 100, middle_center,
           TFT_LIGHTGREY, bg);
      button(BTN_LEFT, "OK", false);
      break;
    case Mode::Main:
      break;
  }
}

// --- Update and touch -------------------------------------------------------

void SetupPage::update() {
  if (_scanPending) {
    _scanPending = false;
    scan();
    _log.retrySd();
    drawMain();
    _lastCheck = _lastCard = millis();
    return;
  }
  if (_mode != Mode::Main) return;
  // Card inserted or removed while the page is shown: list again.
  if (millis() - _lastCard >= CARD_EVERY_MS) {
    _lastCard = millis();
    const bool was = _sd.mounted();
    if (_sd.checkPresent() != was) {
      scan();
      _log.retrySd();
      drawMain();
      return;
    }
  }
  if (millis() - _lastCheck < CHECK_EVERY_MS) return;
  _lastCheck = millis();
  if ((uint8_t)_log.sdState() != _shownSd) drawLogRows();
}

void SetupPage::onTap(int x, int y) {
  if (_mode == Mode::Main) tapMain(x, y);
  else                     tapDialog(x, y);
}

void SetupPage::tapMain(int x, int y) {
  if (LIST.contains(x, y)) {
    const int i = _top + (y - LIST.y) / ROW_H;
    if (i >= _count) return;   // empty part of the list
    Feedback::click();
    if (i != _sel) { _sel = i; drawList(); }
  } else if (HIT_UP.contains(x, y)) {
    if (_sel <= 0) { Feedback::refuse(); return; }
    Feedback::click();
    _sel--;
    if (_sel < _top) _top = _sel;
    drawList();
  } else if (HIT_DOWN.contains(x, y)) {
    if (_sel < 0 || _sel >= _count - 1) { Feedback::refuse(); return; }
    Feedback::click();
    _sel++;
    if (_sel >= _top + ROWS) _top = _sel - ROWS + 1;
    drawList();
  } else if (BTN_INST.contains(x, y)) {
    if (_sel < 0) { Feedback::refuse(); return; }
    Feedback::click();
    button(BTN_INST, "Checking file...", true, false);
    const SdFirmwareUpdate::Result r =
        SdFirmwareUpdate::check(_sd, _files[_sel], &_size, _newVersion, sizeof(_newVersion));
    if (r == SdFirmwareUpdate::Result::OpenFailed) {   // card pulled since the list was read
      scan();
      drawMain();
      return;
    }
    if (r != SdFirmwareUpdate::Result::Ok) {
      snprintf(_result, sizeof(_result), "%s", SdFirmwareUpdate::message(r));
      _log.record("FW", "SD file %s refused: %s", _files[_sel], _result);
      _mode = Mode::Result;
    } else {
      _mode = Mode::Confirm;
    }
    drawDialog();
  } else if (Feedback::hit(HIT_SD, x, y)) {
    _log.setSd(!_log.sdEnabled());
    drawLogRows();
  } else if (HIT_SND.contains(x, y)) {
    // Clicks either way: before switching off, after switching on.
    const bool on = !Feedback::sound();
    if (!on) Feedback::click();
    Feedback::setSound(on);
    if (on) Feedback::click();
    drawLogRows();
  } else if (Feedback::hit(ROW_USB, x, y)) {
    _log.setUsb(!_log.usbEnabled());
    drawLogRows();
  }
}

void SetupPage::tapDialog(int x, int y) {
  if (Feedback::hit(BTN_LEFT, x, y)) {      // Cancel / OK
    if (_mode != Mode::Result) _log.record("FW", "SD install of %s cancelled", _newVersion);
    _mode = Mode::Main;
    drawMain();
  } else if (_mode == Mode::Confirm && Feedback::hit(BTN_RIGHT, x, y)) {
    if (FwImage::compare(_newVersion, _version) < 0) {   // older: ask again
      _mode = Mode::ConfirmOlder;
      drawDialog();
    } else {
      install();
    }
  } else if (_mode == Mode::ConfirmOlder && Feedback::hit(BTN_RIGHT, x, y)) {
    install();
  }
}

void SetupPage::onProgress(void* self, int pct) {
  SetupPage* p = static_cast<SetupPage*>(self);
  if (pct == p->_lastPct) return;
  p->_lastPct = pct;
  const int w = (PROGRESS.w - 4) * pct / 100;
  M5.Display.fillRect(PROGRESS.x + 2, PROGRESS.y + 2, w, PROGRESS.h - 4, COL_BLUE_LINE);
  char buf[16];
  snprintf(buf, sizeof(buf), "Writing %d %%", pct);
  text(&fonts::Font2, buf, DIALOG.x + DIALOG.w / 2, PROGRESS.y + PROGRESS.h + 12, middle_center,
       TFT_WHITE, 0x0841, 120);
}

// Blocking: the page manager isn't running while the image is written.
void SetupPage::install() {
  _log.record("FW", "SD install of %s from %s started, running %s", _newVersion, _files[_sel], _version);
  _log.flushSd();
  M5.Display.fillRect(BTN_LEFT.x, BTN_LEFT.y, BTN_RIGHT.x + BTN_RIGHT.w - BTN_LEFT.x, BTN_LEFT.h, 0x0841);
  M5.Display.drawRect(PROGRESS.x, PROGRESS.y, PROGRESS.w, PROGRESS.h, TFT_LIGHTGREY);
  _lastPct = -1;
  onProgress(this, 0);

  const SdFirmwareUpdate::Result r = SdFirmwareUpdate::install(_sd, _files[_sel], onProgress, this);
  if (r == SdFirmwareUpdate::Result::Ok) {
    _log.record("FW", "Installed %s (was %s), restarting", _newVersion, _version);
    text(&fonts::Font2, "Installed. Restarting...", DIALOG.x + DIALOG.w / 2,
         PROGRESS.y + PROGRESS.h + 12, middle_center, TFT_GREEN, 0x0841, 200);
    _log.flushSd();
    delay(1500);
    ESP.restart();
  }
  snprintf(_result, sizeof(_result), "%s", SdFirmwareUpdate::message(r));
  _log.record("FW", "SD install of %s failed: %s, %s kept", _newVersion, _result, _version);
  _mode = Mode::Result;
  drawDialog();
}
