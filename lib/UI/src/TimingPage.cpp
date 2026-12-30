// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TimingPage.h"
#include <M5Unified.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>
#include "Feedback.h"
#include "Geometry.h"
#include "Widgets.h"

using Widgets::text;
using PS = PresetSwitch;

namespace {
constexpr uint32_t DRAW_EVERY_MS = 200;
constexpr int COL_X[2] = {80, 240};
constexpr int NAME_Y = 11, ADV_Y = 46, RPM_Y = 87, LINE_Y = 116;
constexpr int LINE_H = 32;                    // 100..131: one line, or two small ones
constexpr int BTN_Y = 134, BTN_W = 102, BTN_H = 86, BTN_STEP = 105, BTN_X0 = 4;
constexpr int HIT_Y = 128;                    // touch areas: the whole width, no gaps
constexpr uint16_t BASE_BLUE = 0x2A73, GREY = 0x8410, DIM_FRAME = 0x4208;

// The largest of the fonts that fits.
const lgfx::IFont* fit(const char* s, int w, std::initializer_list<const lgfx::IFont*> fonts) {
  const lgfx::IFont* last = nullptr;
  M5.Display.setTextSize(1);
  for (const lgfx::IFont* f : fonts) {
    last = f;
    M5.Display.setFont(f);
    if (M5.Display.textWidth(s) <= w) break;
  }
  return last;
}
}  // namespace

// Engine running or stopped: on the ground the presets can be tried (the switch refuses
// while cranking). The page runs the stream itself; Config takes the ports back.
bool TimingPage::available() const {
  return _timing.available();
}

void TimingPage::onEnter() {
  _shown = true;
  _enterMs = millis();
  _armed = -1;
  _emag.ensureStream();
  repaint();
}

void TimingPage::background() {
  _timing.update(_emag.streaming());
  _td.setSwitching(_timing.switching());
}

void TimingPage::repaint() {
  for (Look& l : _look) l.drawn = false;
  drawStatic();
  _lastDraw = 0;
}

void TimingPage::drawStatic() {
  text(&fonts::Font2, "RPM", Layout::SCREEN_W / 2, RPM_Y, middle_center, TFT_LIGHTGREY);
}

bool TimingPage::differ() const {
  const PS& s = _timing.sw();
  if (_timing.switching()) return false;
  const PS::Set l = s.running(0), r = s.running(1);
  return l == PS::OTHER || r == PS::OTHER || (l != r && l != PS::UNKNOWN && r != PS::UNKNOWN) ||
         (s.state() == PS::State::Failed && l != r && s.fitted(0) && s.fitted(1));
}

bool TimingPage::failShown() const {
  return _timing.sw().state() == PS::State::Failed && (differ() || millis() - _failMs < FAIL_MS);
}

bool TimingPage::readingCut() const {
  const PS& s = _timing.sw();
  return ((s.fitted(0) && !s.known(0)) || (s.fitted(1) && !s.known(1))) && millis() - _enterMs < READ_MS;
}

void TimingPage::update() {
  const bool sw = _timing.switching();
  if (_wasSwitching && !sw) { _failMs = millis(); _lastDraw = 0; }
  if (_wasSwitching != sw) _armed = -1;
  _wasSwitching = sw;
  if (_armed >= 0 && millis() - _armedMs >= ARM_MS) { _armed = -1; _lastDraw = 0; }
  if (_lastDraw && millis() - _lastDraw < DRAW_EVERY_MS) return;
  _lastDraw = millis() | 1;
  for (int i = 0; i < 2; i++) drawSide(i);
  drawLine();
  const PS& s = _timing.sw();
  const int8_t layout = s.have(PS::PRESET1) != s.have(PS::PRESET2) ? 2 : 3;
  if (layout != _layout) {                   // a preset added or taken away on the web page
    _layout = layout;
    M5.Display.fillRect(0, BTN_Y, 320, BTN_H, TFT_BLACK);
    for (Look& l : _look) l.drawn = false;
  }
  for (int i = 0; i < 3; i++) drawButton(i);
}

// Three buttons; with one preset in use BASE and that preset, half the width each.
bool TimingPage::slot(int i, int& x, int& w) const {
  const PS& s = _timing.sw();
  if (s.have(PS::PRESET1) == s.have(PS::PRESET2)) {
    x = BTN_X0 + i * BTN_STEP;
    w = BTN_W;
    return true;
  }
  if (i != PS::BASE && !s.have((PS::Set)i)) return false;
  w = (320 - 2 * BTN_X0 - (BTN_STEP - BTN_W)) / 2;
  x = i == PS::BASE ? BTN_X0 : 320 - BTN_X0 - w;
  return true;
}

void TimingPage::drawSide(int i) {
  char b[28];
  const bool fitted = _timing.sw().fitted(i), bad = fitted && differ();
  const uint16_t white = fitted ? TFT_WHITE : TFT_DARKGREY;
  snprintf(b, sizeof(b), bad ? "%s: %s" : "%s", i ? "RIGHT" : "LEFT",
           _timing.sideName(i));
  text(fit(b, 154, {&fonts::FreeSansBold9pt7b, &fonts::Font2}), b, COL_X[i], NAME_Y, middle_center,
       bad ? (uint16_t)TFT_RED : white, TFT_BLACK, 156);

  const bool live = _emag.live(i), off = live && _emag.frame(i).switchedOff();
  snprintf(b, sizeof(b), "%.1f", _emag.frame(i).targetAdvanceDeg());
  text(&fonts::FreeSansBold24pt7b, off ? "OFF" : live ? b : "--", COL_X[i], ADV_Y, middle_center,
       off ? (uint16_t)TFT_YELLOW : white, TFT_BLACK, 154);
  snprintf(b, sizeof(b), "%d", _emag.shownRpm(i));
  text(&fonts::FreeSans12pt7b, _emag.shownRpm(i) < 0 ? "--" : b, COL_X[i], RPM_Y, middle_center, white, TFT_BLACK, 110);
}

void TimingPage::drawLine() {
  const PS& s = _timing.sw();
  const EmagPage::TdLine td = _emag.tdLine(false);
  const char* t = td.text;
  uint16_t fg = td.fg, bg = td.bg;
  const char* why = "";
  if (td.alarm) {
  } else if (_timing.switching()) {
    const int st = s.step();
    t = st <= 0 || !s.fitted(0) || !s.fitted(1) ? "Switching..." : st == 1 ? "Switching left..." : s.message()[0] ? "Left failed, right..." : "Left done, right...";
    fg = TFT_YELLOW;
  } else if (failShown()) {
    t = s.message();
    fg = TFT_RED;
  } else if (_timing.interrupted()) {
    t = readingCut() ? "Switch interrupted: reading..." : "Switch interrupted: tap BASE twice";
    fg = readingCut() ? TFT_YELLOW : TFT_RED;
  } else if (differ()) {
    t = s.running(0) == PS::OTHER || s.running(1) == PS::OTHER ? "Not on BASE" : "Left and right run different timing";
    fg = TFT_RED;
  } else if (td.fg != TFT_RED && !_timing.allowed(s.have(PS::PRESET1) ? PS::PRESET1 : PS::PRESET2, &why)) {
    t = why;
    fg = TFT_LIGHTGREY;
  }
  const int cx = Layout::SCREEN_W / 2, w = Layout::SCREEN_W - 8;
  const lgfx::IFont* f = fit(t, w, {&fonts::FreeSans9pt7b, &fonts::Font2});
  if (M5.Display.textWidth(t) <= w) {
    M5.Display.setClipRect(0, LINE_Y - LINE_H / 2, Layout::SCREEN_W, LINE_H);
    const int h = M5.Display.fontHeight(f);
    M5.Display.fillRect(0, LINE_Y - LINE_H / 2, Layout::SCREEN_W, (LINE_H - h) / 2, TFT_BLACK);       // a second
    M5.Display.fillRect(0, LINE_Y + h / 2, Layout::SCREEN_W, LINE_H / 2 - h / 2, TFT_BLACK);          // line before
    text(f, t, cx, LINE_Y, middle_center, fg, bg, w);
    M5.Display.clearClipRect();
    return;
  }
  // Two small lines, split at the last space that fits.
  char a[112];
  snprintf(a, sizeof(a), "%s", t);
  size_t cut = 0;                             // the last space with all before it fitting
  for (size_t i = 1; a[i]; i++) {
    if (a[i] != ' ') continue;
    a[i] = 0;
    const bool fits = M5.Display.textWidth(a) <= w;
    a[i] = ' ';
    if (!fits) break;
    cut = i;
  }
  if (cut) a[cut] = 0;                        // else (no space, or the first word too wide): one clipped line
  const char* second = cut ? t + cut + 1 : "";
  M5.Display.setClipRect(4, LINE_Y - LINE_H / 2, w, LINE_H);   // a second line still too wide: cut, not off the screen
  text(f, a, cx, LINE_Y - 8, middle_center, fg, bg, w);
  text(f, second, cx, LINE_Y + 8, middle_center, fg, bg, w);
  M5.Display.clearClipRect();
}

uint16_t TimingPage::setColor(int c) {
  static const uint16_t RGB[BaseConfig::COLORS] = {TFT_YELLOW, 0x07E0, 0xFD20, 0xB01F, 0x07FF, TFT_WHITE};
  return c >= 0 && c < BaseConfig::COLORS ? RGB[c] : BASE_BLUE;
}

uint16_t TimingPage::textOn(int c) {
  return c < 0 || c == BaseConfig::PURPLE ? (uint16_t)TFT_WHITE : (uint16_t)TFT_BLACK;
}

void TimingPage::drawButton(int i) {
  int x, bw;
  if (!slot(i, x, bw)) return;
  const PS& s = _timing.sw();
  const PS::Set set = (PS::Set)i;
  Look l;
  if (s.have(set)) {
    snprintf(l.name, sizeof(l.name), "%s", _timing.name(set));
    const float shift = Emag::stepsToDeg(s.timing(set).shift);
    snprintf(l.sub, sizeof(l.sub), shift > 0 ? "%.1f / +%.1f" : "%.1f / %.1f", Emag::stepsToDeg(s.timing(set).maxAdv), shift);
  } else {
    snprintf(l.name, sizeof(l.name), "--");
  }
  const int color = _timing.color(set);
  l.frame = s.have(set) ? setColor(color) : GREY;
  l.text = TFT_WHITE;
  const bool bad = differ() || (_timing.interrupted() && !readingCut());
  if (_timing.switching()) {
    const bool target = s.target() == set;
    l.text = target ? (uint16_t)TFT_YELLOW : GREY;
    l.frame = target ? (uint16_t)TFT_YELLOW : DIM_FRAME;
  } else if (_armed == i) {
    l.text = l.frame = TFT_YELLOW;
    snprintf(l.sub, sizeof(l.sub), "Sure?");
  } else if (s.active() == set) {
    l.fill = l.frame = setColor(color);
    l.text = textOn(color);
  } else if (!_timing.allowed(set)) {
    l.text = GREY;
    l.frame = DIM_FRAME;
  } else if (bad && i == PS::BASE) {
    l.fill = l.frame = BASE_BLUE;
    snprintf(l.sub, sizeof(l.sub), "Go back");
  } else if (bad && failShown() && s.target() == set) {
    snprintf(l.sub, sizeof(l.sub), "Try again");
  }
  Look& was = _look[i];
  if (was.drawn && was.fill == l.fill && was.frame == l.frame && was.text == l.text &&
      !strcmp(was.name, l.name) && !strcmp(was.sub, l.sub)) return;
  l.drawn = true;
  was = l;
  const int cx = x + bw / 2;
  M5.Display.fillRoundRect(x, BTN_Y, bw, BTN_H, 6, l.frame);
  M5.Display.fillRoundRect(x + 2, BTN_Y + 2, bw - 4, BTN_H - 4, 4, l.fill);
  text(fit(l.name, bw - 8, {&fonts::FreeSansBold12pt7b, &fonts::FreeSansBold9pt7b, &fonts::Font2}), l.name,
       cx, BTN_Y + 30, middle_center, l.text, l.fill);
  text(fit(l.sub, bw - 8, {&fonts::FreeSans9pt7b, &fonts::Font2}), l.sub, cx, BTN_Y + 61, middle_center, l.text, l.fill);
}

void TimingPage::onTap(int x, int y) {
  if (y < HIT_Y || y >= Layout::CONTENT_H) return;
  const PS& s = _timing.sw();
  int i = x < BTN_X0 + BTN_STEP ? 0 : x < BTN_X0 + 2 * BTN_STEP ? 1 : 2;
  if (s.have(PS::PRESET1) != s.have(PS::PRESET2))          // two buttons: halves
    i = x < 160 ? (int)PS::BASE : s.have(PS::PRESET1) ? (int)PS::PRESET1 : (int)PS::PRESET2;
  const PS::Set set = (PS::Set)i;
  _lastDraw = 0;
  if (!_timing.switching() && s.active() == set) { _armed = -1; Feedback::click(); return; }   // runs already
  if (!_timing.allowed(set)) { _armed = -1; Feedback::refuse(); return; }
  if (_armed != i) {                         // every set, BASE too: two taps
    _armed = i;
    _armedMs = millis();
    Feedback::click();
    return;
  }
  _armed = -1;
  if (_timing.start(set)) Feedback::click(); else Feedback::refuse();
}
