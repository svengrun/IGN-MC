// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ConfigPage.h"
#include <M5Unified.h>
#include <math.h>
#include <string.h>
#include "Geometry.h"

namespace {
constexpr uint32_t DRAW_EVERY_MS   = 200;
constexpr uint32_t RESULT_SHOW_MS  = 5000;   // "Written" / "Write failed" in the title
constexpr float    PROP_LIMIT_DEG  = 2.0f;

using F = ConfigPoller::Field;
constexpr F FIELD[] = {ConfigPoller::SHIFT, ConfigPoller::MAX_ADV, ConfigPoller::MAX_RPM, ConfigPoller::PROP};
enum Row { SHIFT, MAX_ADV, MAX_RPM, PROP };
constexpr const char* LABEL[] = {"Shift deg", "Max adv deg", "Max RPM", "Prop angle"};

constexpr int LABEL_X = 4;
constexpr int COL_X[2] = {164, 266};      // value column centres
constexpr int CELL_W = 96, CELL_H = 36;
constexpr int HEADER_Y = 28;
constexpr int TITLE_W = 108;
constexpr int ROW_STEP = 46;                // > CELL_H + 2, so cells never touch the divider lines
constexpr int ROW_Y[] = {62, 62 + ROW_STEP, 62 + 2 * ROW_STEP, 62 + 3 * ROW_STEP};

void text(const lgfx::IFont* font, const char* s, int x, int y, uint8_t datum,
          uint16_t fg, uint16_t bg, int pad = 0) {
  M5.Display.setFont(font);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(datum);
  M5.Display.setTextColor(fg, bg);
  M5.Display.setTextPadding(pad);
  M5.Display.drawString(s, x, y);
  M5.Display.setTextPadding(0);
}
}  // namespace

void ConfigPage::onEnter() {
  for (auto& row : _cells)
    for (Cell& c : row) c = Cell();
  _title = -1;
  drawStatic();
  _poller.start();
  _lastDraw = 0;
}

void ConfigPage::repaint() {
  for (auto& row : _cells)
    for (Cell& c : row) c = Cell();
  _title = -1;
  drawStatic();
  _lastDraw = 0;
}

void ConfigPage::update() {
  if (millis() - _lastDraw < DRAW_EVERY_MS) return;
  _lastDraw = millis();
  drawTitle();
  drawCells();
}

// Red when both sides have a value and they differ. Prop angle: more than
// 2 deg apart the short way around the circle, so 359 and 1 are 2 deg apart.
bool ConfigPage::mismatch(int row) const {
  const F f = FIELD[row];
  if (!_poller.live(0) || !_poller.live(1) || !_poller.have(0, f) || !_poller.have(1, f)) return false;
  if (row == SHIFT)   // in steps: 0x00 and 0xFF both mean 0
    return Emag::shiftSteps(_poller.raw(0, f)) != Emag::shiftSteps(_poller.raw(1, f));
  if (row != PROP) return _poller.raw(0, f) != _poller.raw(1, f);
  float d = fabsf(Emag::propAngleDeg(_poller.raw(0, f)) - Emag::propAngleDeg(_poller.raw(1, f)));
  d = fmodf(d, 360.0f);
  if (d > 180.0f) d = 360.0f - d;
  return d > PROP_LIMIT_DEG;
}

void ConfigPage::drawStatic() {
  text(&fonts::FreeSansBold9pt7b, "LEFT", COL_X[0], HEADER_Y, middle_center, TFT_WHITE, TFT_BLACK);
  text(&fonts::FreeSansBold9pt7b, "RIGHT", COL_X[1], HEADER_Y, middle_center, TFT_WHITE, TFT_BLACK);
  for (int r = 0; r < ROWS; r++) {
    text(&fonts::FreeSans9pt7b, LABEL[r], LABEL_X, ROW_Y[r], middle_left, TFT_WHITE, TFT_BLACK);
    if (r) M5.Display.drawFastHLine(LABEL_X, ROW_Y[r] - ROW_STEP / 2, Layout::SCREEN_W - 2 * LABEL_X, TFT_DARKGREY);
  }
}

// "Config", or the state of a write from the web page.
void ConfigPage::drawTitle() {
  using W = ConfigPoller::WriteState;
  const W w = _poller.writeState();
  int state = 0;
  if (w == W::Writing || w == W::Verifying) state = 1;
  else if ((w == W::Done || w == W::Failed) && millis() - _poller.writeEndMs() < RESULT_SHOW_MS)
    state = w == W::Done ? 2 : 3;
  if (state == _title) return;
  _title = state;
  static constexpr const char* TEXT[] = {"Config", "Writing", "Written", "Write failed"};
  static constexpr uint16_t COLOR[] = {TFT_WHITE, TFT_YELLOW, TFT_GREEN, TFT_RED};
  text(&fonts::FreeSansBold9pt7b, TEXT[state], LABEL_X, HEADER_Y, middle_left, COLOR[state], TFT_BLACK, TITLE_W);
}

void ConfigPage::drawCells() {
  char buf[12];
  for (int row = 0; row < ROWS; row++) {
    bool red = mismatch(row);
    for (int side = 0; side < 2; side++) {
      const F f = FIELD[row];
      if (!_poller.live(side) || !_poller.have(side, f)) {
        drawCell(row, side, "--", false);
        continue;
      }
      uint8_t v = _poller.raw(side, f);
      switch (row) {
        case SHIFT:   snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(Emag::shiftSteps(v))); break;
        case MAX_ADV: snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(v)); break;
        case MAX_RPM: snprintf(buf, sizeof(buf), "%u", Emag::rpmLimit(v)); break;
        default:      snprintf(buf, sizeof(buf), "%.1f", Emag::propAngleDeg(v)); break;
      }
      drawCell(row, side, buf, red);
    }
  }
}

void ConfigPage::drawCell(int row, int side, const char* s, bool red) {
  Cell& c = _cells[row][side];
  if (c.drawn && c.red == red && strcmp(c.text, s) == 0) return;
  bool refill = !c.drawn || c.red != red;
  c.drawn = true;
  c.red = red;
  strncpy(c.text, s, sizeof(c.text) - 1);

  const int x = COL_X[side], y = ROW_Y[row];
  const uint16_t bg = red ? TFT_RED : TFT_BLACK;
  if (refill) M5.Display.fillRoundRect(x - CELL_W / 2, y - CELL_H / 2, CELL_W, CELL_H, 6, bg);
  text(&fonts::FreeSans12pt7b, s, x, y, middle_center, TFT_WHITE, bg, CELL_W - 8);
}
