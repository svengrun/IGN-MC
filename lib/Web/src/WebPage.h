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
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.sp{justify-content:space-between}
.badge{font-size:13px;padding:3px 10px;border-radius:8px;background:var(--bg);color:var(--mut)}
.badge.ok{background:var(--okbg);color:var(--ok)}.badge.bad{background:var(--badbg);color:var(--bad)}
.mut{color:var(--mut);font-size:13px}.msg{font-size:14px;min-height:20px;margin-top:8px}
.msg.ok{color:var(--ok)}.msg.bad{color:var(--bad)}
.wn{font-size:12px;color:var(--bad);margin:3px 0 0 2px}.msg.warn{color:var(--warn)}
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
.banner{background:var(--badbg);color:var(--bad);border-radius:8px;padding:8px 12px;margin-bottom:10px;font-size:14px}
</style></head><body><main>
<div class="row sp"><h1>IGN-MC</h1><div class="row"><span id="eng" class="badge">…</span><span id="info" class="badge"></span></div></div>

<section><div class="row sp"><h2>Settings</h2><span id="cfgAge" class="mut"></span></div>
<div id="lockBan" class="banner" hidden>Engine turning above 50 rpm: ignition settings and firmware updates are blocked.</div>
<div id="cfgOn" class="msg" style="margin:0 0 8px"></div>
<table id="tbl"><tr><td style="width:34%">Setting</td><td>Left</td><td>Right</td></tr></table>
<div class="row" style="margin-top:10px"><button id="write" class="pri">Write changes</button><button id="copy">Copy left to right</button><button id="undo">Undo edits</button></div>
<div class="mut" style="margin-top:6px">Values are read from the ignitions. Edited fields are outlined until written and read back. Red = left and right differ.</div>
<div id="cfgStored" class="msg bad" hidden></div>
<div id="cfgStoredAct" class="row" style="margin-top:6px" hidden></div>
<div id="cfgMsg" class="msg"></div></section>

<section><h2>Firmware</h2>
<p class="mut" style="margin:0 0 8px">After the upload, confirm the install on the device's screen within 2 minutes.</p>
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
<section><div class="row sp"><h2>Configuration</h2><span class="mut">kept on this unit</span></div>
<div class="sub">E-Mag page</div>
<table class="cf"><tr><td style="width:34%">Coil bars</td><td><select id="dCoil"><option value="0">Hide above 2000 rpm (default)</option><option value="1">Show at all rpm</option></select></td></tr>
<tr><td>Voltage row</td><td><div class="row"><select id="dVm"><option value="0">Always (default)</option><option value="1">Only below</option><option value="2">Never</option></select><span id="dVrBox" class="row"><input id="dVr" type="number" value="2000" step="100" min="500" max="2800" style="width:90px"><span class="mut">rpm</span></span></div></td></tr>
<tr><td>RPM source</td><td><div class="row"><select id="dRs"><option value="0">Tach pulses (default)</option><option value="2">Hybrid</option><option value="1">Ignition data (no tach wires)</option></select><span id="dRcBox" class="row"><span class="mut">tach from</span><input id="dRc" type="number" value="1400" step="100" min="800" max="2500" style="width:90px"><span class="mut">rpm</span></span></div></td></tr></table>
<div class="mut" style="margin-top:6px">Coil bars at all rpm: the values stay small and the bars keep their colours above 2000 rpm. The coil data is less reliable at high rpm. RPM source: Hybrid uses the ignitions' rpm below the set rpm (tach pulses can drop out at idle) and the tach above it, for the whole engine; below it the TD isn't armed (set it below your mag check rpm). Ignition data: for units without tach wires, no TD row. Without tach wires the device can't notice an engine start while its Config, Setup or Wi-Fi page is open: change settings and install updates only with the engine stopped. The log keeps the raw tach rpm.</div>
<div class="sub" style="margin-top:10px">Screen</div>
<table class="cf"><tr><td style="width:34%">Lowest brightness</td><td><select id="dBmin"><option value="5">5 %</option><option value="10">10 %</option><option value="15">15 % (default)</option><option value="20">20 %</option><option value="25">25 %</option><option value="30">30 %</option><option value="35">35 %</option><option value="40">40 %</option><option value="45">45 %</option><option value="50">50 %</option></select></td></tr></table>
<div class="mut" style="margin-top:6px">The screen never goes darker than this, by hand or in Auto, so it stays readable. The Brightness page marks it on the slider.</div>
<div class="row" style="margin-top:10px"><button id="dSave" class="pri">Save</button><button id="dUndo">Undo</button></div>
<div id="dMsg" class="msg"></div>
<div style="border-top:1px solid var(--bd);margin:12px 0 10px"></div>
<div class="sub">Factory reset</div>
<div class="mut">Back to how the unit was delivered: brightness, touch sound, log switches, tach pulses per revolution, the settings above, and the Config page's "as written" references. Not changed: the ignitions' own settings, the log files on the SD card, the firmware.</div>
<label style="display:flex;gap:8px;align-items:flex-start;margin-top:8px;font-size:14px"><input id="rWifi" type="checkbox" style="margin-top:3px"><span>Also reset Wi-Fi: mode Off, saved network forgotten, new access point password. The unit leaves this network.</span></label>
<div class="row" style="margin-top:8px"><button id="rst" class="dng">Reset to factory defaults…</button></div>
<div id="rMsg" class="msg"></div></section>
</main><script>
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
let st=null,edit=[{},{}],sel={},writing=false,writeNo=0,wnOld=0;   // writeNo: the write this page started (cfg.wn)
function msg(id,t,c){const e=$(id);e.textContent=t||'';e.className='msg '+(c||'')}
async function post(url,body){const r=await fetch(url,{method:'POST',body,headers:{'X-IGN-MC':'1'}});
 if(!r.ok)throw new Error(await r.text()||('Error '+r.status));return r}

const tbl=$('tbl');
const note={};   // "written X" under a value that wasn't as written at power-up (stored check)
function noteSpan(td,k,s){const n=document.createElement('div');n.className='wn';n.hidden=true;td.appendChild(n);(note[k]=note[k]||[])[s]=n}
for(const f of F){const tr=tbl.insertRow();tr.insertCell().textContent=f.name;sel[f.k]=[0,1].map(s=>{
 const e=document.createElement('select');e.onchange=()=>{const v=+e.value;
  if(st&&cur(s,f.k)===v)delete edit[s][f.k];else edit[s][f.k]=v;paint()};const td=tr.insertCell();td.appendChild(e);noteSpan(td,f.k,s);return e})}
const pr=tbl.insertRow();pr.insertCell().textContent='Prop angle';const prop=[pr.insertCell(),pr.insertCell()];
const lr=tbl.insertRow();lr.insertCell().textContent='LED mode';const led=[0,1].map(s=>{const td=lr.insertCell(),v=document.createElement('span');td.appendChild(v);noteSpan(td,'l',s);return v});
const LED=['Kill','Mode','Diag','Sens'];
const fr=tbl.insertRow();fr.insertCell().textContent='P-Mag firmware';const fw=[fr.insertCell(),fr.insertCell()];
function cur(s,k){const d=st&&st.cfg.sides[s];return d&&d.live?d[k]:null}
function fill(e,f,v){const want=f.opts.map(o=>o[0]);let opts=f.opts.slice();
 if(v===null)opts=[['','--']];else if(!want.includes(v))opts=[[v,v+' (invalid)']].concat(opts);
 const key=opts.map(o=>o[0]).join(',');if(e.dataset.k!==key){e.innerHTML='';for(const[o,l]of opts){const x=document.createElement('option');x.value=o;x.textContent=l;e.appendChild(x)}e.dataset.k=key}
 e.value=v===null?'':v}
function paint(){if(!st)return;const c=st.cfg,blocked=st.locked||!c.on;
 for(const f of F)for(const s of[0,1]){const e=sel[f.k][s],rv=cur(s,f.k),ed=f.k in edit[s];
  fill(e,f,ed?edit[s][f.k]:rv);e.disabled=blocked||rv===null||writing;e.classList.toggle('edit',ed);
  const o=cur(1-s,f.k);e.classList.toggle('diff',!ed&&rv!==null&&o!==null&&rv!==o)}
 for(const s of[0,1]){const p=cur(s,'p');prop[s].textContent=p===null?'--':p.toFixed(1)+'°';
  const l=cur(s,'l');led[s].textContent=l===null?'--':(LED[l]||l+' (invalid)');
  const d=st&&st.cfg.sides[s],u=d?d.u:null;fw[s].textContent=u===null?'--':u<=32?u+' (not supported)':''+u;fw[s].style.color=u!==null&&u<=32?'var(--bad)':''}
 const any=Object.keys(edit[0]).length+Object.keys(edit[1]).length>0;
 $('write').disabled=blocked||!(toWrite(0)||toWrite(1))||writing;$('copy').disabled=blocked||writing;$('undo').disabled=!any||writing;
 $('lockBan').hidden=!st.locked;const on=$('cfgOn');on.hidden=st.locked;
 on.textContent=c.on?'The device shows its Config page: settings can be changed.':'To change settings, open the Config page on the device itself.';
 on.className=c.on?'msg ok':'mut';
 storedPaint(c);
 $('cfgAge').textContent=c.on?(c.sides.every(x=>x.live)?'live from both ignitions':c.sides.some(x=>x.live)?'one side not answering':'no answer from the ignitions'):''}
// Stored check: the values IGN-MC last wrote weren't all there at the first read after
// power-up. "written X" under each such value, and one red line with the date of that write.
// After a deliberate change with another tool: Accept (the values read now become the
// reference) or Forget (no reference, not checked until the next write), per side.
function storedPaint(c){const fmt=t=>new Date(t*1000).toLocaleString(undefined,{day:'numeric',month:'short',year:'numeric',hour:'2-digit',minute:'2-digit'});
 const lbl=(k,v)=>{if(k==='l')return LED[v]||''+v;const f=F.find(f=>f.k===k),o=f&&f.opts.find(o=>o[0]===v);return o?o[1]:''+v};
 const bad=[];
 c.sides.forEach((x,s)=>{const t=x.st,d=t&&t.r==='differs';if(d)bad.push(s);
  for(const k in note){const n=note[k][s],on=d&&t.w&&t.x.includes(k);n.hidden=!on;n.style.visibility='';if(on)n.textContent=(t.k?'accepted ':'written ')+lbl(k,t.w[k])}});
 for(const k in note)for(const s of[0,1]){const n=note[k][s],o=note[k][1-s];   // keep both sides of a row level
  if(n.hidden&&!o.hidden){n.hidden=false;n.style.visibility='hidden';n.textContent=o.textContent}}
 const el=$('cfgStored'),act=$('cfgStoredAct'),key=bad.join();el.hidden=act.hidden=!bad.length;
 if(act.dataset.k!==key){act.dataset.k=key;act.textContent='';for(const s of bad){const n=s?'right':'left';
  const a=document.createElement('button');a.textContent='Accept '+n+' as is';a.onclick=()=>stored(s,'accept');
  const f=document.createElement('button');f.textContent='Forget '+n+' reference';f.onclick=()=>stored(s,'forget');act.append(a,f)}}
 if(!bad.length)return;
 const side=s=>s?'Right':'Left',on=s=>{const t=c.sides[s].st.t;return t?' on '+fmt(t):''},
  by=s=>c.sides[s].st.k?' as accepted':' as written by IGN-MC';
 el.textContent=bad.length===2&&c.sides[0].st.t===c.sides[1].st.t&&c.sides[0].st.k===c.sides[1].st.k?'Left and right not'+by(0)+on(0)+'.':
  bad.map(s=>side(s)+' not'+by(s)+on(s)+'.').join(' ')}
async function stored(s,act){const n=s?'right':'left';
 if(!confirm(act==='accept'?'Take the '+n+' values read now as the reference? The check at power-up then compares with them.':
  'Forget the '+n+' reference? That side is then not checked until IGN-MC writes it again.'))return;
 const p=new URLSearchParams({side:s,act,time:Math.floor(Date.now()/1000)});
 try{await post('/api/stored',p);msg('cfgMsg',act==='accept'?'Accepted: '+n+' values read now are the reference':'Forgotten: '+n+' not checked until the next write','ok')}catch(e){msg('cfgMsg',e.message,'bad')}}
function side(s){const o={};for(const f of F){const v=f.k in edit[s]?edit[s][f.k]:cur(s,f.k);if(v===null)return null;o[f.k]=v}return o}
// Edited, or left unstored by a failed write (its values already read back as current).
function toWrite(s){return Object.keys(edit[s]).length>0||!!(st.cfg.sides[s].ts&&side(s))}
let upWait=false,upBusy=false;   // waiting for the tap on the device / uploading
$('write').onclick=async()=>{const p=new URLSearchParams(),wn=st.cfg.wn;
 for(const s of[0,1]){if(!toWrite(s))continue;const v=side(s);if(!v){msg('cfgMsg','A side has no values yet','bad');return}
  const pre=s?'r':'l';p.append(pre,'1');for(const k in v)p.append(pre+k,v[k])}
 if(!confirm('Write these settings to the ignitions? Only with the engine stopped.'))return;
 if(wn!=null)p.append('wn',wn);   // another write since these values were read: refused
 p.append('time',Math.floor(Date.now()/1000));   // the device has no clock: kept with the stored-check record
 try{writeNo=+await(await post('/api/config',p)).text();wnOld=0;writing=true;msg('cfgMsg','Writing','warn')}catch(e){msg('cfgMsg',e.message,'bad')}paint()};
$('copy').onclick=()=>{const l=side(0);if(!l){msg('cfgMsg','Left values are still being read: try again','warn');return}
 msg('cfgMsg','');for(const f of F){const v=l[f.k];if(cur(1,f.k)===v)delete edit[1][f.k];else edit[1][f.k]=v}paint()};
$('undo').onclick=()=>{edit=[{},{}];msg('cfgMsg','');paint()};

let pollFails=0;
// Drawing errors go to the console: they must not look like a lost connection.
async function poll(){let ok=false;try{const r=await fetch('/api/state');st=await r.json();ok=true}catch(e){}
 try{ok?show():lost()}catch(e){console.error(e)}setTimeout(poll,700)}
function show(){pollFails=0;const c=st.cfg;
 $('eng').textContent=st.locked?'Engine turning':'Engine stopped';$('eng').className='badge '+(st.locked?'bad':'ok');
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
 const wn=c.wn??writeNo;   // missing: the device went back to an older firmware
 if(writing&&wn<writeNo&&++wnOld>5){writing=false;msg('cfgMsg','Write stopped: the device has restarted','bad')}   // else an old answer
 if(writing&&wn>writeNo){writing=false;msg('cfgMsg','Another write was started meanwhile: check the values','warn')}
 if(writing&&wn===writeNo&&(c.w==='done'||c.w==='failed'||c.w==='idle')){writing=false;
  if(c.w==='done'){edit=[{},{}];msg('cfgMsg',c.msg,'ok')}else msg('cfgMsg',c.msg||'Write stopped','bad')}
 else if(writing&&wn===writeNo)msg('cfgMsg',c.msg,'warn');
 $('inst').disabled=st.locked||upBusy||upWait||writing;   // no uploads while the engine turns
 const u=st.upd;
 if(u.wait){upWait=true;msg('fwMsg','Uploaded '+u.ver+'. Confirm the install on the device (Install on its screen).','warn')}
 else if(upWait){upWait=false;$('inst').disabled=false;$('prog').style.width='0';
  if(/^Installed/.test(u.msg)){msg('fwMsg','Installed. The device restarts; reloading in 10 s','ok');setTimeout(()=>location.reload(),10000)}
  else if(!u.msg){msg('fwMsg','The device has restarted, running '+st.fw+'; reloading','ok');setTimeout(()=>location.reload(),4000)}   // a cancel always says why
  else msg('fwMsg',u.msg,'bad')}
 dispPaint();
 const z=st.rst;$('rst').disabled=st.locked||z.wait||writing;
 if(z.wait){rstWait=true;msg('rMsg','Confirm the reset on the device\'s screen within 2 minutes.','warn')}
 else if(rstWait){rstWait=false;z.msg?msg('rMsg',z.msg,'bad'):msg('rMsg','The device has restarted.','ok')}
 wifiMode=st.wifi.mode;$('wcli').hidden=wifiMode===2;$('wfgt').hidden=wifiMode===2||!st.wifi.ssid;$('wsave').textContent=wifiMode===2?'Save and join':'Save';
 $('wifiNow').textContent=['Wi-Fi off','Access point mode','Client mode'][st.wifi.mode]+(st.wifi.ssid?' · saved network: '+st.wifi.ssid:' · no client network saved');
 paint()}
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
 if(now&&!confirm('Join '+n+' now? This page loses its link; open it again on that network (ign-mc.local). If the device can\'t join, switch it to AP on its Wi-Fi page.'))return;
 try{await post('/api/wifi',p);msg('wMsg',cli||now?'Saved. The device joins '+n+'; reconnect there (ign-mc.local)':'Saved','ok')}catch(e){msg('wMsg',e.message,'bad')}}
$('wfgt').onclick=async()=>{if(!confirm('Forget the saved network? To use client mode again, enter it again.'))return;
 try{await post('/api/wifi',new URLSearchParams({forget:1}));msg('wMsg','Saved network forgotten','ok')}catch(e){msg('wMsg',e.message,'bad')}};
$('wsave').onclick=()=>wifi(false);$('wcli').onclick=()=>wifi(true);

// Configuration card: E-Mag page options (filled from /api/state until edited) and the
// factory reset, which only asks the device: someone has to tap Reset on its screen.
let dispEdit=false,rstWait=false;
function dispShowVr(){$('dVrBox').style.display=$('dVm').value==='1'?'':'none';$('dRcBox').style.display=$('dRs').value==='2'?'':'none'}
function dispPaint(){const d=st&&st.disp;if(!d||dispEdit)return;$('dCoil').value=String(d.coil);$('dVm').value=String(d.vm);$('dVr').value=d.vr;$('dRs').value=String(d.rs||0);if(d.rc!=null)$('dRc').value=d.rc;if(d.bmin!=null)$('dBmin').value=String(d.bmin);dispShowVr()}
for(const id of ['dCoil','dVm','dVr','dRs','dRc','dBmin'])$(id).oninput=()=>{dispEdit=true;dispShowVr();msg('dMsg','')};
$('dUndo').onclick=()=>{dispEdit=false;dispPaint();msg('dMsg','')};
$('dSave').onclick=async()=>{const vr=+$('dVr').value,rc=+$('dRc').value;
 if(!(vr>=500&&vr<=2800&&vr%100===0)){msg('dMsg','Rpm: 500 to 2800, in steps of 100','bad');return}
 if(!(rc>=800&&rc<=2500&&rc%100===0)){msg('dMsg','Hybrid rpm: 800 to 2500, in steps of 100','bad');return}
 try{await post('/api/display',new URLSearchParams({coil:$('dCoil').value,vm:$('dVm').value,vr,rs:$('dRs').value,rc,bmin:$('dBmin').value}));dispEdit=false;msg('dMsg','Saved','ok')}catch(e){msg('dMsg',e.message,'bad')}};
$('rst').onclick=async()=>{const w=$('rWifi').checked;
 if(!confirm('Reset to factory defaults'+(w?', Wi-Fi included':'')+'? Then confirm it on the device\'s screen.'))return;
 try{await post('/api/reset',new URLSearchParams({wifi:w?1:0}));rstWait=true;msg('rMsg','Confirm the reset on the device\'s screen within 2 minutes.','warn')}catch(e){msg('rMsg',e.message,'bad')}};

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
