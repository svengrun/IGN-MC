// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// The web page served at "/": one self-contained HTML file, no internet needed.
// Polls /api/state and /api/log; see WebUi.h for the API.
#include <pgmspace.h>

static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>IGN-MC</title>
<style>
:root{--bg:#f6f6f4;--card:#fff;--tx:#1d1d1b;--mut:#6b6b66;--bd:#d9d8d2;--acc:#2a62b8;--ok:#2e7d32;--warn:#a86a00;--bad:#c62828;--okbg:#e5f3e6;--badbg:#fbe9e9;--in:#fff;--v1:#0f8a7e;--v2:#8a4fbf}
@media(prefers-color-scheme:dark){:root{--bg:#161615;--card:#22221f;--tx:#ecebe6;--mut:#a3a29b;--bd:#3c3b37;--acc:#6ea2ef;--ok:#7bc67e;--warn:#e0a640;--bad:#ef7070;--okbg:#1f3321;--badbg:#3a1f1f;--in:#2b2b28;--v1:#4fc3b5;--v2:#b98ae8}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--tx);font:15px/1.45 -apple-system,system-ui,sans-serif}
main{max-width:760px;margin:0 auto;padding:12px 16px 40px}
h1{font-size:20px;font-weight:600;margin:4px 0}h2{font-size:16px;font-weight:600;margin:0 0 8px}
section{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:14px 16px;margin:12px 0}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.row[hidden]{display:none}.sp{justify-content:space-between}
.badge{font-size:13px;padding:3px 10px;border-radius:8px;background:var(--bg);color:var(--mut)}
.badge.ok{background:var(--okbg);color:var(--ok)}.badge.bad{background:var(--badbg);color:var(--bad)}
.mut{color:var(--mut);font-size:13px}.msg{font-size:14px;min-height:20px;margin-top:8px}
.msg.ok{color:var(--ok)}.msg.bad{color:var(--bad)}
td.x{color:var(--bad);font-weight:600}td.w{color:var(--warn);font-weight:600}#tbl td:nth-child(2){padding-left:8px;padding-right:8px;background:color-mix(in srgb,var(--acc) 8%,transparent)}#tbl td:nth-child(3){padding-left:12px}.msg.warn{color:var(--warn)}
button{font:inherit;font-size:14px;padding:6px 14px;border-radius:8px;border:1px solid var(--bd);background:var(--in);color:var(--tx);cursor:pointer}
button:disabled{opacity:.5;cursor:default}button.pri{background:var(--acc);border-color:var(--acc);color:#fff}
input,select{font:inherit;font-size:14px;padding:5px 8px;border-radius:8px;border:1px solid var(--bd);background:var(--in);color:var(--tx)}
table{width:100%;border-collapse:collapse;table-layout:fixed}td{padding:6px 4px;border-top:1px solid var(--bd)}
tr:first-child td{border-top:0;color:var(--mut);font-size:13px}td select{width:100%}
select.diff{border-color:var(--bad);box-shadow:0 0 0 1px var(--bad)}select.edit{border-color:var(--acc);box-shadow:0 0 0 2px var(--acc)}
.bar{height:8px;background:var(--bg);border-radius:4px;overflow:hidden;margin-top:8px}.bar div{height:100%;width:0;background:var(--acc)}
.chip{font-size:13px;padding:4px 10px;min-height:0;border-radius:8px;color:var(--mut)}.chip.on{background:var(--acc);border-color:var(--acc);color:var(--card)}.chip span{opacity:.75;margin-left:5px}
#log{height:320px;overflow:auto;background:var(--bg);border-radius:8px;padding:6px 8px;margin:0;font:12px/1.5 ui-monospace,Menlo,monospace;white-space:pre-wrap;word-break:break-all}
.tiles{display:grid;grid-auto-flow:column;grid-auto-columns:minmax(0,1fr);gap:8px}.tile[hidden]{display:none}
.tile{background:var(--bg);border-radius:8px;padding:8px 10px}.tile .l{font-size:12px;color:var(--mut)}
.tile .v{font-size:19px;font-weight:600}.key{display:inline-block;width:10px;height:3px;border-radius:2px;vertical-align:middle;margin-right:5px}.tile .s{font-size:12px;color:var(--mut)}
@media(max-width:480px){.tile{padding:6px 8px}.tile .v{font-size:16px}}
.lfn{font:13px ui-monospace,Menlo,monospace}.now{font-size:12px;padding:1px 7px;border-radius:6px;background:var(--okbg);color:var(--ok);margin-left:6px}
#lfTab td:last-child{text-align:right}#lfTab button{font-size:13px;padding:3px 10px}
.cf tr td{border-top:0;padding:4px 4px;font-size:14px;color:var(--tx)}.cf select{width:auto}.sub{font-weight:600;font-size:14px;margin:4px 0 6px}
button.dng{border-color:var(--bad);color:var(--bad)}
.note{background:var(--bg);color:var(--warn);border-radius:8px;padding:8px 12px;margin:8px 0;font-size:13px}.cfgn{font-size:15px;font-weight:600;border-left:4px solid var(--warn)}.tpn{width:100%;text-transform:uppercase}
#tpTab td{vertical-align:top}.tpk{border-left:10px solid #ccc}
@media(max-width:560px){#tpTab td{padding-left:2px;padding-right:2px;font-size:13px}#tpTab select,#tpTab .tpn{-webkit-appearance:none;appearance:none;font-size:11px;padding:6px 2px}}
.banner.info{background:color-mix(in srgb,var(--acc) 10%,transparent);color:var(--acc)}.banner.yel{background:color-mix(in srgb,var(--warn) 12%,transparent);color:var(--warn)}
.banner{background:var(--badbg);color:var(--bad);border-radius:8px;padding:8px 12px;margin-bottom:10px;font-size:14px}
.ask{position:fixed;inset:0;z-index:9;display:flex;align-items:center;justify-content:center;padding:16px;background:rgba(0,0,0,.5)}.ask[hidden]{display:none}
.ask>div{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:16px;width:100%;max-width:440px;max-height:100%;overflow:auto}.ask p{margin:0 0 16px;white-space:pre-line}.ask .row{justify-content:flex-end}
</style></head><body><main id="main">
<div class="row sp"><h1>IGN-MC</h1><div class="row"><span id="eng" class="badge">…</span><span id="adp" class="badge" hidden></span><span id="info" class="badge"></span></div></div>

<section><div class="row sp"><h2>Settings</h2><span id="cfgAge" class="mut"></span></div>
<div id="lockBan" class="banner" hidden>Engine turning above 50 rpm: ignition settings and firmware updates are blocked.</div>
<div id="cfgOn" class="msg" style="margin:0 0 8px"></div>
<div id="cfgBox" class="banner" hidden></div>
<div id="cfgAct" class="row" style="margin:0 0 12px" hidden></div>
<table id="tbl"><tr><td style="width:28%">Setting</td><td style="width:30%">BASE</td><td id="thL">Left</td><td id="thR">Right</td></tr></table>
<div class="row" style="margin-top:10px"><button id="write">Save and write BASE</button><button id="undo">Undo edits</button></div>
<div class="mut" style="margin-top:6px">BASE is what both ignitions should have, kept on this unit. Left and Right are read from the ignitions. <span id="cfgRed"></span></div>
<div id="cfgMsg" class="msg"></div></section>

<section><div class="row sp"><h2>Timing presets</h2><span class="mut">kept on this unit</span></div>
<div id="tpTodo" class="mut" hidden>Presets need a stored BASE first (Settings, above).</div>
<div id="tpBody" hidden><label class="row" style="font-size:14px"><input id="tpOn" type="checkbox"> Allow switching on the device</label>
<table id="tpTab"><tr><td style="width:24%"></td><td>BASE</td><td>Preset 1</td><td>Preset 2</td></tr>
<tr><td>Use</td><td></td><td><input id="tpU1" type="checkbox"></td><td><input id="tpU2" type="checkbox"></td></tr>
<tr><td>Name</td><td>BASE</td><td><input id="tpN1" class="tpn" maxlength="8"></td><td><input id="tpN2" class="tpn" maxlength="8"></td></tr>
<tr><td>Max ADV</td><td id="tpBn"></td><td><select id="tpA1"></select></td><td><select id="tpA2"></select></td></tr>
<tr><td>ADV shift</td><td id="tpBc"></td><td><select id="tpS1"></select></td><td><select id="tpS2"></select></td></tr>
<tr><td>Button colour</td><td>Blue</td><td><select id="tpK1" class="tpk"></select></td><td><select id="tpK2" class="tpk"></select></td></tr></table>
<div class="mut">BASE is set above, under Settings. Presets are the same for both P-Mags, at most <span id="tpMax"></span> from BASE per value, and never stored in them.</div>
<div class="note">Use only presets that are safe for your engine, including a go-around at full power. If this unit fails, the P-Mags stay on the preset until they lose power.</div>
<div id="tpCfg" class="note cfgn" hidden></div>
<div class="row"><button id="tpSave" class="pri">Save</button><button id="tpUndo">Undo</button></div></div>
<div id="tpMsg" class="msg"></div></section>

<section><h2>Firmware</h2>
<p class="mut" style="margin:0 0 8px">After the upload, confirm the install on the device's screen within 2 minutes.</p>
<div id="fwLock" class="note cfgn" hidden>Engine turning: firmware updates are blocked. Stop the engine first.</div>
<div class="row"><input id="file" type="file"><button id="inst" class="pri">Install</button></div>
<div class="bar"><div id="prog"></div></div><div id="fwMsg" class="msg"></div></section>

<section id="pwCard" hidden><div class="row sp"><h2>Power</h2><span id="pwChip" class="mut"></span></div>
<div class="tiles"><div class="tile"><div class="l">Aircraft bus</div><div class="v" id="pwBus">--</div></div>
<div class="tile"><div class="l">5 V input</div><div class="v" id="pwV">--</div><div class="s" id="pwMin"></div></div>
<div class="tile" id="pwATile"><div class="l">Current</div><div class="v" id="pwA">--</div></div>
<div class="tile"><div class="l">Chip</div><div class="v" id="pwT">--</div></div></div>
<div id="pwNote" class="mut" style="margin-top:8px"></div></section>

<section id="vibCard" hidden><div class="row sp"><h2>Vibration</h2><span id="vibAt" class="mut"></span></div>
<div class="tiles"><div class="tile"><div class="l"><i class="key" style="background:var(--acc)"></i>Total</div><div class="v" id="vibRms">--</div><div class="s">all frequencies</div></div>
<div class="tile"><div class="l"><i class="key" style="background:var(--v1)"></i>1x crank</div><div class="v" id="vibX1">--</div><div class="s">prop balance</div></div>
<div class="tile"><div class="l"><i class="key" style="background:var(--v2)"></i>2x crank</div><div class="v" id="vibX2">--</div><div class="s">firing</div></div></div>
<div class="mut" style="margin-top:10px">Last 60 s</div>
<canvas id="vibTrend" style="width:100%;height:90px;display:block;margin-top:4px;background:var(--bg);border-radius:8px"></canvas>
<div id="vibNote" class="mut" style="margin-top:8px"></div></section>

<section><div class="row sp"><h2>Log</h2><div class="row"><button id="pause">Pause</button><button id="clr">Clear view</button><button id="dl">Download</button></div></div>
<div id="logChips" class="row" style="flex-wrap:wrap;gap:6px;margin-bottom:8px"></div>
<div class="row" style="gap:8px;margin-bottom:8px"><input id="logQ" type="search" placeholder="Search, e.g. /I1 or Alarm" style="flex:1;min-width:0"><span id="logCnt" class="mut" style="white-space:nowrap"></span></div>
<pre id="log"></pre></section>

<section id="lfCard"><div class="row sp"><h2>Log files</h2><span id="lfSd" class="mut"></span></div>
<div id="lfLock" class="banner" hidden>Engine turning above 50 rpm: log file downloads are blocked, so they can't slow the display or the logging.</div>
<div id="lfBody"><div class="mut" style="margin-bottom:6px">On the SD card, one file per power-on, newest first. Length = time from power-on to the file's last line.</div>
<table id="lfTab"></table>
<div class="row sp" style="margin-top:10px"><div class="row"><button id="lfNew" class="pri">Download new</button><button id="lfAllB">Download all</button><button id="lfMore" hidden>Show all</button></div><button id="lfRef">Refresh</button></div>
<div class="bar" id="lfBar" hidden><div id="lfProg"></div></div><div id="lfMsg" class="msg"></div></div></section>

<section><h2>Wi-Fi client</h2>
<div class="mut" id="wifiNow" style="margin-bottom:8px"></div>
<div class="row"><input id="ssid" placeholder="Network name" size="16"><input id="wpass" type="password" placeholder="Password" size="14"><button id="wsave">Save</button><button id="wcli">Save and switch to client</button><button id="wfgt" hidden>Forget saved network</button></div>
<div id="wMsg" class="msg"></div></section>
<section id="lbCard" hidden><div class="row sp"><h2>Lighting bus (DA-15 pin 2)</h2><span id="lbBadge" class="badge">…</span></div>
<label style="display:flex;gap:8px;align-items:center;font-size:14px;margin-bottom:10px"><input id="lbOn" type="checkbox"><span><b>Lighting bus</b> <span class="mut">The panel dimmer sets the screen brightness.</span></span></label>
<div class="tiles"><div class="tile"><div class="l">Lighting bus now</div><div class="v" id="lbV">--</div></div>
<div class="tile"><div class="l">Screen</div><div class="v" id="lbPct">--</div><div class="s" id="lbSrc"></div></div>
<div class="tile"><div class="l">Dimmer off below</div><div class="v" id="lbOff">--</div></div></div>
<canvas id="lbCurve" style="width:100%;height:170px;display:block;margin-top:10px;background:var(--bg);border-radius:8px"></canvas>
<table id="lbTab" style="margin-top:6px"></table>
<div id="lbCal" hidden style="margin-top:10px;padding:10px 12px;border:1px solid var(--acc);border-radius:8px">
<div class="sub" id="lbStep"></div><div class="mut" id="lbHelp"></div>
<div class="row" style="margin-top:8px"><span class="mut" id="lbBmin">15 %</span><input id="lbB" type="range" min="15" max="100" step="1" value="50" style="flex:1"><span class="mut">100 %</span><b id="lbBv" style="min-width:48px;text-align:right">50 %</b></div>
<div class="row" style="margin-top:8px"><button id="lbSave" class="pri">Save point</button><button id="lbDone">Done</button><button id="lbCancel">Cancel</button></div></div>
<div class="row" style="margin-top:10px"><button id="lbCalB">Calibrate</button></div>
<div class="mut" style="margin-top:6px">Calibrate with the panel lights on: set the dimmer, drag the slider until the IGN-MC's screen looks right, save; 2 to 10 positions, the dimmest first. Below the dimmest one (the off point) the screen goes back to Manual or Auto as set on the unit, so a dead lighting bus or panel lights switched off in daylight never leave it dark. While the lighting bus is in control, the Brightness page's slider and - / + shift the whole curve brighter or darker (offset); the calibration stays as saved.</div>
<div id="lbMsg" class="msg"></div></section>

<section><div class="row sp"><h2>Configuration</h2><span class="mut">kept on this unit</span></div>
<div class="sub">Ignitions</div>
<table class="cf"><tr><td style="width:34%">P-Mags / E-Mags fitted</td><td><select id="dFit"><option value="3">Left and right (default)</option><option value="1">Left only</option><option value="2">Right only</option></select></td></tr></table>
<div class="mut" style="margin-top:6px">With only one (the other a magneto, for example), the other side isn't asked, compared or missed. There is no TD then, as there is nothing to compare. Only with the engine stopped.</div>
<div class="sub" style="margin-top:10px">E-Mag page</div>
<table class="cf"><tr><td style="width:34%">Coil bars</td><td><select id="dCoil"><option value="0">Hide above 2000 rpm (default)</option><option value="1">Show at all rpm</option></select></td></tr>
<tr><td>Voltage row</td><td><div class="row"><select id="dVm"><option value="0">Always (default)</option><option value="1">Only below</option><option value="2">Never</option></select><span id="dVrBox" class="row"><input id="dVr" type="number" value="2000" step="100" min="500" max="2800" style="width:90px"><span class="mut">rpm</span></span></div></td></tr>
<tr><td>RPM source</td><td><div class="row"><select id="dRs"><option value="0">Tach pulses (default)</option><option value="2">Hybrid</option><option value="1">Ignition data (no tach wires)</option></select><span id="dRcBox" class="row"><span class="mut">tach from</span><input id="dRc" type="number" value="1400" step="100" min="800" max="2500" style="width:90px"><span class="mut">rpm</span></span></div></td></tr></table>
<div class="mut" style="margin-top:6px">Coil bars at all rpm: the values stay small and the bars keep their colours above 2000 rpm. The coil data is less reliable at high rpm. RPM source: Hybrid uses the ignitions' rpm below the set rpm (tach pulses can drop out at idle) and the tach above it, for the whole engine; below it the TD isn't armed (set it below your mag check rpm). Ignition data: for units without tach wires, no TD row. Without tach wires the device can't notice an engine start while its Config, Setup or Wi-Fi page is open: change settings and install updates only with the engine stopped. The log keeps the raw tach rpm.</div>
<div class="sub" style="margin-top:10px">Screen</div>
<table class="cf"><tr><td style="width:34%">Lowest brightness</td><td><select id="dBmin"><option value="5">5 %</option><option value="10">10 %</option><option value="15">15 % (default)</option><option value="20">20 %</option><option value="25">25 %</option><option value="30">30 %</option><option value="35">35 %</option><option value="40">40 %</option><option value="45">45 %</option><option value="50">50 %</option></select></td></tr></table>
<div class="mut" style="margin-top:6px">The screen never goes darker than this, by hand or in Auto, so it stays readable. The Brightness page marks it on the slider.</div>
<div id="soBox" hidden><div class="sub" style="margin-top:10px">Discrete alert output (DA-15 pin 1)</div>
<table class="cf"><tr><td style="width:34%">Switches to ground</td><td><select id="dSo"><option value="1">TD alarm (default)</option><option value="2">TD alarm or not on BASE</option><option value="0">Never (off)</option></select></td></tr>
<tr><td>Output now</td><td><div class="row"><span id="soNow" class="badge">…</span><button id="soTest">Test 5 s</button></div></td></tr></table>
<div class="mut" style="margin-top:6px">For a lamp or LED fed from the bus. TD alarm: lights while the screen shows CHECK IGNITION. Not on BASE: lights also while the E-Mag page has its red tag, for example when an ignition has another timing or max RPM. Test switches it on for 5 s, also with the engine running.</div>
<div id="soMsg" class="msg"></div></div>
<div class="row" style="margin-top:10px"><button id="dSave" class="pri">Save</button><button id="dUndo">Undo</button></div>
<div id="dMsg" class="msg"></div>
<div style="border-top:1px solid var(--bd);margin:12px 0 10px"></div>
<div class="sub">Factory reset</div>
<div class="mut">Back to how the unit was delivered: brightness, touch sound, log switches, tach pulses per revolution, the settings above, BASE and the timing presets. Not changed: the ignitions' own settings, the log files on the SD card, the firmware.</div>
<label style="display:flex;gap:8px;align-items:flex-start;margin-top:8px;font-size:14px"><input id="rWifi" type="checkbox" style="margin-top:3px"><span>Also reset Wi-Fi: mode Off, saved network forgotten, new access point password. The unit leaves this network.</span></label>
<div id="rLock" class="note cfgn" hidden>Engine turning: the factory reset is blocked. Stop the engine first.</div>
<div class="row" style="margin-top:8px"><button id="rst" class="dng">Reset to factory defaults…</button></div>
<div id="rMsg" class="msg"></div></section>
</main>
<div id="ask" class="ask" role="dialog" aria-modal="true" aria-labelledby="askQ" hidden><div><p id="askQ"></p><div class="row"><button id="askNo">Cancel</button><button id="askYes" class="pri">Confirm</button></div></div></div>
<script>
const $=id=>document.getElementById(id);
let wifiMode=0;   // Wi-Fi mode from /api/state (2 = client)
const F=[
 {k:'c',name:'ADV shift',opts:r(-9,9).map(v=>[v,(v*1.4).toFixed(1)+'°'])},
 {k:'n',name:'Max ADV',opts:r(14,35).map(v=>[v,(v*1.4).toFixed(1)+'°'])},
 {k:'m',name:'Max RPM',opts:r(0,16).map(v=>[v,v*256+' rpm'])},
 {k:'d',name:'Start delay',opts:r(0,8).map(v=>[v,''+v])},
 {k:'t',name:'Tach ppr',opts:r(1,2).map(v=>[v,''+v])}];
function r(a,b){const o=[];for(let v=a;v<=b;v++)o.push(v);return o}
let vibHist=[],vibN=-1;   // vibration trend: {t (ms), rms, x1, x2 (null without orders), lost} per 1 s window, last 60 s
function vibTrend(){const c=$('vibTrend'),d=window.devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;if(!w)return;
 c.width=w*d;c.height=h*d;const g=c.getContext('2d');g.scale(d,d);g.clearRect(0,0,w,h);
 const cs=getComputedStyle(document.documentElement),col=k=>cs.getPropertyValue(k).trim(),mut=col('--mut');
 const now=Date.now(),t0=now-60000;let top=0.01;for(const p of vibHist)top=Math.max(top,p.rms,p.x1||0,p.x2||0);top*=1.15;
 g.font='11px system-ui,sans-serif';g.fillStyle=mut;g.textBaseline='top';g.fillText(top.toFixed(3)+' g',6,4);
 g.textBaseline='bottom';g.fillText('60 s',6,h-3);g.textAlign='right';g.fillText('now',w-6,h-3);
 const pw=w-36;   // plot width: the line ends left of the "now" label
 for(const [k,c,lw] of [['x2','--v2',1.5],['x1','--v1',1.5],['rms','--acc',2]]){   // total on top
  g.strokeStyle=col(c);g.lineWidth=lw;g.lineJoin='round';g.beginPath();let prev=null;
  for(const p of vibHist){if(p[k]==null){prev=null;continue}   // no 1x / 2x below 300 rpm: gap
   const x=(p.t-t0)/60000*pw,y=h-18-(p[k]/top)*(h-32);
   if(prev&&p.t-prev.t<2500)g.lineTo(x,y);else g.moveTo(x,y);prev=p}
  g.stroke()}}
// Rpm as on the device's E-Mag page (EmagPage holdRpm): steps of 10, changed only once the
// reading is more than 7 rpm away from the shown value, 0 at once.
let vibRpm=0;
function holdRpm(rpm){const r=Math.round(rpm);if(r<=0)vibRpm=0;else if(Math.abs(r-vibRpm)>7)vibRpm=Math.floor((r+5)/10)*10;return vibRpm}
function vibPaint(v){$('vibCard').hidden=!v;if(!v)return;
 const rpm=holdRpm(v.rpm);$('vibAt').textContent=rpm>0?'at '+rpm+' rpm':'engine stopped';
 $('vibRms').textContent=v.n?v.rms.toFixed(3)+' g':'--';
 $('vibX1').textContent=v.o?v.x1.toFixed(3)+' g':'--';$('vibX2').textContent=v.o?v.x2.toFixed(3)+' g':'--';
 const now=Date.now();if(v.n&&v.n!==vibN)vibHist.push({t:now,rms:v.rms,x1:v.o?v.x1:null,x2:v.o?v.x2:null,lost:v.lost});vibN=v.n;
 vibHist=vibHist.filter(p=>p.t>now-60000);
 const lost=vibHist.length?v.lost-vibHist[0].lost:0;
 $('vibNote').textContent=(v.o?'':'1x and 2x need a steady engine above 300 rpm · ')+'g RMS per second, depends on the mounting: compare with earlier readings'+(lost>0?' · '+lost+(lost>1?' windows':' window')+' lost in the last minute':'');
 vibTrend()}
let st=null,edit={},sel={},writing=false,saving=false,writeNo=0,wnOld=0,msgWn=null;   // edit: BASE values changed here; writeNo: the write this page started (cfg.wn)
function msg(id,t,c){const e=$(id);e.textContent=t||'';e.className='msg '+(c||'')}
async function post(url,body){const r=await fetch(url,{method:'POST',body,headers:{'X-IGN-MC':'1'}});
 if(!r.ok)throw new Error(await r.text()||('Error '+r.status));return r}

const tbl=$('tbl'),cell={};
const LED=['Kill','Mode','Diag','Sens'],SIDE=['left','right'],Up=t=>t[0].toUpperCase()+t.slice(1);
for(const f of F){const tr=tbl.insertRow();tr.insertCell().textContent=f.name;const e=document.createElement('select');sel[f.k]=e;
 e.onchange=()=>{const v=+e.value;if(st.base&&def(f.k)===v)delete edit[f.k];else edit[f.k]=v;paint()};
 tr.insertCell().appendChild(e);cell[f.k]=[tr.insertCell(),tr.insertCell()]}
const row=n=>{const tr=tbl.insertRow();tr.insertCell().textContent=n;return[tr.insertCell(),tr.insertCell(),tr.insertCell()]};
const [ledB,...ledC]=row('LED mode');cell.l=ledC;const [,...prop]=row('Prop angle');const [,...fw]=row('P-Mag firmware');
function cur(s,k){const d=st&&st.cfg.sides[s];return d&&d.live?d[k]:null}
const lbl=(k,v)=>{if(v===null)return'--';if(k==='l')return LED[v]||v+' (invalid)';const o=F.find(f=>f.k===k).opts.find(o=>o[0]===v);return o?o[1]:v+' (invalid)'};
// BASE as shown before any edit. Without one: what the ignitions agree on.
function def(k){if(st.base)return st.base[k];const l=cur(0,k),r=cur(1,k);return l===null?r:r===null||l===r?l:null}
const val=k=>k in edit?edit[k]:def(k);
const any=()=>Object.keys(edit).length>0;
function fill(e,f,v){let opts=f.opts.slice();if(v===null)opts.unshift(['','--']);else if(!opts.some(o=>o[0]===v))opts.unshift([v,v+' (invalid)']);
 const key=opts.map(o=>o[0]).join(',');if(e.dataset.k!==key){e.innerHTML='';for(const[o,l]of opts){const x=document.createElement('option');x.value=o;x.textContent=l;e.appendChild(x)}e.dataset.k=key}
 e.value=v===null?'':v}
const runName=s=>({base:'BASE',p1:st.tp.p[0]&&st.tp.p[0].name,p2:st.tp.p[1]&&st.tp.p[1].name})[st.cfg.sides[s].run];
// ADV shift and max ADV while the unit doesn't show its Config page: those of the set it last knew the side on.
const known=(s,k)=>{const r=st.cfg.sides[s].run,v=st.cfg.on||!isFit(s)||k!=='c'&&k!=='n'?null:r==='base'?st.base:/^p\d$/.test(r)?st.tp.p[r[1]-1]:null;return v?v[k]:null};
const onPreset=s=>/^p\d$/.test(st.cfg.sides[s].run);
const fit=()=>st.disp&&st.disp.fit||3,isFit=s=>!!(fit()>>s&1);   // ignitions fitted: bit 0 left, 1 right
function paint(){if(!st)return;const c=st.cfg,b=st.base,blocked=st.locked||!c.on||writing||c.w==='writing',same=onPreset(0)&&c.sides[0].run===c.sides[1].run;
 if(b)for(const k in edit)if(edit[k]===b[k])delete edit[k];   // saved meanwhile
 for(const k in cell)for(const s of[0,1]){const v=cur(s,k)??known(s,k),o=cur(1-s,k),x=v!==null&&(b?c.sides[s].x.includes(k):o!==null&&v!==o);
  cell[k][s].textContent=lbl(k,v);cell[k][s].className=x?b&&same?'w':'x':''}
 for(const s of[0,1])$('th'+'LR'[s]).textContent=Up(SIDE[s])+(isFit(s)?'':' (not fitted)');
 for(const f of F){const e=sel[f.k];fill(e,f,b||any()?val(f.k):null);   // no BASE: empty until one value is entered, the others then as read
  e.disabled=blocked||!c.sides.some(x=>x.live);e.classList.toggle('edit',f.k in edit)}
 ledB.textContent=b?lbl('l',b.l):'--';
 for(const s of[0,1]){const p=cur(s,'p');prop[s].textContent=p===null?'--':p.toFixed(1)+'°';
  const u=c.sides[s].u;fw[s].textContent=u===null?'--':u<=32?u+' (not supported)':''+u;fw[s].style.color=u!==null&&u<=32?'var(--bad)':''}
 $('write').disabled=blocked||!any()||!c.sides.some(x=>x.live)||F.some(f=>val(f.k)===null);$('undo').disabled=!any()||writing;
 $('cfgRed').textContent=b?'Red = not as BASE.':'Red = left and right differ. You can also enter the values in the BASE column and write them.';
 $('lockBan').hidden=!st.locked;tpPaint();const on=$('cfgOn');on.hidden=st.locked;
 on.textContent=c.on?'The device shows its Config page: settings can be changed.':'To read or change settings, open the Config page on the device itself.';
 on.className=c.on?'msg ok':'note cfgn';
 basePaint(c,b,same);
 $('cfgAge').textContent=c.on?(c.sides.every((x,s)=>x.live||!isFit(s))?fit()===3?'live from both ignitions':'live from the '+SIDE[fit()-1]+' ignition':c.sides.some(x=>x.live)?'one side not answering':'no answer from the ignitions'):[0,1].some(s=>known(s,'n')!==null)?'not live: ADV shift and max ADV as last known':''}
// What isn't as BASE, and the ways to settle it.
function basePaint(c,b,same){let t='',cls='banner',act=[];const both=c.tw===3;
 const use=(s,pri)=>['Use '+SIDE[s]+' as BASE',()=>take(s),!c.sides[s].fresh,pri];
 const no=s=>{const n=c.sides[s].no;return n?' '+Up(SIDE[s])+' can\'t be used as BASE: '+n+'.'+(/range/.test(n)?' Enter the right values in the BASE column.':/preset/.test(n)?' To keep its values, enter them in the BASE column.':''):''},why=()=>no(0)+no(1);
 if(c.w==='writing'){t='A write is running.';cls+=' info'}
 else if(!b){if(c.on){cls+=' info';
   if(c.eq){t=fit()===3?'No BASE stored yet. Store these values? Nothing is written to the ignitions.':'No BASE stored yet. Store these values? Nothing is written to the ignition.';act=[['Store as BASE',()=>take(isFit(0)?0:1),false,true]]}
   else if(fit()!==3){t='No BASE stored yet.'+(why()||' Reading the '+SIDE[fit()-1]+' ignition.')}
   else{t='No BASE stored yet. Choose the side that is set the way you want. Nothing is written to them.'+why();act=[use(0,true),use(1,true)]}}}
 else if(c.tw){const w=[];for(const s of[0,1])if(c.tw>>s&1){const x=c.sides[s];
    if(onPreset(s))w.push(Up(SIDE[s])+' runs '+runName(s)+'.');
    else if(!x.x.length)w.push(Up(SIDE[s])+': the last write failed, BASE may not be stored.');
    else w.push(Up(SIDE[s])+' is not on BASE: '+x.x.map(k=>{const v=cur(s,k),n=k==='l'?'LED mode':F.find(f=>f.k===k).name.replace(/^(Max|Start|Tach)/,m=>m.toLowerCase());
     return n+(v===null?'':' '+lbl(k,v)+', BASE '+lbl(k,b[k]))}).join('; ')+'.')}
   t=w.join(' ');act=[['Write BASE to '+(both?'both':SIDE[c.tw-1]),()=>writeBase(c.tw),false,true]];
   for(const s of[0,1])if(c.sides[s].run==='other'){act.push(use(s));t+=no(s)}}
 else if(onPreset(0)||onPreset(1)){if(same)cls+=' yel';
   t=same?'Both run '+runName(0)+'.':[0,1].filter(s=>c.sides[s].run!=='none').map(s=>Up(SIDE[s])+' runs '+runName(s)+'.').join(' ');
   const p=[0,1].reduce((n,s)=>n|(onPreset(s)?1<<s:0),0);   // still there after a power-off: stored in it, so BASE has to be written
   act=[['Back to BASE',back,false,true],['Write BASE to '+(p===3?'both':SIDE[p-1]),()=>writeBase(p)]]}
 if(b&&c.w!=='writing')for(const s of[0,1])if(c.sides[s].ts&&!(c.tw>>s&1))t+=(t?' ':'')+'The last write to the '+SIDE[s]+' ignition wasn\'t finished: BASE may not be stored in it. Switch it on with the device\'s Config page open, then write BASE.';   // silent, or that page isn't shown
 else if(c.sides[s].un)t+=(t?' ':'')+'The '+SIDE[s]+' ignition hasn\'t been compared with this BASE yet: it may have other values. Not fitted any more? See Configuration, below.';
 const open=any()&&act.length>0,miss=any()?F.filter(f=>val(f.k)===null&&cur(0,f.k)!==null&&cur(1,f.k)!==null).map(f=>f.name):[];
 if(miss.length)t+=' Left and right differ, so also choose: '+miss.join(', ')+'.';
 else if(open)t+=' Save or undo your changes first.';   // else they would be ignored, then lost
 const el=$('cfgBox'),a=$('cfgAct');el.hidden=!t;el.className=cls;el.textContent=t;
 a.hidden=!act.length||!c.on||st.locked;const key=act.map(x=>x[0]).join();
 if(a.dataset.k!==key){a.dataset.k=key;a.replaceChildren();for(const x of act){const e=document.createElement('button');e.textContent=x[0];e.className=x[3]?'pri':'';a.appendChild(e)}}   // built once per state: a rebuild on every poll could swallow a tap
 act.forEach((x,i)=>{a.children[i].onclick=x[1];a.children[i].disabled=writing||open||x[2]})}
// Questions are a box in this page, not the browser's own: browsers inside other apps may not show that and
// answer no, and the button then did nothing. make() gives the question, or null once it can't be
// done any more. The page goes on polling meanwhile, so a question that no longer fits closes itself.
let asking=null;
function sure(id,make){const q=make();if(!q||asking)return Promise.resolve(false);
 return new Promise(done=>{asking={id,make,q,done,from:document.activeElement};$('askQ').textContent=q;$('main').inert=true;$('ask').hidden=false;$('askNo').focus()})}
function askEnd(yes){const a=asking;if(!a)return;asking=null;$('ask').hidden=true;$('main').inert=false;if(a.from&&a.from.focus)a.from.focus({preventScroll:true});a.done(yes)}
function askCheck(){const a=asking;if(a&&a.make()!==a.q){askEnd(false);msg(a.id,'Not done: something changed while the question was open. Check and try again.','warn')}}
$('askNo').onclick=()=>askEnd(false);$('askYes').onclick=()=>{askCheck();askEnd(true)};
document.addEventListener('keydown',e=>{if(e.key==='Escape')askEnd(false)});
const canSet=bn=>!st.locked&&st.cfg.on&&!writing&&st.cfg.w!=='writing'&&st.cfg.bn===bn;   // bn: the BASE that was asked about
// The LED mode isn't editable, but it is part of BASE.
const ledNote=sides=>[0,1].map(s=>{const l=cur(s,'l');return st.base&&sides>>s&1&&l!==null&&l!==st.base.l?'\n\nThe LED mode of the '+SIDE[s]+' ignition changes from '+lbl('l',l)+' to '+lbl('l',st.base.l)+'.':''}).join('');
async function startWrite(p){saving=p.act==='save';try{writeNo=+await(await post('/api/base',new URLSearchParams(p))).text();wnOld=0;writing=true;msg('cfgMsg','Writing','warn')}catch(e){msg('cfgMsg',e.message,'bad')}paint()}
async function writeBase(sides){const bn=st.cfg.bn,n=sides===3?'both ignitions':'the '+SIDE[sides-1]+' ignition';
 if(await sure('cfgMsg',()=>canSet(bn)?'Write BASE to '+n+'? Only with the engine stopped.'+ledNote(sides):null))await startWrite({act:'write',sides,bn})}
async function back(){const bn=st.cfg.bn;if(await sure('cfgMsg',()=>canSet(bn)?'Set max ADV and ADV shift back to BASE? Only with the engine stopped. Nothing is stored in the ignitions.':null))await startWrite({act:'back'})}
async function take(s){const bn=st.cfg.bn,now=()=>['c','n','m','d','t','l'].map(k=>cur(s,k)).join(),was=now();   // the values on the page when asked
 if(!await sure('cfgMsg',()=>canSet(bn)&&now()===was?'Use the values '+(st.cfg.eq&&fit()===3?'both ignitions have':'the '+SIDE[s]+' ignition has')+' now as BASE? Nothing is written to the ignitions.':null))return;
 try{await post('/api/base',new URLSearchParams({act:'take',side:s,bn}));edit={};msg('cfgMsg','BASE stored on this unit','ok')}catch(e){msg('cfgMsg',e.message,'bad')}}
// Only the changed values: the unit adds the rest (BASE's, or as read twice), not this page's last reading.
$('write').onclick=async()=>{const bn=st.cfg.bn,liveNow=()=>[0,1].filter(s=>st.cfg.sides[s].live),live=liveNow(),sides=live.reduce((n,s)=>n|1<<s,0);if(!sides)return;
 const p={act:'save',bn,sides};for(const f of F){if(val(f.k)===null)return;if(f.k in edit)p[f.k]=edit[f.k]}
 const one=live.length===1,miss=one&&fit()===3,to=one?'the '+SIDE[live[0]]+' ignition'+(miss?' only':''):'both ignitions';
 if(await sure('cfgMsg',()=>canSet(bn)&&liveNow().join()===live.join()?'Store these values as BASE and write them to '+to+'? Only with the engine stopped.'+(miss?'\n\nThe '+SIDE[1-live[0]]+' ignition doesn\'t answer: it keeps its settings and has to be written later.':'')+ledNote(sides):null))await startWrite(p)};
$('undo').onclick=()=>{edit={};msg('cfgMsg','');paint()};
let upWait=false,upBusy=false;   // waiting for the tap on the device / uploading

// Timing presets (max ADV + ADV shift, switched on the device).
// The fields keep what is typed until Save or Undo; a new BASE or other presets fill them again.
let tpEdit=false,tpKey='';
const tpDeg=(v,s)=>(s&&v>0?'+':'')+(v*1.4).toFixed(1)+'°';
function tpFill(t,b){const s=(e,lo,hi,mid,v,sg)=>{e.replaceChildren();for(let x=Math.max(lo,mid-t.max);x<=Math.min(hi,mid+t.max);x++){
   const o=document.createElement('option');o.value=x;o.textContent=tpDeg(x,sg)+(x===mid?'':' ('+tpDeg(x-mid,1)+')');e.appendChild(o)}e.value=v};
 $('tpOn').checked=!!t.on;$('tpBn').textContent=tpDeg(b.n);$('tpBc').textContent=tpDeg(b.c,1);$('tpMax').textContent=tpDeg(t.max);
 for(const i of[1,2]){const p=t.p[i-1],near=(v,m)=>p?Math.max(m-t.max,Math.min(m+t.max,v)):m;$('tpU'+i).checked=!!p;$('tpN'+i).value=p?p.name:'';
  s($('tpA'+i),14,35,b.n,near(p&&p.n,b.n));s($('tpS'+i),-9,9,b.c,near(p&&p.c,b.c),1);tpColors($('tpK'+i),p?p.k:0)}}
// Button colours on the device (BaseConfig::Color), shown as the field's left edge.
const TPK=[['Yellow','#ffd400'],['Green','#2ecc40'],['Orange','#ff8c00'],['Purple','#b040ff'],['Cyan','#00c8e0'],['White','#e8e8e8']];
function tpColors(e,v){if(!e.children.length)for(const[i,[n]]of TPK.entries()){const o=document.createElement('option');o.value=i;o.textContent=n;e.appendChild(o)}e.value=v||0;tpSwatch(e)}
function tpSwatch(e){e.style.borderLeftColor=(TPK[e.value]||TPK[0])[1]}
function tpPaint(){const t=st.tp,b=st.base;$('tpTodo').hidden=!!b;$('tpBody').hidden=!b;
 if(!b){tpKey='';tpEdit=false;return}
 const k=JSON.stringify([b.n,b.c,t.p,t.on,t.max]);if(k!==tpKey){if(tpKey&&tpEdit)msg('tpMsg','The presets or BASE changed meanwhile','warn');tpKey=k;tpEdit=false;tpFill(t,b)}
 const cfgOff=!st.cfg.on,far=[0,1].filter(i=>t.p[i]&&!t.p[i].ok).map(i=>t.p[i].name);$('tpCfg').hidden=!cfgOff&&!st.locked;
 $('tpCfg').textContent=st.locked?'Engine turning: presets can\'t be changed. Stop the engine, then open the Config page on the device itself.':'To change presets, open the Config page on the device itself.';
 const no=st.locked||writing||cfgOff;$('tpSave').disabled=no||!(tpEdit||far.length);$('tpUndo').disabled=!tpEdit;$('tpOn').disabled=no;
 for(const i of[1,2]){$('tpU'+i).disabled=no;for(const f of['N','A','S','K'])$('tp'+f+i).disabled=no||!$('tpU'+i).checked}
 if(far.length&&!tpEdit)msg('tpMsg',far.join(' and ')+(far.length>1?' don\'t':' doesn\'t')+' fit BASE any more (too far from it, or the same) and can\'t be used: check the values and save again.','warn');
 else if(!far.length&&/fit BASE any more/.test($('tpMsg').textContent))msg('tpMsg','')}
for(const i of['On','U1','U2','N1','N2','A1','A2','S1','S2','K1','K2'])$('tp'+i).oninput=()=>{tpEdit=true;msg('tpMsg','');if(i[0]==='K')tpSwatch($('tp'+i));if(st)tpPaint()};
$('tpUndo').onclick=()=>{tpEdit=false;tpKey='';msg('tpMsg','');tpPaint()};
$('tpSave').onclick=async()=>{const p=new URLSearchParams({on:$('tpOn').checked?1:0});
 for(const i of[1,2])if($('tpU'+i).checked){p.append('n'+i,$('tpN'+i).value.trim().toUpperCase());p.append('a'+i,$('tpA'+i).value);p.append('s'+i,$('tpS'+i).value);p.append('k'+i,$('tpK'+i).value)}
 try{await post('/api/presets',p);tpEdit=false;tpKey='';msg('tpMsg','Saved on this unit','ok')}catch(e){msg('tpMsg',e.message,'bad')}};

let pollFails=0;
// Drawing errors go to the console: they must not look like a lost connection.
async function poll(){let ok=false;try{const r=await fetch('/api/state');st=await r.json();ok=true}catch(e){}
 try{ok?show():lost()}catch(e){console.error(e)}setTimeout(poll,700)}
function show(){pollFails=0;const c=st.cfg;
 $('eng').textContent=st.locked?'Engine turning':'Engine stopped';$('eng').className='badge '+(st.locked?'bad':'ok');
 $('adp').hidden=!st.adapter;if(st.adapter)$('adp').textContent='Adapter rev '+st.adapter;
 $('info').textContent='FW '+st.fw;
 const p=st.pw;$('pwCard').hidden=!p&&st.bus===undefined;
 $('pwBus').textContent=st.bus!==undefined?st.bus.toFixed(1)+' V':'--';
 $('pwChip').textContent=p?p.chip:'';
 $('pwV').textContent=p?p.v.toFixed(2)+' V':'--';$('pwMin').textContent=p?'min '+p.vmin.toFixed(2):'';
 $('pwATile').hidden=!p||p.a===undefined;if(p&&p.a!==undefined)$('pwA').textContent=p.a.toFixed(2)+' A';
 $('pwT').textContent=p?p.t.toFixed(0)+' °C':'--';
 vibPaint(st.vib);
 lfLocked(st.locked);
 $('pwNote').textContent=!p?'':(p.usb===undefined?'':p.usb>4?'USB-C connected: the unit runs from USB, so the 5 V current reads about 0 · ':'USB-C not connected · ')+'min = lowest 5 V in the last 10 to 20 s';
 if(msgWn!==null&&!writing&&c.wn!==msgWn){msgWn=null;msg('cfgMsg','')}   // another write since, or a restart: that result is history
 const wn=c.wn??writeNo;   // missing: the device went back to an older firmware
 if(writing&&wn<writeNo&&++wnOld>5){writing=false;msg('cfgMsg','Write stopped: the device has restarted','bad')}   // else an old answer
 if(writing&&wn>writeNo){writing=false;msgWn=c.wn;msg('cfgMsg','Another write was started meanwhile: check the values','warn')}
 if(writing&&wn===writeNo&&(c.w==='done'||c.w==='failed'||c.w==='idle')){writing=false;msgWn=c.wn;
  if(c.w==='done'){if(saving)edit={};msg('cfgMsg',c.msg,'ok')}else msg('cfgMsg',c.msg||'Write stopped','bad')}
 else if(writing&&wn===writeNo)msg('cfgMsg',c.msg,'warn');
 $('fwLock').hidden=$('rLock').hidden=!st.locked;
 $('inst').disabled=st.locked||upBusy||upWait||writing;   // no uploads while the engine turns
 const u=st.upd;
 if(u.wait){upWait=true;msg('fwMsg','Uploaded '+u.ver+'. Confirm the install on the device (Install on its screen).','warn')}
 else if(upWait){upWait=false;$('inst').disabled=false;$('prog').style.width='0';
  if(/^Installed/.test(u.msg)){msg('fwMsg','Installed. The device restarts; reloading in 10 s','ok');setTimeout(()=>location.reload(),10000)}
  else if(!u.msg){msg('fwMsg','The device has restarted, running '+st.fw+'; reloading','ok');setTimeout(()=>location.reload(),4000)}   // a cancel always says why
  else msg('fwMsg',u.msg,'bad')}
 dispPaint();soPaint();lbPaint();
 const z=st.rst;$('rst').disabled=st.locked||z.wait||writing;
 if(z.wait){rstWait=true;msg('rMsg','Confirm the reset on the device\'s screen within 2 minutes.','warn')}
 else if(rstWait){rstWait=false;z.msg?msg('rMsg',z.msg,'bad'):msg('rMsg','The device has restarted.','ok')}
 wifiMode=st.wifi.mode;$('wcli').hidden=wifiMode===2;$('wfgt').hidden=wifiMode===2||!st.wifi.ssid;$('wsave').textContent=wifiMode===2?'Save and join':'Save';
 $('wifiNow').textContent=['Wi-Fi off','Access point mode','Client mode'][st.wifi.mode]+(st.wifi.ssid?' · saved network: '+st.wifi.ssid:' · no client network saved');
 paint();askCheck()}
function lost(){pollFails++;$('eng').textContent='Device not reachable';$('eng').className='badge bad';
 if(pollFails<4){}   // one lost answer isn't a restart
 else if(upWait){upWait=false;msg('fwMsg','The device restarts; reloading in 10 s','ok');setTimeout(()=>location.reload(),10000)}
 if(pollFails>=4&&rstWait){rstWait=false;msg('rMsg',$('rWifi').checked?'Reset done. The unit restarts with Wi-Fi off: this page is gone until Wi-Fi is switched on at the unit.':'Reset done. The unit restarts; reloading in 10 s','ok');if(!$('rWifi').checked)setTimeout(()=>location.reload(),10000)}}
poll();

$('inst').onclick=()=>{const f=$('file').files[0];if(!f){msg('fwMsg','Choose a .m5fw file first','bad');return}
 if(!/\.(m5fw|bin)$/i.test(f.name)){msg('fwMsg','Not a firmware file: choose a .m5fw file','bad');return}
 const x=new XMLHttpRequest();x.open('POST','/api/update');x.setRequestHeader('X-Size',f.size);x.setRequestHeader('X-IGN-MC','1');
 x.upload.onprogress=e=>{if(e.lengthComputable)$('prog').style.width=(e.loaded*100/e.total)+'%'};
 x.onload=()=>{upBusy=false;if(x.status===202){upWait=true;msg('fwMsg',x.responseText,'warn');return}   // button stays off until decided
  msg('fwMsg',x.responseText||'Update failed','bad');$('prog').style.width='0';$('inst').disabled=false};
 // Refused: the answer can get lost as the device drops the connection; it keeps the reason.
 // Only a reason that is new: the last one stays until the next upload gets through.
 const old=st?st.upd.msg:'';
 x.onerror=async()=>{let why='';const ask=async()=>(await(await fetch('/api/state')).json()).upd.msg;
  try{why=await Promise.race([ask(),new Promise((_r,no)=>setTimeout(no,4000))]);if(why===old)why=''}catch(e){}
  upBusy=false;$('prog').style.width='0';$('inst').disabled=false;
  msg('fwMsg',why||'Upload stopped: the device refused it or the connection was lost','bad')};
 const d=new FormData();d.append('fw',f,f.name);$('inst').disabled=true;upBusy=true;msg('fwMsg','Uploading '+f.name,'warn');x.send(d)};

// Log: "all" is what Download saves (everything); "view" holds the lines since Clear view,
// shown through the filter (line-type chips + search). Lines that don't match are kept,
// so changing the filter shows them again.
let next=0,paused=false,all='',view=[],logCount={};const log=$('log');
const LOG_GROUPS=[['Left serial',['LS','LR']],['Right serial',['RS','RR']],['Tach / TD',['TD']],['Power',['PW']],
 ['Vibration',['VB']],['Firmware',['FW']],['System',[]]];   // System: SYS and anything else
const logGroup=l=>{const t=l.slice(0,l.indexOf(':'));for(const g of LOG_GROUPS)if(g[1].includes(t))return g[0];return 'System'};
let logOff=new Set();try{logOff=new Set(JSON.parse(localStorage.getItem('logOff')||'[]'))}catch(e){}
const logShown=l=>{if(logOff.has(logGroup(l)))return false;const q=$('logQ').value.toLowerCase();return !q||l.toLowerCase().includes(q)};
const logChip={};   // built once (rebuilding them on every poll could swallow a tap)
{const c=$('logChips'),a=document.createElement('button');a.className='chip';a.textContent='All';
 a.onclick=()=>{logOff.clear();logFilter()};c.appendChild(a);
 for(const [g] of LOG_GROUPS){const b=document.createElement('button'),k=document.createElement('span');
  b.className='chip';b.textContent=g;b.appendChild(k);logChip[g]=[b,k];
  b.onclick=()=>{logOff.has(g)?logOff.delete(g):logOff.add(g);logFilter()};c.appendChild(b)}}
function logChips(){for(const [g] of LOG_GROUPS){const [b,k]=logChip[g];b.classList.toggle('on',!logOff.has(g));k.textContent=logCount[g]||0}}
function logCnt(){let n=0;for(const l of view)if(logShown(l))n++;$('logCnt').textContent=n+' of '+view.length+' lines'}
function logFilter(){try{localStorage.setItem('logOff',JSON.stringify([...logOff]))}catch(e){}
 log.textContent=view.filter(logShown).join('');log.scrollTop=log.scrollHeight;logChips();logCnt()}
function logAdd(add){const ls=add.split(/(?<=\n)/).filter(l=>l.trim());if(!ls.length)return;
 for(const l of ls){view.push(l);const g=logGroup(l);logCount[g]=(logCount[g]||0)+1}
 if(view.length>20000){view=view.slice(-15000);logCount={};for(const l of view){const g=logGroup(l);logCount[g]=(logCount[g]||0)+1}
  log.textContent=view.filter(logShown).join('')}
 else{const atEnd=log.scrollTop+log.clientHeight>=log.scrollHeight-20,sh=ls.filter(logShown).join('');
  if(sh){log.textContent+=sh;if(atEnd)log.scrollTop=log.scrollHeight}}
 logChips();logCnt()}
async function logPoll(){if(!paused){try{const r=await fetch('/api/log?from='+next);const t=await r.text();
 const n=r.headers.get('X-Next');if(n!==null)next=+n;if(t){const add=t.replace(/\r/g,'');all+=add;if(all.length>2e6)all=all.slice(-1.5e6);
  logAdd(add)}}catch(e){}}
 setTimeout(logPoll,500)}
logChips();logCnt();logPoll();
$('logQ').oninput=logFilter;
$('pause').onclick=()=>{paused=!paused;$('pause').textContent=paused?'Resume':'Pause'};
$('clr').onclick=()=>{view=[];logCount={};log.textContent='';logChips();logCnt()};
$('dl').onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([all],{type:'text/plain'}));a.download='ign-mc-log.txt';a.click()};

// In client mode Save joins the new network at once (the device answers first): this page then
// loses its link. "Save and switch to client" is only for AP / Off.
async function wifi(cli){const n=$('ssid').value,p=new URLSearchParams({ssid:n,pass:$('wpass').value});if(cli)p.append('client','1');
 const now=wifiMode===2,pw=$('wpass').value;
 if(!n){msg('wMsg','Enter the network name','bad');return}
 if(pw&&pw.length<8){msg('wMsg','Password needs 8 or more characters','bad');return}
 if(now&&!await sure('wMsg',()=>wifiMode===2?'Join '+n+' now? This page loses its link; open it again on that network (ign-mc.local). If the device can\'t join, switch it to AP on its Wi-Fi page.':null))return;
 try{await post('/api/wifi',p);msg('wMsg',cli||now?'Saved. The device joins '+n+'; reconnect there (ign-mc.local)':'Saved','ok')}catch(e){msg('wMsg',e.message,'bad')}}
$('wfgt').onclick=async()=>{if(!await sure('wMsg',()=>st&&wifiMode!==2&&st.wifi.ssid?'Forget the saved network? To use client mode again, enter it again.':null))return;
 try{await post('/api/wifi',new URLSearchParams({forget:1}));msg('wMsg','Saved network forgotten','ok')}catch(e){msg('wMsg',e.message,'bad')}};
$('wsave').onclick=()=>wifi(false);$('wcli').onclick=()=>wifi(true);

// Configuration card: E-Mag page options (filled from /api/state until edited) and the
// factory reset, which only asks the device: someone has to tap Reset on its screen.
let dispEdit=false,rstWait=false,fitWas='3';   // fitWas: as the unit had it when the fields were filled
function dispShowVr(){$('dVrBox').style.display=$('dVm').value==='1'?'':'none';$('dRcBox').style.display=$('dRs').value==='2'?'':'none'}
function dispPaint(){const d=st&&st.disp;if(!d||dispEdit)return;$('dFit').value=fitWas=String(d.fit||3);$('dCoil').value=String(d.coil);$('dVm').value=String(d.vm);$('dVr').value=d.vr;$('dRs').value=String(d.rs||0);if(d.rc!=null)$('dRc').value=d.rc;if(d.bmin!=null)$('dBmin').value=String(d.bmin);if(d.so!=null)$('dSo').value=String(d.so);dispShowVr()}
function soPaint(){const o=st&&st.so;$('soBox').hidden=!o;if(!o)return;
 $('soNow').textContent=!o.on?'Off':o.why===3?'On (test, '+Math.ceil(o.test/1000)+' s)':o.why===2?'On: not on BASE':'On: TD alarm';$('soNow').className='badge'+(o.on?' bad':'')}
for(const id of ['dFit','dCoil','dVm','dVr','dRs','dRc','dBmin','dSo'])$(id).oninput=()=>{dispEdit=true;dispShowVr();msg('dMsg','')};
$('dUndo').onclick=()=>{dispEdit=false;dispPaint();msg('dMsg','')};
$('dSave').onclick=async()=>{const vr=+$('dVr').value,rc=+$('dRc').value;
 if(!(vr>=500&&vr<=2800&&vr%100===0)){msg('dMsg','Rpm: 500 to 2800, in steps of 100','bad');return}
 if(!(rc>=800&&rc<=2500&&rc%100===0)){msg('dMsg','Hybrid rpm: 800 to 2500, in steps of 100','bad');return}
 try{await post('/api/display',new URLSearchParams({...($('dFit').value!==fitWas?{fit:$('dFit').value}:{}),coil:$('dCoil').value,vm:$('dVm').value,vr,rs:$('dRs').value,rc,bmin:$('dBmin').value,so:$('dSo').value}));dispEdit=false;msg('dMsg','Saved','ok')}catch(e){msg('dMsg',e.message,'bad')}};
$('soTest').onclick=async()=>{try{await post('/api/status',new URLSearchParams({test:1}));msg('soMsg','')}catch(e){msg('soMsg',e.message,'bad')}};
$('rst').onclick=async()=>{const w=$('rWifi').checked;
 if(!await sure('rMsg',()=>!st||st.locked||st.rst.wait||writing?null:'Reset to factory defaults'+(w?', Wi-Fi included':'')+'? Then confirm it on the device\'s screen.'+(st.tp&&st.tp.nr?'\n\nA P-Mag may still run a timing preset. After the reset IGN-MC no longer knows it, and its values could be taken as BASE. Switch the P-Mags\' power off and on first, or open the Config page and check.':'')))return;
 try{await post('/api/reset',new URLSearchParams({wifi:w?1:0}));rstWait=true;msg('rMsg','Confirm the reset on the device\'s screen within 2 minutes.','warn')}catch(e){msg('rMsg',e.message,'bad')}};

// Lighting bus (rev B dimmer input): live reading, curve, calibration with a live preview on the unit.
let lbCal=null,lbSent=-1,lbTimer=0,lbKeep=0;   // lbCal = points [[V,%],...] while calibrating
const lbPts=()=>lbCal||(st&&st.dim?st.dim.pts:[]);
function lbOffV(p){return p.length?p.reduce((m,q)=>Math.min(m,q[0]),99):null}
function lbPaint(){const d=st&&st.dim;$('lbCard').hidden=!d;if(!d)return;
 const p=lbPts(),off=lbOffV(d.pts);
 $('lbOn').checked=!!d.lb;$('lbOn').disabled=d.pts.length<2;
 $('lbV').textContent=d.v.toFixed(1)+' V';$('lbPct').textContent=d.pct+' %';
 $('lbSrc').textContent=d.pv?'calibration preview':d.act?'from the lighting bus'+(d.lbo?', offset '+(d.lbo>0?'+':'')+d.lbo:''):(d.lb?'below the off point: ':'')+(d.auto?'Auto':'Manual');
 $('lbOff').textContent=off!=null?off.toFixed(1)+' V':'--';
 const b=$('lbBadge');b.textContent=d.pv?'Calibrating':d.act?'In control':d.lb?'Below '+off.toFixed(1)+' V':d.pts.length<2?'Not calibrated':'Off';
 b.className='badge'+(d.act&&!d.pv?' ok':'');
 const bmin=st.disp&&st.disp.bmin||5;$('lbB').min=bmin;$('lbBmin').textContent=bmin+' %';
 $('lbCalB').hidden=!!lbCal;$('lbCal').hidden=!lbCal;
 if(lbCal){const n=lbCal.length;
  $('lbStep').textContent=n?'Point '+(n+1)+' of up to 10':'Point 1: the off point';
  $('lbHelp').textContent=n?'Turn the dimmer brighter, drag the slider until the screen looks right, then Save point. The brightest position last; Done when you have them all.':'Set the panel lights to their dimmest position you still use, drag the slider until the IGN-MC\'s screen looks right, then Save off point. Below this voltage the screen goes back to Manual or Auto.';
  $('lbSave').textContent=n?'Save point':'Save off point';$('lbSave').disabled=n>=10;$('lbDone').disabled=n<2}
 lbTable(p);lbDraw(p,d)}
function lbTable(p){const t=$('lbTab');t.innerHTML='';if(!p.length)return;
 const h=t.insertRow();for(const x of ['#','Voltage','Brightness',''])h.insertCell().textContent=x;
 const s=p.map((q,i)=>[q,i]).sort((a,b)=>a[0][0]-b[0][0]);
 s.forEach(([q,i],k)=>{const r=t.insertRow();r.insertCell().textContent=k+1;r.insertCell().textContent=q[0].toFixed(1)+' V'+(k?'':' (off point)');
  r.insertCell().textContent=q[1]+' %';const c=r.insertCell();c.style.textAlign='right';
  if(lbCal){const x=document.createElement('button');x.textContent='Delete';x.style.cssText='font-size:13px;padding:2px 10px';x.onclick=()=>{lbCal.splice(i,1);lbPaint()};c.appendChild(x)}})}
function lbDraw(p,d){const c=$('lbCurve'),r=window.devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;if(!w)return;
 c.width=w*r;c.height=h*r;const g=c.getContext('2d');g.scale(r,r);g.clearRect(0,0,w,h);
 const cs=getComputedStyle(document.documentElement),col=k=>cs.getPropertyValue(k).trim();
 const L=34,R=10,T=8,B=20,X=v=>L+v/16*(w-L-R),Y=q=>h-B-q/100*(h-T-B);
 g.font='11px system-ui,sans-serif';g.fillStyle=col('--mut');g.strokeStyle=col('--bd');g.lineWidth=1;
 for(const q of [0,50,100]){g.beginPath();g.moveTo(L,Y(q));g.lineTo(w-R,Y(q));g.stroke();g.textAlign='right';g.textBaseline='middle';g.fillText(q+' %',L-4,Y(q))}
 g.textAlign='center';g.textBaseline='bottom';for(let v=0;v<=16;v+=4)g.fillText(v+' V',X(v),h-2);
 const s=p.slice().sort((a,b)=>a[0]-b[0]);
 if(s.length){g.fillStyle=col('--warn');g.globalAlpha=.15;g.fillRect(L,T,X(s[0][0])-L,h-T-B);g.globalAlpha=1;
  g.fillStyle=col('--warn');g.textAlign='left';g.textBaseline='top';if(X(s[0][0])-L>60)g.fillText('Manual / Auto',L+4,T+2);
  g.strokeStyle=col('--acc');g.lineWidth=2;g.lineJoin='round';g.beginPath();s.forEach((q,i)=>i?g.lineTo(X(q[0]),Y(q[1])):g.moveTo(X(q[0]),Y(q[1])));
  g.lineTo(X(16),Y(s[s.length-1][1]));g.stroke();g.fillStyle=col('--acc');for(const q of s){g.beginPath();g.arc(X(q[0]),Y(q[1]),4,0,7);g.fill()}}
 const v=Math.min(16,d.v);g.strokeStyle=col('--tx');g.setLineDash([4,3]);g.lineWidth=1;g.beginPath();g.moveTo(X(v),T);g.lineTo(X(v),h-B);g.stroke();g.setLineDash([]);
 g.fillStyle=col('--tx');g.textAlign=X(v)>w-60?'right':'left';g.textBaseline='top';g.fillText('now '+d.v.toFixed(1)+' V',X(v)+(X(v)>w-60?-4:4),T+16)}
async function lbPreview(){const v=+$('lbB').value;if(v===lbSent)return;lbSent=v;try{await post('/api/dimmer',new URLSearchParams({act:'preview',pct:v}))}catch(e){msg('lbMsg',e.message,'bad')}}
function lbSlide(){$('lbBv').textContent=$('lbB').value+' %';if(!lbTimer)lbTimer=setTimeout(()=>{lbTimer=0;lbPreview()},150)}
$('lbB').oninput=lbSlide;
function lbStop(){lbCal=null;clearInterval(lbKeep);lbKeep=0;lbSent=-1;post('/api/dimmer',new URLSearchParams({act:'end'})).catch(()=>{});lbPaint()}
$('lbCalB').onclick=()=>{const d=st&&st.dim;if(!d)return;lbCal=[];$('lbB').value=d.pct;msg('lbMsg','');lbSlide();
 lbKeep=setInterval(()=>{lbSent=-1;lbPreview()},20000);lbPaint()};
$('lbCancel').onclick=()=>{lbStop();msg('lbMsg','Calibration cancelled: nothing changed')};
$('lbSave').onclick=()=>{const d=st&&st.dim;if(!d||!lbCal)return;const v=Math.round(d.v*100)/100,pct=+$('lbB').value;
 const lowest=lbCal.length?Math.min(v,lbOffV(lbCal)):v;
 if(lowest<1.0){msg('lbMsg','The lighting bus reads '+v.toFixed(1)+' V: the off point must be at least 1.0 V, so a dead lighting bus reads below it. Turn the lights up a little.','bad');return}
 const near=lbCal.findIndex(q=>Math.abs(q[0]-v)<0.2);
 if(near>=0){lbCal[near]=[v,pct];msg('lbMsg','Replaced the point at '+v.toFixed(1)+' V','ok')}
 else{lbCal.push([v,pct]);msg('lbMsg','Saved '+v.toFixed(1)+' V at '+pct+' %'+(lbCal.length>1&&v===lbOffV(lbCal)?': this is the new off point':''),'ok')}
 lbPaint()};
$('lbDone').onclick=async()=>{if(!lbCal||lbCal.length<2)return;
 try{await post('/api/dimmer',new URLSearchParams({act:'save',on:1,pts:lbCal.map(q=>q[0].toFixed(2)+':'+q[1]).join(',')}));lbStop();msg('lbMsg','Calibration saved: the lighting bus is on','ok')}catch(e){msg('lbMsg',e.message,'bad')}};
$('lbOn').onchange=async()=>{const on=$('lbOn').checked;try{await post('/api/dimmer',new URLSearchParams({act:'lb',on:on?1:0}));msg('lbMsg',on?'Lighting bus on':'Lighting bus off: Manual or Auto as set on the unit','ok')}catch(e){$('lbOn').checked=!on;msg('lbMsg',e.message,'bad')}};
window.addEventListener('resize',()=>{if(st&&st.dim)lbDraw(lbPts(),st.dim)});

// Log files on the SD card. Single files download directly; "Download all / new" fetch them
// one after the other and pack them into a zip here in the browser (stored, not compressed),
// so the device only ever sends single files. "New" = numbers above the highest one saved
// before (remembered in this browser; a card with lower numbers counts as a new card).
let lf=null,lfShowAll=false,lfBusy=false,lfWasLocked=null,lfTimer;
const fmtSize=b=>b>=1048576?(b/1048576).toFixed(1)+' MB':Math.max(1,Math.round(b/1024))+' KB';
const fmtLen=t=>t===-2?'...':t<0?'--':Math.floor(t/3600)+' h '+String(Math.floor(t%3600/60)).padStart(2,'0')+' min';
const lfNum=n=>+n.slice(3,7);
function lfLast(){let l=0;try{l=+localStorage.getItem('lfLast')||0}catch(e){}
 if(lf&&lf.files.length&&l>lfNum(lf.files[0].n))l=0;return l}
function lfNewList(){if(!lf)return[];const l=lfLast();return lf.files.filter(f=>lfNum(f.n)>l)}
function lfSave(n){const a=document.createElement('a');a.href='/api/logfile?n='+n;a.download=n;a.click()}
function lfPaint(){const t=$('lfTab');t.textContent='';if(!lf)return;
 const files=lf.files,tot=files.reduce((a,f)=>a+f.s,0);
 $('lfSd').textContent=lf.sd+(files.length?' · '+files.length+' files · '+fmtSize(tot):'');
 const head=t.insertRow();for(const [h,w] of [['File','40%'],['Size','18%'],['Length','22%'],['','20%']]){const c=head.insertCell();c.textContent=h;c.style.width=w}
 if(!files.length){const c=t.insertRow().insertCell();c.colSpan=4;c.className='mut';c.textContent=lf.sd==='No SD card'?'No SD card in the unit':'No log files on the card'}
 for(const f of lfShowAll?files:files.slice(0,5)){const r=t.insertRow(),n=r.insertCell();
  const s=document.createElement('span');s.className='lfn';s.textContent=f.n;n.appendChild(s);
  if(f.n===lf.cur){const b=document.createElement('span');b.className='now';b.textContent='now';n.appendChild(b)}
  r.insertCell().textContent=fmtSize(f.s);r.insertCell().textContent=fmtLen(f.t);
  const b=document.createElement('button');b.textContent='Download';b.disabled=lfBusy;b.onclick=()=>lfSave(f.n);r.insertCell().appendChild(b)}
 $('lfMore').hidden=files.length<=5;$('lfMore').textContent=lfShowAll?'Show fewer':'Show all '+files.length;
 const k=lfNewList().length;$('lfNew').textContent='Download new ('+k+')';$('lfNew').disabled=lfBusy||!k;
 $('lfAllB').disabled=lfBusy||!files.length;$('lfRef').disabled=lfBusy}
async function lfLoad(){if(lfBusy||(st&&st.locked))return;try{const r=await fetch('/api/logs');
 if(!r.ok){if(r.status!==423)msg('lfMsg',await r.text(),'bad');return}lf=await r.json();lfPaint();
 clearTimeout(lfTimer);if(lf.files.some(f=>f.t===-2))lfTimer=setTimeout(()=>{if(!document.hidden)lfLoad()},2000)}catch(e){}}
function lfLocked(l){$('lfLock').textContent='Engine turning above 50 rpm: log file downloads are blocked, so they can\'t slow the display or the logging.';if(l===lfWasLocked)return;lfWasLocked=l;$('lfLock').hidden=!l;$('lfBody').hidden=l;if(!l)lfLoad()}
const CRC=(()=>{const t=new Uint32Array(256);for(let n=0;n<256;n++){let c=n;for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0}return t})();
function crc32(u){let c=~0;for(let i=0;i<u.length;i++)c=CRC[(c^u[i])&255]^(c>>>8);return ~c>>>0}
function zipOf(files){const d=new Date(),tm=d.getHours()<<11|d.getMinutes()<<5|d.getSeconds()>>1,
 dt=(d.getFullYear()-1980)<<9|(d.getMonth()+1)<<5|d.getDate(),parts=[],cen=[];let off=0;
 for(const f of files){const nm=new TextEncoder().encode(f.name),crc=crc32(f.data),sz=f.data.length;
  const h=new DataView(new ArrayBuffer(30));h.setUint32(0,0x04034b50,true);h.setUint16(4,20,true);
  h.setUint16(10,tm,true);h.setUint16(12,dt,true);h.setUint32(14,crc,true);h.setUint32(18,sz,true);h.setUint32(22,sz,true);h.setUint16(26,nm.length,true);
  parts.push(h,nm,f.data);
  const c=new DataView(new ArrayBuffer(46));c.setUint32(0,0x02014b50,true);c.setUint16(4,20,true);c.setUint16(6,20,true);
  c.setUint16(12,tm,true);c.setUint16(14,dt,true);c.setUint32(16,crc,true);c.setUint32(20,sz,true);c.setUint32(24,sz,true);c.setUint16(28,nm.length,true);c.setUint32(42,off,true);
  cen.push(c,nm);off+=30+nm.length+sz}
 let cl=0;for(const x of cen)cl+=x.byteLength;
 const e=new DataView(new ArrayBuffer(22));e.setUint32(0,0x06054b50,true);e.setUint16(8,files.length,true);e.setUint16(10,files.length,true);e.setUint32(12,cl,true);e.setUint32(16,off,true);
 return new Blob([...parts,...cen,e],{type:'application/zip'})}
async function lfZip(list){if(lfBusy||!list.length)return;lfBusy=true;lfPaint();$('lfBar').hidden=false;
 const total=list.reduce((a,f)=>a+f.s,0)||1,out=[];let done=0;
 try{for(const [i,f] of list.entries()){msg('lfMsg','File '+(i+1)+' of '+list.length+': '+f.n,'warn');
   const r=await fetch('/api/logfile?n='+f.n);if(!r.ok)throw new Error(f.n+': '+await r.text());
   const rd=r.body.getReader(),ch=[];let got=0;
   for(;;){const x=await rd.read();if(x.done)break;ch.push(x.value);got+=x.value.length;$('lfProg').style.width=Math.min(100,(done+got)/total*100)+'%'}
   const u=new Uint8Array(got);let o=0;for(const c of ch){u.set(c,o);o+=c.length}
   out.push({name:f.n,data:u});done+=f.s}
  const a=document.createElement('a');a.href=URL.createObjectURL(zipOf(out));a.download='IGN-MC-logs-'+new Date().toISOString().slice(0,10)+'.zip';a.click();
  const hi=Math.max(lfLast(),...list.filter(f=>f.n!==lf.cur).map(f=>lfNum(f.n)));try{localStorage.setItem('lfLast',hi)}catch(e){}
  msg('lfMsg','Saved '+out.length+' file'+(out.length>1?'s':'')+' in a zip ('+fmtSize(out.reduce((a,f)=>a+f.data.length,0))+')','ok')}
 catch(e){msg('lfMsg',e.message,'bad')}
 lfBusy=false;$('lfBar').hidden=true;$('lfProg').style.width='0';lfPaint()}
$('lfNew').onclick=()=>lfZip(lfNewList());$('lfAllB').onclick=()=>lfZip(lf?lf.files:[]);
$('lfMore').onclick=()=>{lfShowAll=!lfShowAll;lfPaint()};$('lfRef').onclick=lfLoad;
setInterval(()=>{if(!document.hidden)lfLoad()},15000);
</script></body></html>)HTML";
