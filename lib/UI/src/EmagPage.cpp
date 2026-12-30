// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmagPage.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Widgets.h"
#include "Feedback.h"
#include "DisplaySettings.h"
#include <math.h>
#include <string.h>

// Rows below the advance boxes. Without the voltage row (Configuration card)
// its 44 px go half above the rpm row and half to the TD moving up.
struct EmagPage::Rows {
  bool volt, td;
  int  rpmY, line1, voltY, line2, tdTextY, tdBarY;   // 0 = not drawn
};

namespace {
constexpr uint32_t SIDE_GAP_MS   = 500;    // never talk to both ignitions at once
constexpr uint32_t SETUP_GAP_MS  = 100;    // "/*" then "/I1" (stream start)
constexpr uint32_t NO_DATA_MS    = 3000;
constexpr uint32_t DRAW_EVERY_MS = 200;
constexpr int TAG_HIT_H = 76;                 // touch area of the tag: down to the advance boxes' lower edge
// Coil data is unreliable above ~1800 rpm but shown in colour up to here.
constexpr uint16_t COIL_DIM_RPM  = 2000;
// A switched-off ignition is shown in yellow; above this rpm (in flight, not a
// ground mag check) the TD line says it in red.
constexpr uint16_t OFF_RED_RPM   = 2100;
// Coil bars are hidden once every live side is above BARS_OFF_RPM and come
// back when one drops below BARS_ON_RPM, so the layout doesn't flip-flop.
constexpr uint16_t BARS_OFF_RPM  = 2000;
constexpr uint16_t BARS_ON_RPM   = 1600;

constexpr int ADV_Y     = 46;
constexpr EmagPage::Rows WITH_VOLT = {true, true, 100, 122, 144, 166, 181, 200};
constexpr EmagPage::Rows NO_VOLT   = {false, true, 115, 137, 0, 0, 166, 185};
// Without a TD row (no tach wires, or one ignition): the rows spread over its space.
constexpr EmagPage::Rows NO_TD_VOLT   = {true, false, 112, 144, 176, 0, 0, 0};
constexpr EmagPage::Rows NO_TD_NOVOLT = {false, false, 140, 0, 0, 0, 0, 0};
// "Only below N rpm": hidden above N, back below N - VOLT_HYST (no flip-flop).
constexpr uint16_t VOLT_HYST = 100;

// Rpm shown in steps of RPM_STEP. The shown value changes only once the
// reading is more than RPM_HOLD away from it, so a reading sitting on a step
// boundary (2304 / 2306) doesn't flip between 2300 and 2310.
constexpr int RPM_STEP = 10;
constexpr int RPM_HOLD = 7;

void holdRpm(int& shown, float rpm) {
  const int r = (int)(rpm + 0.5f);
  if (r == 0) shown = 0;                                  // stopped: show 0 at once
  else if (abs(r - shown) > RPM_HOLD) shown = (r + RPM_STEP / 2) / RPM_STEP * RPM_STEP;
}

// TD row: text, then a horizontal
// bar, zero in the middle. It grows toward the side that leads.
constexpr int TD_BAR_H  = 14;
constexpr int TD_MARGIN = 8;
constexpr float TD_RANGE_DEG = 10.0f;   // bar end = 10 deg

// Value area: with coil bars it ends at x = 220, without it uses the full width.
struct Columns {
  int                colX[2];     // value column centres
  int                boxX[2];     // advance boxes
  int                boxW;
  int                width;       // value area width
  const lgfx::IFont* advFont;
  const lgfx::IFont* valFont;
  int                advPad, valPad;
};
const Columns WITH_BARS = {{55, 165}, {2, 112}, 106, 220,
                          &fonts::FreeSansBold18pt7b, &fonts::FreeSans12pt7b, 100, 80};
const Columns FULL      = {{80, 240}, {2, 162}, 156, 320,
                          &fonts::FreeSansBold24pt7b, &fonts::FreeSans18pt7b, 150, 120};

// Coil bars: L 1/2, L 3/4, R 1/2, R 3/4. Displayed value = raw * 2, scale 0..100.
constexpr int BAR_X[4]   = {228, 248, 278, 298};
constexpr int BAR_W      = 16;
constexpr int BAR_TOP    = 16;
constexpr int BAR_BOTTOM = 204;
constexpr int BAR_MAX    = 100;   // raw x 2; raw 50 and up fill the bar
constexpr int OFF_LABEL_Y = 100;  // "OFF" / "--" across a side's empty bars (Font2, 16 px high)
constexpr int OFF_LABEL_H = 16;

// share = percent of the bar height. The scale is non-linear: each band is
// linear inside, but the green band gets far more height than its value range.
struct Band { int lo, hi; int share; uint8_t r, g, b; };
// red < 25, yellow 25..35, green 35..75, yellow 75..95, red > 95 (raw x 2).
// Green = raw 17.5..37.5, the usual "good" range for the coil data;
// yellow 5 raw below and 10 raw above it, red beyond. A live P-Mag capture
// ran at raw 18..31, mostly 21..25. Where a failing coil reads is not known.
constexpr Band BANDS[] = {
  { 0,  25,      15, 255,   0, 0},
  {25,  35,      17, 255, 220, 0},
  {35,  75,      36,   0, 220, 0},
  {75,  95,      17, 255, 220, 0},
  {95, BAR_MAX,  15, 255,   0, 0},
};

int barY(int v) {
  if (v <= 0) return BAR_BOTTOM;
  const int h = BAR_BOTTOM - BAR_TOP;
  int pct100 = 0;   // height below v, in 1/100 percent
  for (const Band& b : BANDS) {
    if (v >= b.hi) { pct100 += b.share * 100; continue; }
    pct100 += b.share * 100 * (v - b.lo) / (b.hi - b.lo);
    break;
  }
  return BAR_BOTTOM - h * pct100 / 10000;
}

// The green band's ends count as green; the outer yellow ends as yellow.
uint16_t bandColor(int v) {
  const Band& b = v < BANDS[0].hi ? BANDS[0] : v < BANDS[1].hi ? BANDS[1]
                : v <= BANDS[2].hi ? BANDS[2] : v <= BANDS[3].hi ? BANDS[3] : BANDS[4];
  return M5.Display.color565(b.r, b.g, b.b);
}

void label(const char* s, int x, int y, uint16_t color = TFT_WHITE) {
  Widgets::text(&fonts::Font2, s, x, y, middle_center, color);
}

uint16_t sideColor(int i) { return DisplaySettings::fitted(i) ? TFT_WHITE : TFT_DARKGREY; }
}  // namespace

void EmagPage::onEnter() {
  _stopRightPending = false;   // back within 500 ms: the right stream just stays on
  // Stream still running (kept in the background, or never stopped): go on with it,
  // no restart and no "--" while the next frame comes.
  const bool running = _bgStream || _leaving;
  _bgStream = _leaving = false;
  if (!running) startStreams();
  _bars = true;
  _volt = wantVolt();
  _settingsVer = DisplaySettings::version();
  drawStatic();
  _lastDraw = 0;
  _shown = true;
}

void EmagPage::startStreams() {
  for (Side& s : _sides) {
    s.ign->port().flushInput();
    s.live = false;
    s.f = Emag::StreamFrame();
  }
  _step = 0;
  _enterMs = millis();
}

void EmagPage::ensureStream() {
  if (_shown || _bgStream || _leaving) return;
  _stopRightPending = false;
  startStreams();
  _bgStream = true;                   // the keep-stream hook decides from here
}

// Talking to the ignitions happens here, so it goes on while something else
// owns the screen (install prompt); update() only draws.
void EmagPage::repaint() {
  drawStatic();
  _lastDraw = 0;   // values at the next update()
}

void EmagPage::background() {
  // Decided here, not in onLeave(): the next page is current only after onLeave().
  if (_leaving || _bgStream) {
    const bool keep = _keepStream && _keepStream();
    if (_leaving) {
      _leaving = false;
      _bgStream = keep;
      if (!keep) stopStreams();
    } else if (!keep) {
      _bgStream = false;
      stopStreams();
    }
  }
  if (_startStream && _startStream()) ensureStream();
  if (_shown || _bgStream) {
    runStartup();   // a page left during the startup finishes it
    for (int i = 0; i < 2; i++) readSide(i);
    holdRpms();
  }
  // The TD holds its alarm back while a side reports switched off (mag check).
  // Only this page has the ignition data; elsewhere nothing is reported off.
  const bool data = _shown || _bgStream;
  _td.setSideOff(data && isOff(_sides[0]), data && isOff(_sides[1]));
  // Hybrid: the TD arms only above the switchover (the same engine-wide choice, with its
  // 150 rpm band). Without stream data it isn't held: the tach is all there is then.
  // One ignition: nothing to compare, whatever is on the other tach input.
  _td.setHold(!DisplaySettings::bothFitted() ||
              (data && DisplaySettings::get().rpmSrc == DisplaySettings::RpmSrc::Hybrid && !_rpm.useTach()));
  _td.update();
  if (_stopRightPending && millis() - _leaveMs >= SIDE_GAP_MS) {
    _stopRightPending = false;
    // The next page may have taken the port meanwhile (the Config poller sends its own
    // "/*" + "/I0"): then the stream is off already, and a second "/I0" would only reset
    // that side's parser in the middle of the poller's start.
    if (_sides[1].ign->streamMode() != Emag::StreamMode::Off)
      _sides[1].ign->setStreamMode(Emag::StreamMode::Off);
  }
}

// The streams are stopped (or kept) from the next background(). The right side
// is stopped 500 ms after the left: waiting would stall loop() for longer than
// the TD's 0.5 s restart limit.
void EmagPage::onLeave() {
  _shown = false;
  _leaving = true;
}

void EmagPage::stopStreams() {
  _sides[0].ign->setStreamMode(Emag::StreamMode::Off);
  _leaveMs = millis();
  _stopRightPending = true;
}

// Left: "/*", 100 ms, "/I1". Right: the same, 500 ms later. Everything starts
// 500 ms after entering, so the previous page's last command (often to the
// right side) is never followed closely by one to the left side.
void EmagPage::runStartup() {
  static constexpr uint32_t AT[4] = {SIDE_GAP_MS, SIDE_GAP_MS + SETUP_GAP_MS,
                                     2 * SIDE_GAP_MS, 2 * SIDE_GAP_MS + SETUP_GAP_MS};
  while (_step < 4 && millis() - _enterMs >= AT[_step]) {
    EmagIgnition* ign = _sides[_step / 2].ign;
    if (_step % 2 == 0) ign->send(Emag::bypassSetup());
    else                ign->setStreamMode(Emag::StreamMode::Hex);
    _step++;
  }
}

void EmagPage::readSide(int side) {
  Side& s = _sides[side];
  for (int i = 0; i < 20; i++) {   // bounded so one chatty port can't stall the UI
    EmagIgnition::Event e = s.ign->poll();
    if (e == EmagIgnition::Event::None) break;
    if (e == EmagIgnition::Event::Line && _lineHook) _lineHook(side, s.ign->line());
    if (e != EmagIgnition::Event::Frame) continue;
    s.f = s.ign->frame();
  }
  // Only frames since this page was entered count (onEnter cleared the old one).
  uint32_t last = s.ign->lastFrameMs();
  s.live = last != 0 && (int32_t)(last - _enterMs) >= 0 && millis() - last < NO_DATA_MS;
}

bool EmagPage::tdShown() {
  return DisplaySettings::bothFitted() && DisplaySettings::get().rpmSrc != DisplaySettings::RpmSrc::Stream;
}

// Per reading, not per redraw. -1 = "--" (stream in use, no data), like the advance.
void EmagPage::holdRpms() {
  for (int i = 0; i < 2; i++) {
    int& shown = _sides[i].shownRpm;
    if (!DisplaySettings::fitted(i) || !_rpm.known(i)) { shown = -1; continue; }
    if (shown < 0) shown = 0;
    holdRpm(shown, _rpm.rpm(i));
  }
}

// Bars stay while any side with a tach signal is below the threshold. Without
// a tach signal the current layout is kept.
bool EmagPage::wantBars() const {
  if (DisplaySettings::get().coilAllRpm) return true;   // Configuration card: bars at every rpm
  bool anyLive = false, anyLow = false;
  // Shown: keep while some side is at or below 2000. Hidden: return below 1600.
  uint16_t limit = _bars ? BARS_OFF_RPM + 1 : BARS_ON_RPM;
  for (int i = 0; i < 2; i++) {
    if (_rpm.rpm(i) <= 0) continue;
    anyLive = true;
    if (_rpm.rpm(i) < limit) anyLow = true;
  }
  return anyLive ? anyLow : _bars;
}

// Voltage row per the Configuration card: always, never, or below an rpm (the
// highest tach; without a tach signal it is shown).
bool EmagPage::wantVolt() const {
  const DisplaySettings::Values& d = DisplaySettings::get();
  if (d.volt == DisplaySettings::Volt::Always) return true;
  if (d.volt == DisplaySettings::Volt::Never) return false;
  const float rpm = fmaxf(_rpm.rpm(0), _rpm.rpm(1));
  return _volt ? rpm <= d.voltRpm : rpm < d.voltRpm - VOLT_HYST;
}

const EmagPage::Rows& EmagPage::rows() const {
  if (!tdShown()) return _volt ? NO_TD_VOLT : NO_TD_NOVOLT;
  return _volt ? WITH_VOLT : NO_VOLT;
}

void EmagPage::update() {
  if (millis() - _lastDraw < DRAW_EVERY_MS) return;
  _lastDraw = millis();

  const bool newSettings = DisplaySettings::version() != _settingsVer;
  _settingsVer = DisplaySettings::version();
  bool bars = wantBars(), volt = wantVolt();
  if (bars != _bars || volt != _volt || newSettings) {
    _bars = bars;
    _volt = volt;
    M5.Display.fillRect(0, 0, Layout::SCREEN_W, Layout::CONTENT_H, TFT_BLACK);
    drawStatic();
  }
  drawTag();
  drawSide(0);
  drawSide(1);
  if (tdShown()) drawTd();
}

void EmagPage::drawStatic() {
  const Columns& L = _bars ? WITH_BARS : FULL;
  const int mid = L.width / 2;
  _tagText[0] = 0;
  label("L ADV", L.colX[0], 8, sideColor(0));
  label("R ADV", L.colX[1], 8, sideColor(1));
  M5.Display.drawRoundRect(L.boxX[0], 18, L.boxW, 56, 6, TFT_DARKGREY);
  M5.Display.drawRoundRect(L.boxX[1], 18, L.boxW, 56, 6, TFT_DARKGREY);
  const Rows& R = rows();
  label("RPM", mid, R.rpmY);
  if (R.line1) M5.Display.drawFastHLine(4, R.line1, L.width - 8, TFT_DARKGREY);
  if (R.volt) {
    label("V", mid, R.voltY);
    if (R.line2) M5.Display.drawFastHLine(4, R.line2, L.width - 8, TFT_DARKGREY);
  }
  if (!R.td) {
    if (_bars) {
      label("L", (BAR_X[0] + BAR_X[1] + BAR_W) / 2, 216);
      label("R", (BAR_X[2] + BAR_X[3] + BAR_W) / 2, 216);
      for (int i = 0; i < 4; i++) drawBar(BAR_X[i], 0, false, false);
    }
    return;
  }

  // TD bar ticks: centre, and the alarm limit on both sides.
  const int x0 = TD_MARGIN, x1 = L.width - TD_MARGIN, cx = (x0 + x1) / 2;
  const float pxPerDeg = (x1 - x0) / 2 / TD_RANGE_DEG;
  const int lim = (int)(_td.calc().config().limitDeg * pxPerDeg + 0.5f);
  for (int x : {cx, cx - lim, cx + lim}) {
    uint16_t col = x == cx ? (uint16_t)TFT_WHITE : (uint16_t)TFT_RED;
    M5.Display.drawFastVLine(x, R.tdBarY - 3, 2, col);
    M5.Display.drawFastVLine(x, R.tdBarY + TD_BAR_H + 1, 2, col);
  }
  if (!_bars) return;
  label("L", (BAR_X[0] + BAR_X[1] + BAR_W) / 2, 216);
  label("R", (BAR_X[2] + BAR_X[3] + BAR_W) / 2, 216);
  for (int i = 0; i < 4; i++) drawBar(BAR_X[i], 0, false, false);
}

// Beside the coil bars "L ADV" / "R ADV" get short to make room.
void EmagPage::drawTag() {
  const Tag t = _tagHook ? _tagHook() : Tag{nullptr, 0, false};
  char s[sizeof(_tagText)];
  snprintf(s, sizeof(s), "%s%s", t.text ? t.text : "", t.text && t.open ? " >" : "");
  if (!strcmp(s, _tagText) && (!*s || t.color == _tagColor)) return;
  snprintf(_tagText, sizeof(_tagText), "%s", s);
  _tagColor = t.color;
  const Columns& L = _bars ? WITH_BARS : FULL;
  M5.Display.fillRect(0, 0, L.width, 17, TFT_BLACK);
  const bool small = _bars && *s;
  label(small ? "L" : "L ADV", small ? 12 : L.colX[0], 8, sideColor(0));
  label(small ? "R" : "R ADV", small ? L.width - 12 : L.colX[1], 8, sideColor(1));
  if (!*s) return;
  M5.Display.setFont(&fonts::FreeSansBold9pt7b);
  const bool fits = M5.Display.textWidth(s) <= (_bars ? 180 : 110);
  Widgets::text(fits ? (const lgfx::IFont*)&fonts::FreeSansBold9pt7b : &fonts::Font2, s, L.width / 2, 8, middle_center, t.color);
}

// The tag is small and taps land below where they are aimed: the advance values count too.
void EmagPage::onTap(int x, int y) {
  if (y >= TAG_HIT_H || x >= (_bars ? WITH_BARS : FULL).width || !_tagHook) return;
  if (!_tagHook().open) return;
  if (_tagOpen && _tagOpen()) Feedback::click(); else Feedback::refuse();
}

void EmagPage::drawSide(int i) {
  const Columns& L = _bars ? WITH_BARS : FULL;
  const Side& s = _sides[i];
  const Emag::StreamFrame& f = s.f;
  const int x = L.colX[i];
  char buf[12];

  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(1);
  const uint16_t white = sideColor(i);
  M5.Display.setTextColor(white, TFT_BLACK);

  // Switched off: "OFF" in place of the advance, and no coil bars (the P-Mag keeps
  // sending coil data while off, but it means nothing then).
  const bool off = isOff(s);
  M5.Display.setFont(L.advFont);
  M5.Display.setTextPadding(L.advPad);
  if (s.live) snprintf(buf, sizeof(buf), "%.1f", f.targetAdvanceDeg());
  if (off) M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
  M5.Display.drawString(off ? "OFF" : s.live ? buf : "--", x, ADV_Y);
  M5.Display.setTextColor(white, TFT_BLACK);

  M5.Display.setFont(L.valFont);
  M5.Display.setTextPadding(L.valPad);
  const float rpm = _rpm.rpm(i);
  snprintf(buf, sizeof(buf), "%d", s.shownRpm);
  const Rows& R = rows();
  M5.Display.drawString(s.shownRpm < 0 ? "--" : buf, x, R.rpmY);

  if (R.volt) {
    bool haveVolts = s.live && f.count >= 6;
    if (haveVolts) snprintf(buf, sizeof(buf), "%.1f", f.pMagVolts());
    M5.Display.drawString(haveVolts ? buf : "--", x, R.voltY);
  }

  if (!_bars) return;
  const int b0 = BAR_X[i * 2], b1 = BAR_X[i * 2 + 1];
  const int gapX = b0 + BAR_W, gapW = b1 - gapX;   // black space between the two bars
  if (off || (s.live && s.ign->coils().frozen())) {
    // Empty bars with "OFF" across them, or "--" while the P-Mag repeats old values. The bars are drawn around the label, so
    // nothing under it is overwritten every redraw (no flicker).
    for (int bx : {b0, b1}) {
      M5.Display.setClipRect(bx, 0, BAR_W, OFF_LABEL_Y);
      drawBar(bx, 0, false, false);
      M5.Display.setClipRect(bx, OFF_LABEL_Y + OFF_LABEL_H, BAR_W, Layout::CONTENT_H);
      drawBar(bx, 0, false, false);
    }
    M5.Display.clearClipRect();
    M5.Display.setFont(&fonts::Font2);
    M5.Display.setTextDatum(top_center);
    M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5.Display.setTextPadding(b1 + BAR_W - b0);
    M5.Display.drawString(off ? "OFF" : "--", (b0 + b1 + BAR_W) / 2, OFF_LABEL_Y);
    M5.Display.setTextPadding(0);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    return;
  }
  M5.Display.fillRect(gapX, OFF_LABEL_Y, gapW, OFF_LABEL_H, TFT_BLACK);   // the label's middle, if it was there
  bool coils = s.live && f.hasCoils();
  bool dim = rpm > COIL_DIM_RPM && !DisplaySettings::get().coilAllRpm;
  drawBar(b0, f.coil1 * 2, coils && f.coil1 > 0, dim);
  drawBar(b1, f.coil2 * 2, coils && f.coil2 > 0, dim);
}

bool EmagPage::isOff(const Side& s) { return s.live && s.f.switchedOff(); }

// Band background above the bar, solid bar below; no overlap, so no flicker.
void EmagPage::drawBar(int x, int value, bool valid, bool dim) {
  if (value > BAR_MAX) value = BAR_MAX;
  int top = valid ? barY(value) : BAR_BOTTOM + 1;

  for (const Band& b : BANDS) {
    int y1 = barY(b.hi), y2 = barY(b.lo);
    if (y2 > top) y2 = top;
    if (y1 < y2)
      M5.Display.fillRect(x, y1, BAR_W, y2 - y1,
                          M5.Display.color565(b.r / 5, b.g / 5, b.b / 5));
  }
  if (valid)
    M5.Display.fillRect(x, top, BAR_W, BAR_BOTTOM - top + 1,
                        dim ? (uint16_t)TFT_DARKGREY : bandColor(value));
}

// The TD row's text and colours. Green below the clear level, yellow up to the limit, red
// above it; the alarm turns the line into a red banner. compact: beside the coil bars.
EmagPage::TdLine EmagPage::tdLine(bool compact) const {
  using State = TdCalc::State;
  TdLine l = {"", TFT_DARKGREY, TFT_BLACK, false, false, 0};
  if (!tdShown()) return l;
  const TdCalc& t = _td.calc();
  const TdCalc::Config& cfg = t.config();
  const float deg = t.divergenceDeg();
  const float a = fabsf(deg);

  // A switched-off side (mag check) replaces the reading and the alarm (TdCalc holds
  // it back); tach lost, rpm differ and ppr mismatch still show as they are.
  const uint8_t offMask = t.offMask();
  const bool offShown = offMask && t.state() != State::LeftLost && t.state() != State::RightLost &&
                        t.state() != State::RpmDiffer && t.state() != State::PprMismatch;
  const float maxRpm = fmaxf(_rpm.rpm(0), _rpm.rpm(1));
  const uint16_t offCol = maxRpm > OFF_RED_RPM ? (uint16_t)TFT_RED : (uint16_t)TFT_YELLOW;
  // Hybrid below the switchover: the TD is held (not armed), and its line stays calm.
  const bool lowRpm = !_rpm.useTach() && !t.armed();
  if (offShown) {
    snprintf(l.text, sizeof(l.text), "TD  %s OFF", offMask == 3 ? "BOTH" : offMask == 1 ? "LEFT" : "RIGHT");
    l.fg = offCol;
  } else if (lowRpm) {
    snprintf(l.text, sizeof(l.text), "TD  low rpm");
  } else switch (t.state()) {
    case State::NoSignal:  snprintf(l.text, sizeof(l.text), "TD  no tach signal"); break;
    case State::Low:       snprintf(l.text, sizeof(l.text), "TD  off below %d rpm", (int)cfg.armRpm); break;
    case State::RpmDiffer: snprintf(l.text, sizeof(l.text), "TD  left/right rpm differ"); l.fg = TFT_RED; break;
    case State::Settling:  snprintf(l.text, sizeof(l.text), "TD  settling"); break;
    case State::LeftLost:  snprintf(l.text, sizeof(l.text), "TD  LEFT tach lost");  l.fg = TFT_RED; break;
    case State::RightLost: snprintf(l.text, sizeof(l.text), "TD  RIGHT tach lost"); l.fg = TFT_RED; break;
    case State::PprMismatch: snprintf(l.text, sizeof(l.text), "TD tach ppr L%u R%u differ", t.pprLeft(), t.pprRight());
                             l.fg = TFT_RED; break;
    case State::Ok:
      if (a < 0.05f) snprintf(l.text, sizeof(l.text), "TD 0.0 deg");
      else snprintf(l.text, sizeof(l.text), compact ? "TD %.1f  %s leads" : "TD %.1f deg  %s leads",
                    a, deg > 0 ? "LEFT" : "RIGHT");   // shorter beside the coil bars, to fit
      l.fg = a < cfg.clearDeg ? (uint16_t)TFT_GREEN : a <= cfg.limitDeg ? (uint16_t)TFT_YELLOW
                                                                      : (uint16_t)TFT_RED;
      break;
    case State::Alarm:
      snprintf(l.text, sizeof(l.text), compact ? "%.1f  CHECK IGNITION" : "TD %.1f deg  CHECK IGNITION", a);
      l.fg = TFT_WHITE; l.bg = TFT_RED;
      break;
  }
  l.alarm = !offShown && !lowRpm && t.state() == State::Alarm;
  l.off = offShown;
  l.offColor = offCol;
  return l;
}

// The text line and the bar.
void EmagPage::drawTd() {
  const TdCalc& t = _td.calc();
  const TdCalc::Config& cfg = t.config();
  const Columns& L = _bars ? WITH_BARS : FULL;
  const int x0 = TD_MARGIN, x1 = L.width - TD_MARGIN, cx = (x0 + x1) / 2;
  const float deg = t.divergenceDeg();
  const float a = fabsf(deg);
  const TdLine l = tdLine(_bars);
  M5.Display.setFont(&fonts::FreeSans9pt7b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(l.fg, l.bg);
  M5.Display.setTextPadding(x1 - x0);
  const Rows& R = rows();
  M5.Display.drawString(l.text, cx, R.tdTextY);
  M5.Display.setTextPadding(0);

  // Bar: the filled part [f0, f1) and the dark track around it, no overlap.
  const bool show = t.armed() && !(l.off && t.offMask() == 3);
  const float pxPerDeg = (x1 - x0) / 2 / TD_RANGE_DEG;
  int len = show ? (int)(fminf(a, TD_RANGE_DEG) * pxPerDeg + 0.5f) : 0;
  int f0 = deg > 0 ? cx - len : cx, f1 = deg > 0 ? cx : cx + len;   // LEFT leads = to the left
  if (show && len == 0) { f0 = cx - 1; f1 = cx + 1; }                // a sliver at zero
  const uint16_t track = M5.Display.color565(40, 40, 40);
  const uint16_t fill = l.off ? l.offColor
                      : a < cfg.clearDeg ? (uint16_t)TFT_GREEN
                      : a <= cfg.limitDeg ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_RED;
  if (f0 > x0) M5.Display.fillRect(x0, R.tdBarY, f0 - x0, TD_BAR_H, track);
  if (f1 > f0) M5.Display.fillRect(f0, R.tdBarY, f1 - f0, TD_BAR_H, fill);
  if (x1 > f1) M5.Display.fillRect(f1, R.tdBarY, x1 - f1, TD_BAR_H, track);
}
