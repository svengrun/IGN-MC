// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EmagPage.h"
#include <M5Unified.h>
#include "Geometry.h"
#include "Widgets.h"
#include "DisplaySettings.h"
#include <math.h>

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
// Without tach wires (no TD row): the rows spread over its space.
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

// Tach rpm; 0 without pulses (engine stopped or no tach signal).
float tachRpm(const TachInput* t) { return t->active() ? t->rpm() : 0.0f; }
// TD row (replaces the old per-side status line): text, then a horizontal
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
constexpr int OFF_LABEL_Y = 100;  // "OFF" across a switched-off side's bars (Font2, 16 px high)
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

void label(const char* s, int x, int y) {
  Widgets::text(&fonts::Font2, s, x, y, middle_center, TFT_WHITE);
}
}  // namespace

void EmagPage::onEnter() {
  _stopRightPending = false;   // back within 500 ms: the right stream just stays on
  // Stream still running (kept in the background, or never stopped): go on with it,
  // no restart and no "--" while the next frame comes.
  const bool running = _bgStream || _leaving;
  _bgStream = _leaving = false;
  if (!running) {
    for (Side& s : _sides) {
      s.ign->port().flushInput();
      s.live = false;
      s.f = Emag::StreamFrame();
    }
    _step = 0;
    _enterMs = millis();
  }
  _bars = true;
  _volt = wantVolt();
  _settingsVer = DisplaySettings::version();
  drawStatic();
  _lastDraw = 0;
  _shown = true;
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
  if (_shown || _bgStream) {
    runStartup();   // a page left during the startup finishes it
    for (Side& s : _sides) readSide(s);
    pickRpm();
  }
  // The TD holds its alarm back while a side reports switched off (mag check).
  // Only this page has the ignition data; elsewhere nothing is reported off.
  const bool data = _shown || _bgStream;
  _td.setSideOff(data && isOff(_sides[0]), data && isOff(_sides[1]));
  // Hybrid: the TD arms only above the switchover (the same engine-wide choice, with its
  // 150 rpm band). Without stream data it isn't held: the tach is all there is then.
  _td.setHold(data && DisplaySettings::get().rpmSrc == DisplaySettings::RpmSrc::Hybrid && !_useTach);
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

void EmagPage::readSide(Side& s) {
  for (int i = 0; i < 20; i++) {   // bounded so one chatty port can't stall the UI
    EmagIgnition::Event e = s.ign->poll();
    if (e == EmagIgnition::Event::None) break;
    if (e == EmagIgnition::Event::Frame) s.f = s.ign->frame();
  }
  // Only frames since this page was entered count (onEnter cleared the old one).
  uint32_t last = s.ign->lastFrameMs();
  s.live = last != 0 && (int32_t)(last - _enterMs) >= 0 && millis() - last < NO_DATA_MS;
}

bool EmagPage::tdShown() { return DisplaySettings::get().rpmSrc != DisplaySettings::RpmSrc::Stream; }

// Rpm per the RPM source: tach pulses, the ignitions' stream (-1 = "--" without
// stream data, like the advance), or Hybrid (one choice for the whole engine, made
// on the stream rpm: the tach may read half at idle). Same steps and hold.
void EmagPage::pickRpm() {
  bool anyLive = false;
  float streamMax = 0;
  for (const Side& s : _sides)
    if (s.live) { anyLive = true; streamMax = fmaxf(streamMax, s.f.rpm); }
  const bool tach = DisplaySettings::useTach(DisplaySettings::get(), anyLive, streamMax, _useTach);
  for (Side& s : _sides) {
    if (tach) {
      s.rpm = tachRpm(s.tach);
      s.active = s.tach->active();
      if (s.shownRpm < 0) s.shownRpm = 0;
      holdRpm(s.shownRpm, s.rpm);          // per reading, not per redraw
    } else {
      s.rpm = s.live ? s.f.rpm : 0.0f;
      s.active = s.live && s.f.rpm > 0;
      if (!s.live) s.shownRpm = -1;
      else holdRpm(s.shownRpm, s.rpm);
    }
  }
}

// Bars stay while any side with a tach signal is below the threshold. Without
// a tach signal the current layout is kept.
bool EmagPage::wantBars() const {
  if (DisplaySettings::get().coilAllRpm) return true;   // Configuration card: bars at every rpm
  bool anyLive = false, anyLow = false;
  // Shown: keep while some side is at or below 2000. Hidden: return below 1600.
  uint16_t limit = _bars ? BARS_OFF_RPM + 1 : BARS_ON_RPM;
  for (const Side& s : _sides) {
    if (!s.active) continue;
    anyLive = true;
    if (s.rpm < limit) anyLow = true;
  }
  return anyLive ? anyLow : _bars;
}

// Voltage row per the Configuration card: always, never, or below an rpm (the
// highest tach; without a tach signal it is shown).
bool EmagPage::wantVolt() const {
  const DisplaySettings::Values& d = DisplaySettings::get();
  if (d.volt == DisplaySettings::Volt::Always) return true;
  if (d.volt == DisplaySettings::Volt::Never) return false;
  const float rpm = fmaxf(_sides[0].rpm, _sides[1].rpm);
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
  drawSide(0);
  drawSide(1);
  if (tdShown()) drawTd();
}

void EmagPage::drawStatic() {
  const Columns& L = _bars ? WITH_BARS : FULL;
  const int mid = L.width / 2;
  label("L ADV", L.colX[0], 8);
  label("R ADV", L.colX[1], 8);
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

void EmagPage::drawSide(int i) {
  const Columns& L = _bars ? WITH_BARS : FULL;
  const Side& s = _sides[i];
  const Emag::StreamFrame& f = s.f;
  const int x = L.colX[i];
  char buf[12];

  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(1);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);

  // Switched off: "OFF" in place of the advance, and no coil bars (the P-Mag keeps
  // sending coil data while off, but it means nothing then).
  const bool off = isOff(s);
  M5.Display.setFont(L.advFont);
  M5.Display.setTextPadding(L.advPad);
  if (s.live) snprintf(buf, sizeof(buf), "%.1f", f.targetAdvanceDeg());
  if (off) M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
  M5.Display.drawString(off ? "OFF" : s.live ? buf : "--", x, ADV_Y);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);

  M5.Display.setFont(L.valFont);
  M5.Display.setTextPadding(L.valPad);
  const float rpm = s.rpm;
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
  if (off) {
    // Empty bars with "OFF" across them. The bars are drawn around the label, so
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
    M5.Display.drawString("OFF", (b0 + b1 + BAR_W) / 2, OFF_LABEL_Y);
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

// One text line and the bar. Green below the clear level, yellow up to the
// limit, red above it; the alarm turns the text line into a red banner.
void EmagPage::drawTd() {
  using State = TdCalc::State;
  const TdCalc& t = _td.calc();
  const TdCalc::Config& cfg = t.config();
  const Columns& L = _bars ? WITH_BARS : FULL;
  const int x0 = TD_MARGIN, x1 = L.width - TD_MARGIN, cx = (x0 + x1) / 2;
  const float deg = t.divergenceDeg();
  const float a = fabsf(deg);

  char buf[40];
  uint16_t fg = TFT_DARKGREY, bg = TFT_BLACK;
  // A switched-off side (mag check) replaces the reading and the alarm (TdCalc holds
  // it back); tach lost, rpm differ and ppr mismatch still show as they are.
  const uint8_t offMask = t.offMask();
  const bool offShown = offMask && t.state() != State::LeftLost && t.state() != State::RightLost &&
                        t.state() != State::RpmDiffer && t.state() != State::PprMismatch;
  const float maxRpm = fmaxf(_sides[0].rpm, _sides[1].rpm);
  const uint16_t offCol = maxRpm > OFF_RED_RPM ? (uint16_t)TFT_RED : (uint16_t)TFT_YELLOW;
  // Hybrid below the switchover: the TD is held (not armed), and its line stays calm.
  const bool lowRpm = !_useTach && !t.armed();
  if (offShown) {
    snprintf(buf, sizeof(buf), "TD  %s OFF", offMask == 3 ? "BOTH" : offMask == 1 ? "LEFT" : "RIGHT");
    fg = offCol;
  } else if (lowRpm) {
    snprintf(buf, sizeof(buf), "TD  low rpm");
  } else switch (t.state()) {
    case State::NoSignal:  snprintf(buf, sizeof(buf), "TD  no tach signal"); break;
    case State::Low:       snprintf(buf, sizeof(buf), "TD  off below %d rpm", (int)cfg.armRpm); break;
    case State::RpmDiffer: snprintf(buf, sizeof(buf), "TD  left/right rpm differ"); fg = TFT_RED; break;
    case State::Settling:  snprintf(buf, sizeof(buf), "TD  settling"); break;
    case State::LeftLost:  snprintf(buf, sizeof(buf), "TD  LEFT tach lost");  fg = TFT_RED; break;
    case State::RightLost: snprintf(buf, sizeof(buf), "TD  RIGHT tach lost"); fg = TFT_RED; break;
    case State::PprMismatch: snprintf(buf, sizeof(buf), "TD tach ppr L%u R%u differ", t.pprLeft(), t.pprRight());
                             fg = TFT_RED; break;
    case State::Ok:
      if (a < 0.05f) snprintf(buf, sizeof(buf), "TD 0.0 deg");
      else snprintf(buf, sizeof(buf), _bars ? "TD %.1f  %s leads" : "TD %.1f deg  %s leads",
                    a, deg > 0 ? "LEFT" : "RIGHT");   // shorter beside the coil bars, to fit
      fg = a < cfg.clearDeg ? (uint16_t)TFT_GREEN : a <= cfg.limitDeg ? (uint16_t)TFT_YELLOW
                                                                      : (uint16_t)TFT_RED;
      break;
    case State::Alarm:
      snprintf(buf, sizeof(buf), _bars ? "%.1f  CHECK IGNITION" : "TD %.1f deg  CHECK IGNITION", a);
      fg = TFT_WHITE; bg = TFT_RED;
      break;
  }
  M5.Display.setFont(&fonts::FreeSans9pt7b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(fg, bg);
  M5.Display.setTextPadding(x1 - x0);
  const Rows& R = rows();
  M5.Display.drawString(buf, cx, R.tdTextY);
  M5.Display.setTextPadding(0);

  // Bar: the filled part [f0, f1) and the dark track around it, no overlap.
  const bool show = t.armed() && !(offShown && offMask == 3);
  const float pxPerDeg = (x1 - x0) / 2 / TD_RANGE_DEG;
  int len = show ? (int)(fminf(a, TD_RANGE_DEG) * pxPerDeg + 0.5f) : 0;
  int f0 = deg > 0 ? cx - len : cx, f1 = deg > 0 ? cx : cx + len;   // LEFT leads = to the left
  if (show && len == 0) { f0 = cx - 1; f1 = cx + 1; }                // a sliver at zero
  const uint16_t track = M5.Display.color565(40, 40, 40);
  const uint16_t fill = offShown ? offCol
                      : a < cfg.clearDeg ? (uint16_t)TFT_GREEN
                      : a <= cfg.limitDeg ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_RED;
  if (f0 > x0) M5.Display.fillRect(x0, R.tdBarY, f0 - x0, TD_BAR_H, track);
  if (f1 > f0) M5.Display.fillRect(f0, R.tdBarY, f1 - f0, TD_BAR_H, fill);
  if (x1 > f1) M5.Display.fillRect(f1, R.tdBarY, x1 - f1, TD_BAR_H, track);
}
