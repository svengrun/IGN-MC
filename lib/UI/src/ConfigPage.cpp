// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ConfigPage.h"
#include <M5Unified.h>
#include <math.h>
#include <string.h>
#include "Feedback.h"
#include "Geometry.h"
#include "Widgets.h"

namespace {
constexpr uint32_t DRAW_EVERY_MS   = 200;
constexpr uint32_t RESULT_SHOW_MS  = 5000;   // "Written" in the title
constexpr float    PROP_LIMIT_DEG  = 2.0f;

using F = ConfigPoller::Field;
constexpr F FIELD[] = {ConfigPoller::SHIFT, ConfigPoller::MAX_ADV, ConfigPoller::MAX_RPM, ConfigPoller::PROP};
enum Row { SHIFT, MAX_ADV, MAX_RPM, PROP };
constexpr const char* LABEL[] = {"ADV shift", "Max ADV", "Max RPM", "Prop angle"};

constexpr int LABEL_X = 4;
constexpr int COL_X[2] = {164, 266};      // value column centres
constexpr int CELL_W = 96, CELL_H = 36;
constexpr int HEADER_Y = 28;
constexpr int ROW_STEP = 46;                // > CELL_H + 2, so cells never touch the divider lines
constexpr int ROW_Y[] = {62, 62 + ROW_STEP, 62 + 2 * ROW_STEP, 62 + 3 * ROW_STEP};

// Stored check (not as last written): a banner over the title row until closed
// (once per power-up), and the written value under the reading in the cell.
// Banner buttons: Close (a tap anywhere else on the banner too) and Accept (two
// taps: the values read now become the reference, after a deliberate change).
constexpr Rect BANNER     = {0, 0, 320, 40};
constexpr Rect HIT_BANNER = {0, 0, 320, 44};        // larger than drawn (touches land low), down to the cells
constexpr Rect BTN_CLOSE  = {168, 5, 70, 30};
constexpr Rect BTN_ACCEPT = {244, 5, 70, 30};
constexpr Rect HIT_ACCEPT = {241, 0, 79, 44};       // to the right edge (touches read x = 319 there)
constexpr uint32_t ARM_MS = 3000;                   // second Accept tap within this
const uint16_t BANNER_BG = 0xC800;                  // #C80000: pure red (#B71C1C looked pale on the Core2)
const uint16_t TAG_BG    = 0xC800;
const uint16_t BOX_RED   = TFT_RED;
constexpr int BOX_OUT = 4;                          // red box: 2 px wide, 2 px outside the cell
constexpr int TAG_X = 66, TAG_MAX_W = 74;
constexpr uint8_t HIDDEN = (1 << ConfigPoller::DELAY) | (1 << ConfigPoller::PPR) | (1 << ConfigPoller::LED);

using Widgets::text;
}  // namespace

void ConfigPage::onEnter() {
  _banner = false;                 // shown again by update() if still unseen
  for (auto& row : _cells)
    for (Cell& c : row) c = Cell();
  _title = -1;
  _tagShown = false;
  drawStatic();
  _poller.start();
  _lastDraw = 0;
}

void ConfigPage::background() { _poller.update(); }

void ConfigPage::repaint() {
  for (auto& row : _cells)
    for (Cell& c : row) {
      const bool frame = c.frame;    // a recolor draws over the old screen: a box on it
      c = Cell();                    // must still be erased if it no longer applies
      c.frame = frame;
    }
  _title = -1;
  _tagShown = false;
  drawStatic();
  if (_banner) drawBanner();
  _lastDraw = 0;
}

void ConfigPage::update() {
  if (millis() - _lastDraw < DRAW_EVERY_MS) return;
  _lastDraw = millis();
  const uint8_t unseen = (_stored.unseen(0) ? 1 : 0) | (_stored.unseen(1) ? 2 : 0);
  if (_banner) {
    if (!unseen) closeBanner();                    // e.g. written from the web page meanwhile
    else if (unseen != _bannerSides) { _bannerSides = unseen; drawBanner(); }
  } else if (unseen) {
    _banner = true;
    _bannerSides = unseen;
    drawBanner();
  }
  if (_banner && _armedAt && millis() - _armedAt >= ARM_MS) {   // second tap didn't come
    _armedAt = 0;
    drawBanner();
  }
  if (!_banner) {
    drawTitle();
    drawTag();
  }
  drawCells();
}

void ConfigPage::onTap(int x, int y) {
  if (!_banner) return;
  if (x >= HIT_ACCEPT.x && y >= HIT_ACCEPT.y && y < HIT_ACCEPT.y + HIT_ACCEPT.h) {
    if (!_armedAt) {                               // first tap: ask again
      Feedback::click();
      _armedAt = millis();
      if (!_armedAt) _armedAt = 1;
      drawBanner();
      return;
    }
    _armedAt = 0;
    // All or nothing: every banner side needs fresh values, or none is accepted.
    bool ok = true;
    for (int i = 0; i < 2; i++)
      if ((_bannerSides & (1 << i)) && (!_poller.writable(i) || _poller.toStore(i))) ok = false;
    for (int i = 0; ok && i < 2; i++)
      if (_bannerSides & (1 << i)) ok = _stored.accept(i, 0) && ok;
    if (ok) Feedback::click(); else Feedback::refuse();   // e.g. a side not read recently
    if (ok) closeBanner(); else drawBanner();
    return;
  }
  if (!Feedback::hit(HIT_BANNER, x, y)) return;
  for (int i = 0; i < 2; i++)
    if (_bannerSides & (1 << i)) _stored.markSeen(i);
  closeBanner();
}

void ConfigPage::closeBanner() {
  _banner = false;
  _armedAt = 0;
  M5.Display.fillRect(BANNER.x, BANNER.y, BANNER.w, BANNER.h, TFT_BLACK);
  _title = -1;
  _tagShown = false;
  drawStatic();                    // the LEFT / RIGHT headers
}

void ConfigPage::drawBanner() {
  M5.Display.fillRect(BANNER.x, BANNER.y, BANNER.w, BANNER.h, BANNER_BG);
  const char* who = _bannerSides == 3 ? "Left + right" : _bannerSides == 2 ? "Right" : "Left";
  bool acc = true;                                 // all of them accepted values, not written
  for (int i = 0; i < 2; i++)
    if ((_bannerSides & (1 << i)) && !_stored.accepted(i)) acc = false;
  text(&fonts::FreeSansBold9pt7b, who, 8, 13, middle_left, TFT_WHITE, BANNER_BG);
  text(&fonts::Font2, acc ? "not as accepted" : "not as written", 8, 30, middle_left,
       M5.Display.color565(255, 224, 224), BANNER_BG);
  auto button = [](const Rect& r, const char* label, uint16_t fg, uint16_t bg) {
    M5.Display.fillRoundRect(r.x, r.y, r.w, r.h, 4, bg);
    M5.Display.drawRoundRect(r.x, r.y, r.w, r.h, 4, TFT_WHITE);
    text(&fonts::Font2, label, r.x + r.w / 2, r.y + r.h / 2, middle_center, fg, bg);
  };
  button(BTN_CLOSE, "Close", TFT_WHITE, BANNER_BG);
  if (_armedAt) button(BTN_ACCEPT, "Sure?", TFT_BLACK, TFT_YELLOW);
  else          button(BTN_ACCEPT, "Accept", TFT_WHITE, BANNER_BG);
}

// Red tag next to the title: differing fields this page doesn't show.
void ConfigPage::drawTag() {
  char tag[28] = "";
  if (_title == 0) {
    uint8_t hidden = 0;
    const char* sides = "";
    const bool l = _stored.result(0) == StoredCheck::Result::Differs && (_stored.diffMask(0) & HIDDEN);
    const bool r = _stored.result(1) == StoredCheck::Result::Differs && (_stored.diffMask(1) & HIDDEN);
    if (l) hidden |= _stored.diffMask(0) & HIDDEN;
    if (r) hidden |= _stored.diffMask(1) & HIDDEN;
    sides = l && r ? "L+R" : l ? "L" : r ? "R" : "";
    if (hidden) {
      char names[20] = "";
      int count = 0;
      if (hidden & (1 << ConfigPoller::DELAY)) { strcat(names, "delay"); count++; }
      if (hidden & (1 << ConfigPoller::PPR))   { strcat(names, count ? ",ppr" : "ppr"); count++; }
      if (hidden & (1 << ConfigPoller::LED))   { strcat(names, count ? ",LED" : "LED"); count++; }
      snprintf(tag, sizeof(tag), "%s: %s", sides, names);
      M5.Display.setFont(&fonts::Font2);
      if (M5.Display.textWidth(tag) + 8 > TAG_MAX_W) snprintf(tag, sizeof(tag), "%s: +%d", sides, count);
    }
  }
  if (_tagShown && strcmp(tag, _tag) == 0) return;
  _tagShown = true;
  M5.Display.fillRect(TAG_X, HEADER_Y - 10, TAG_MAX_W, 20, TFT_BLACK);
  strcpy(_tag, tag);
  if (!tag[0]) return;
  M5.Display.setFont(&fonts::Font2);
  const int w = M5.Display.textWidth(tag) + 8;
  M5.Display.fillRoundRect(TAG_X, HEADER_Y - 9, w, 18, 3, TAG_BG);
  text(&fonts::Font2, tag, TAG_X + w / 2, HEADER_Y, middle_center, TFT_WHITE, TAG_BG);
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
  if (w == W::Writing) state = 1;
  else if (w == W::Done && millis() - _poller.writeEndMs() < RESULT_SHOW_MS) state = 2;
  else if (_poller.incomplete()) state = 3;   // stays until written again (no tag meanwhile: same place)
  if (state == _title) return;
  _title = state;
  static constexpr const char* TEXT[] = {"Config", "Writing", "Written", "Write failed"};
  static constexpr uint16_t COLOR[] = {TFT_WHITE, TFT_YELLOW, TFT_GREEN, TFT_RED};
  M5.Display.fillRect(LABEL_X, HEADER_Y - 10, TAG_X + TAG_MAX_W - LABEL_X, 20, TFT_BLACK);   // title and tag
  text(&fonts::FreeSansBold9pt7b, TEXT[state], LABEL_X, HEADER_Y, middle_left, COLOR[state], TFT_BLACK);
  _tag[0] = 0;                     // drawTag() draws it again; without one it leaves the place alone
  _tagShown = true;
}

void ConfigPage::drawCells() {
  char buf[12];
  for (int row = 0; row < ROWS; row++) {
    bool red = mismatch(row);
    for (int side = 0; side < 2; side++) {
      const F f = FIELD[row];
      if (!_poller.live(side) || !_poller.have(side, f)) {
        drawCell(row, side, "--", false, "");
        continue;
      }
      // Not as last written (the check at power-up): "written X" under the value until the next write.
      char sub[20] = "";
      if (row != PROP && _stored.result(side) == StoredCheck::Result::Differs &&
          ((_stored.diffMask(side) >> f) & 1)) {
        const StoredCheck::Values& w = _stored.written(side);
        const char* as = _stored.accepted(side) ? "accepted" : "written";
        if (row == SHIFT)        snprintf(sub, sizeof(sub), "%s %.1f", as, Emag::stepsToDeg(w.shift));
        else if (row == MAX_ADV) snprintf(sub, sizeof(sub), "%s %.1f", as, Emag::stepsToDeg(w.maxAdv));
        else                     snprintf(sub, sizeof(sub), "%s %u", as, Emag::rpmLimit(w.maxRpm));
      }
      uint8_t v = _poller.raw(side, f);
      switch (row) {
        case SHIFT:   snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(Emag::shiftSteps(v))); break;
        case MAX_ADV: snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(v)); break;
        case MAX_RPM: snprintf(buf, sizeof(buf), "%u", Emag::rpmLimit(v)); break;
        default:      snprintf(buf, sizeof(buf), "%.1f", Emag::propAngleDeg(v)); break;
      }
      drawCell(row, side, buf, red, sub);
    }
  }
}

// sub = "written X" (stored check) or "". With it the value moves up and the
// written value goes under it; on a black cell also a red box around it.
void ConfigPage::drawCell(int row, int side, const char* s, bool red, const char* sub) {
  Cell& c = _cells[row][side];
  if (c.drawn && c.red == red && strcmp(c.sub, sub) == 0 && strcmp(c.text, s) == 0) return;
  const bool boxed = sub[0] != 0, frame = boxed && !red;
  const bool refill = !c.drawn || c.red != red || boxed || c.sub[0];
  // Draw the box on every fresh draw of a boxed cell; erase it (black) only where one is
  // on screen (c.frame, kept by repaint()): the two columns' boxes overlap by 2 px, so
  // erasing an undrawn box cut the other side's box.
  const bool reframe = frame ? (!c.drawn || !c.frame) : c.frame;
  c.drawn = true;
  c.red = red;
  c.frame = frame;
  strncpy(c.text, s, sizeof(c.text) - 1);
  strncpy(c.sub, sub, sizeof(c.sub) - 1);

  const int x = COL_X[side], y = ROW_Y[row];
  const uint16_t bg = red ? TFT_RED : TFT_BLACK;
  if (refill) M5.Display.fillRoundRect(x - CELL_W / 2, y - CELL_H / 2, CELL_W, CELL_H, 6, bg);
  if (reframe)   // red box 2 px outside the cell, 2 px wide (drawn black to remove it)
    for (int t = 0; t < 2; t++)
      M5.Display.drawRoundRect(x - CELL_W / 2 - BOX_OUT + t, y - CELL_H / 2 - BOX_OUT + t,
                               CELL_W + 2 * (BOX_OUT - t), CELL_H + 2 * (BOX_OUT - t), 8 - t,
                               frame ? BOX_RED : (uint16_t)TFT_BLACK);
  if (reframe && !frame && _cells[row][1 - side].frame)
    _cells[row][1 - side].drawn = false;   // the erase cut its box: draw that cell again
  if (!boxed) {
    text(&fonts::FreeSans12pt7b, s, x, y, middle_center, TFT_WHITE, bg, CELL_W - 8);
    return;
  }
  text(&fonts::FreeSans12pt7b, s, x, y - 7, middle_center, red ? (uint16_t)TFT_WHITE : (uint16_t)TFT_RED, bg);
  text(&fonts::Font2, sub, x, y + 10, middle_center,
       red ? M5.Display.color565(255, 224, 224) : M5.Display.color565(255, 138, 128), bg);
}
