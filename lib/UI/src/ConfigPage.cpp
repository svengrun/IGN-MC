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
constexpr uint32_t FAIL_SHOW_MS    = 8000;   // why a write failed, in the banner
constexpr uint32_t ONE_SIDE_MS     = 5000;   // only one ignition answers: said after this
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

// The banner over the title row, and its button.
constexpr Rect BANNER     = {0, 0, 320, 40};
constexpr Rect BUTTON     = {186, 5, 128, 30};
constexpr Rect HIT_BUTTON = {178, 0, 142, 44};      // larger than drawn (touches land low), to the right
                                                    // edge (touches read x = 319 there), down to the cells
constexpr uint32_t ARM_MS = 3000;                   // second tap within this
const uint16_t RED_BG  = 0xC800;                    // #C80000: pure red (#B71C1C looked pale on the Core2)
const uint16_t BLUE_BG = 0x2A73;
const uint16_t BOX_RED = TFT_RED;
constexpr int BOX_OUT = 4;                          // red box: 2 px wide, 2 px outside the cell
constexpr int TITLE_W = 136;

using Widgets::text;
}  // namespace

void ConfigPage::onEnter() {
  _banner = Banner();
  _armedAt = 0;
  _enterMs = millis();
  _refused = "";
  for (auto& row : _cells)
    for (Cell& c : row) c = Cell();
  _title = -1;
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
  drawStatic();
  if (_banner.line[0][0]) drawBanner();
  _lastDraw = 0;
}

bool ConfigPage::Banner::operator==(const Banner& o) const {
  return !strcmp(line[0], o.line[0]) && !strcmp(line[1], o.line[1]) && bg == o.bg && action == o.action && sides == o.sides;
}

// What of these sides isn't BASE, for the banner's second line. Fields without a row by name.
void ConfigPage::differing(char* out, size_t len, uint8_t sides) const {
  static constexpr F HIDDEN[] = {ConfigPoller::DELAY, ConfigPoller::PPR, ConfigPoller::LED};
  uint8_t any = 0;
  int boxes = 0, count = 0, side = 0;
  F field = HIDDEN[0];
  for (int i = 0; i < 2; i++) {
    if (!(sides >> i & 1)) continue;
    const uint8_t m = _base.diffMask(i);
    any |= m;
    for (F f : FIELD) if (f != ConfigPoller::PROP) boxes += m >> f & 1;
    for (F f : HIDDEN) if (m >> f & 1) { count++; side = i; field = f; }
  }
  BaseConfig::Values v;
  if (count == 1 && _base.readValues(side, v)) {
    char now[8], base[8];
    BaseConfig::valueText(now, sizeof(now), field, v);
    BaseConfig::valueText(base, sizeof(base), field, _base.base());
    snprintf(out, len, "%s %s, BASE %s", field == ConfigPoller::LED ? "LED" : BaseConfig::fieldName(field), now, base);
  } else if (count) {
    snprintf(out, len, "Not BASE:%s%s%s", any >> ConfigPoller::DELAY & 1 ? " delay" : "",
             any >> ConfigPoller::PPR & 1 ? " ppr" : "", any >> ConfigPoller::LED & 1 ? " LED" : "");
  } else {
    snprintf(out, len, boxes == 1 ? "See the red box" : "See the red boxes");
  }
}

void ConfigPage::failed(Banner& b) const {
  if (_refused[0] && millis() - _refusedMs < FAIL_SHOW_MS) {
    snprintf(b.line[0], sizeof(b.line[0]), "Not done");
    snprintf(b.line[1], sizeof(b.line[1]), "%s", _refused);
    return;
  }
  if (_poller.writeState() != ConfigPoller::WriteState::Failed || millis() - _poller.writeEndMs() >= FAIL_SHOW_MS) return;
  snprintf(b.line[0], sizeof(b.line[0]), "%s", _poller.restoring() ? "Not back on BASE" : "Write failed");
  // "Left start delay not confirmed: left not stored, ...": the first part, as short as it goes
  snprintf(b.line[1], sizeof(b.line[1]), "%s", _poller.writeMessage());
  if (char* p = strpbrk(b.line[1], ":(")) *p = 0;
  if (char* p = strstr(b.line[1], " not confirmed")) strcpy(p, " not taken");   // fits beside the button
}

void ConfigPage::wanted(Banner& b) const {
  if (_poller.writing()) return;                   // the title shows it
  auto lines = [&](const char* a, const char* c) {
    snprintf(b.line[0], sizeof(b.line[0]), "%s", a);
    snprintf(b.line[1], sizeof(b.line[1]), "%s", c);
  };
  if (!_base.have()) {
    b.bg = BLUE_BG;
    b.fg = TFT_WHITE;
    const bool l = _poller.complete(0), r = _poller.complete(1);
    const bool one = !_poller.fitted(0) || !_poller.fitted(1);
    if (_base.sidesEqual()) {
      lines("No BASE stored", "Take these values?");
      b.action = Action::StoreBase;
    } else if ((l && r) || (one && (l || r))) {
      lines("No BASE stored", _base.canTake(0) || _base.canTake(1) ? "Sides differ: choose on the web page"
                                                                  : "These values can't be BASE");
    } else if (!one && l != r && _poller.live(0) != _poller.live(1) && millis() - _enterMs > ONE_SIDE_MS) {
      lines("No BASE stored", _poller.live(0) ? "Only left answers: use the web page" : "Only right answers: use the web page");
    } else {
      lines("No BASE stored", "Reading the ignitions");
    }
    return;
  }
  b.fg = TFT_WHITE;
  b.bg = RED_BG;
  if (const uint8_t sides = _base.toWrite()) {
    b.action = Action::WriteBase;
    b.sides = sides;
    if (!_base.diffMask(0) && !_base.diffMask(1)) {   // runs BASE, but its last write wasn't finished
      lines(sides == 3 ? "BASE not stored" : sides == 2 ? "Right: not stored" : "Left: not stored", "Last write failed");
      return;
    }
    lines(sides == 3 ? "Both not on BASE" : sides == 2 ? "Right not on BASE" : "Left not on BASE", "");
    differing(b.line[1], sizeof(b.line[1]), sides);
    return;
  }
  const BaseConfig::Set l = _base.run(0), r = _base.run(1), U = PresetSwitch::UNKNOWN, B = PresetSwitch::BASE;
  if ((l == U || l == B) && (r == U || r == B)) { b = Banner(); return; }
  b.action = Action::BackToBase;
  if (l != U && r != U && l != r) {
    lines("Sides differ", "");
    snprintf(b.line[1], sizeof(b.line[1]), "Left %s, right %s", _base.name(l), _base.name(r));
    M5.Display.setFont(&fonts::Font2);
    M5.Display.setTextSize(1);
    if (M5.Display.textWidth(b.line[1]) > BUTTON.x - 10)
      snprintf(b.line[1], sizeof(b.line[1]), "L %s, R %s", _base.name(l), _base.name(r));
    return;
  }
  b.bg = TFT_YELLOW;
  b.fg = TFT_BLACK;
  snprintf(b.line[0], sizeof(b.line[0]), "%s %s", l == r ? "Running" : l != U ? "Left runs" : "Right runs", _base.name(l != U ? l : r));
}

void ConfigPage::update() {
  if (millis() - _lastDraw < DRAW_EVERY_MS) return;
  _lastDraw = millis();
  if (_fitted != (_poller.fitted(0) | _poller.fitted(1) << 1)) {   // changed on the web page
    drawStatic();
    if (_banner.line[0][0]) drawBanner();
  }
  Banner b;
  wanted(b);
  if (b.action != Action::None) failed(b);
  if (!(b == _banner)) {
    _banner = b;
    _armedAt = 0;
    if (b.line[0][0]) drawBanner();
    else {                                         // the title row again
      M5.Display.fillRect(BANNER.x, BANNER.y, BANNER.w, BANNER.h, TFT_BLACK);
      _title = -1;
      drawStatic();
    }
  } else if (_armedAt && millis() - _armedAt >= ARM_MS) {   // second tap didn't come
    _armedAt = 0;
    drawBanner();
  }
  if (!_banner.line[0][0]) drawTitle();
  drawCells();
}

void ConfigPage::onTap(int x, int y) {
  if (_banner.action == Action::None || x < HIT_BUTTON.x || y >= HIT_BUTTON.y + HIT_BUTTON.h) return;
  if (!_armedAt) {                                 // first tap: ask again
    Feedback::click();
    _armedAt = millis() | 1;
    drawBanner();
    return;
  }
  _armedAt = 0;
  bool ok = false;
  const char* why = "";
  switch (_banner.action) {
    case Action::StoreBase:  ok = _base.sidesEqual() && _base.take(_poller.fitted(0) ? 0 : 1, &why); break;
    case Action::WriteBase:                        // only what the banner said
      why = "Changed: look again";
      ok = _base.toWrite() == _banner.sides && _base.write(_banner.sides, &why);
      break;
    case Action::BackToBase: ok = _base.backToBase(&why); break;
    default: break;
  }
  if (ok) Feedback::click(); else Feedback::refuse();
  _refused = ok ? "" : why;
  _refusedMs = millis();
  drawBanner();
  _lastDraw = 0;                                   // the change at once
}

void ConfigPage::drawBanner() {
  const Banner& b = _banner;
  const bool sure = _armedAt != 0;
  const int w = b.action == Action::None ? Layout::SCREEN_W - 12 : BUTTON.x - 10;
  M5.Display.fillRect(BANNER.x, BANNER.y, BANNER.w, BANNER.h, b.bg);
  const char* one = b.line[0];
  const char* two = b.line[1];
  M5.Display.setFont(&fonts::FreeSansBold9pt7b);
  const bool wide = M5.Display.textWidth(one) > w;
  text(wide ? (const lgfx::IFont*)&fonts::Font2 : &fonts::FreeSansBold9pt7b, one, 6, two[0] ? 13 : 20, middle_left, b.fg, b.bg);
  if (two[0]) {                                    // never under the button
    char fit[sizeof(b.line[1])];
    snprintf(fit, sizeof(fit), "%s", two);
    M5.Display.setFont(&fonts::Font2);
    M5.Display.setTextSize(1);
    for (size_t n = strlen(fit); n && M5.Display.textWidth(fit) > w; ) fit[--n] = 0;
    text(&fonts::Font2, fit, 6, 30, middle_left, b.fg, b.bg);
  }
  if (b.action == Action::None) return;
  const uint16_t bg = !sure ? BLUE_BG : b.bg == TFT_YELLOW ? (uint16_t)TFT_BLACK : (uint16_t)TFT_YELLOW;
  const uint16_t fg = !sure ? (uint16_t)TFT_WHITE : b.bg == TFT_YELLOW ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_BLACK;
  M5.Display.fillRoundRect(BUTTON.x, BUTTON.y, BUTTON.w, BUTTON.h, 5, bg);
  if (b.bg != TFT_YELLOW) M5.Display.drawRoundRect(BUTTON.x, BUTTON.y, BUTTON.w, BUTTON.h, 5, TFT_WHITE);
  text(&fonts::FreeSans9pt7b, sure ? "Sure?" : b.action == Action::StoreBase ? "Store as BASE"
       : b.action == Action::WriteBase ? "Write BASE" : "Back to BASE",
       BUTTON.x + BUTTON.w / 2, BUTTON.y + BUTTON.h / 2, middle_center, fg, bg);
}

// Red when both sides have a value and they differ: the settings only without a BASE (else
// they are compared with that). Prop angle: more than
// 2 deg apart the short way around the circle, so 359 and 1 are 2 deg apart.
bool ConfigPage::mismatch(int row) const {
  const F f = FIELD[row];
  if (row != PROP && _base.have()) return false;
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
  _fitted = _poller.fitted(0) | _poller.fitted(1) << 1;
  text(&fonts::FreeSansBold9pt7b, "LEFT", COL_X[0], HEADER_Y, middle_center, _fitted & 1 ? TFT_WHITE : TFT_DARKGREY, TFT_BLACK);
  text(&fonts::FreeSansBold9pt7b, "RIGHT", COL_X[1], HEADER_Y, middle_center, _fitted & 2 ? TFT_WHITE : TFT_DARKGREY, TFT_BLACK);
  for (int r = 0; r < ROWS; r++) {
    text(&fonts::FreeSans9pt7b, LABEL[r], LABEL_X, ROW_Y[r], middle_left, TFT_WHITE, TFT_BLACK);
    if (r) M5.Display.drawFastHLine(LABEL_X, ROW_Y[r] - ROW_STEP / 2, Layout::SCREEN_W - 2 * LABEL_X, TFT_DARKGREY);
  }
}

// "Config", or the state of a write. A failed one stays until the next.
void ConfigPage::drawTitle() {
  using W = ConfigPoller::WriteState;
  const W w = _poller.writeState();
  int state = 0;
  if (w == W::Writing) state = 1;
  else if (w == W::Done && millis() - _poller.writeEndMs() < RESULT_SHOW_MS) state = 2;
  else if (w == W::Failed) state = 3;
  if (state == _title) return;
  _title = state;
  const char* const TEXT[] = {"Config", _poller.restoring() ? "Going back" : "Writing",
                              !_poller.restoring() ? "Written" : _poller.absent() == 1 ? "Right on BASE" : _poller.absent() == 2 ? "Left on BASE" : "On BASE",
                              "Write failed"};
  static constexpr uint16_t COLOR[] = {TFT_WHITE, TFT_YELLOW, TFT_GREEN, TFT_RED};
  M5.Display.fillRect(LABEL_X, HEADER_Y - 10, TITLE_W, 20, TFT_BLACK);
  text(&fonts::FreeSansBold9pt7b, TEXT[state], LABEL_X, HEADER_Y, middle_left, COLOR[state], TFT_BLACK);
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
      // Not BASE: what BASE has, under the value. Both on the same preset: its values yellow.
      char sub[20] = "";
      const uint8_t v = _poller.raw(side, f);
      const bool differs = row != PROP && _base.have() && (_base.diffMask(side) >> f & 1);
      const bool off = differs && _banner.bg == TFT_YELLOW;
      if (differs && !off) {
        char base[8];
        BaseConfig::valueText(base, sizeof(base), f, _base.base());
        snprintf(sub, sizeof(sub), "BASE %s", base);
      }
      switch (row) {
        case SHIFT:   snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(Emag::shiftSteps(v))); break;
        case MAX_ADV: snprintf(buf, sizeof(buf), "%.1f", Emag::stepsToDeg(v)); break;
        case MAX_RPM: snprintf(buf, sizeof(buf), "%u", Emag::rpmLimit(v)); break;
        default:      snprintf(buf, sizeof(buf), "%.1f", Emag::propAngleDeg(v)); break;
      }
      drawCell(row, side, buf, red, sub, off);
    }
  }
}

// sub = "BASE X" or "". With it the value moves up and sub goes under it; on a black cell also a red box around it.
void ConfigPage::drawCell(int row, int side, const char* s, bool red, const char* sub, bool off) {
  Cell& c = _cells[row][side];
  if (c.drawn && c.red == red && c.off == off && strcmp(c.sub, sub) == 0 && strcmp(c.text, s) == 0) return;
  const bool boxed = sub[0] != 0, frame = boxed && !red;
  const bool refill = !c.drawn || c.red != red || boxed || c.sub[0];
  // Draw the box on every fresh draw of a boxed cell; erase it (black) only where one is
  // on screen (c.frame, kept by repaint()): the two columns' boxes overlap by 2 px, so
  // erasing an undrawn box cut the other side's box.
  const bool reframe = frame ? (!c.drawn || !c.frame) : c.frame;
  c.drawn = true;
  c.red = red;
  c.off = off;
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
    text(&fonts::FreeSans12pt7b, s, x, y, middle_center, off && !red ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_WHITE, bg, CELL_W - 8);
    return;
  }
  text(&fonts::FreeSans12pt7b, s, x, y - 7, middle_center, red ? (uint16_t)TFT_WHITE : (uint16_t)TFT_RED, bg);
  text(&fonts::Font2, sub, x, y + 10, middle_center,
       red ? M5.Display.color565(255, 224, 224) : M5.Display.color565(255, 138, 128), bg);
}
