// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Runs the web page's script against a small fake DOM and device answers, so a
// missing function or element fails here and not in the browser.
//   node lib/Web/test/page_test.js
const fs = require('fs'), path = require('path'), vm = require('vm'), assert = require('assert');
const html = fs.readFileSync(path.join(__dirname, '../src/WebPage.h'), 'utf8');
const script = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]).join('\n');
const ids = new Set([...html.matchAll(/\bid="([^"]+)"/g)].map(m => m[1]));

const canvas = new Proxy({}, {get: (t, k) => k in t ? t[k] : k === 'measureText' ? () => ({width: 10}) : () => canvas, set: (t, k, v) => (t[k] = v, true)});
function el(tag = 'div') {
  const classes = new Set();
  return {tag, style: {}, dataset: {}, children: [], hidden: false, disabled: false, checked: false, value: '', textContent: '', innerHTML: '',
    files: [], className: '', clientWidth: 300, clientHeight: 100, scrollTop: 0, scrollHeight: 0,
    classList: {add: c => classes.add(c), remove: c => classes.delete(c), contains: c => classes.has(c), toggle: (c, on) => on ?? !classes.has(c) ? classes.add(c) : classes.delete(c)},
    appendChild(c) { this.children.push(c); return c; }, append(...c) { this.children.push(...c); }, insertBefore(c) { this.children.unshift(c); return c; },
    replaceChildren(...c) { this.children = c; }, removeChild() {}, remove() {}, insertRow() { return this.appendChild(el('tr')); }, insertCell() { return this.appendChild(el('td')); },
    setAttribute() {}, getAttribute: () => null, addEventListener() {}, querySelectorAll: () => [], querySelector: () => null,
    getContext: () => canvas, getBoundingClientRect: () => ({width: 300, height: 100, left: 0, top: 0}), click() {}, focus() {}, scrollIntoView() {}};
}
const side = o => ({live: true, fresh: true, c: -3, n: 25, m: 11, d: 0, t: 2, p: 265.7, u: 41, l: 3, st: {r: 'same', n: 1, t: 0, fw: 'x', k: 0, w: {c: -3, n: 25, m: 11, d: 0, t: 2, l: 3}, x: []}, ...o});
const state = o => ({fw: '2026-12-18-0000', locked: false, lockRpm: 50, bus: 12.4, pw: {v: 4.94, vmin: 4.9, t: 39, chip: 'AXP2101'}, vib: null,
  disp: {coil: 0, vm: 0, vr: 2000, rs: 0, rc: 1400, bmin: 15}, rst: {wait: false, msg: ''}, cfg: {wn: 0, on: true, w: 'idle', msg: '', sides: [side(), side({n: 24})]},
  upd: {wait: false, ver: '', msg: ''}, wifi: {mode: 1, ssid: ''}, ...o});

const nodes = {}, errors = [], posts = [];
let dev = state(), online = true, postReply = {status: 200, text: '1'}, confirmed = true;
const answer = (status, body, h = {}) => ({ok: status < 400, status, headers: {get: k => h[k] ?? null}, text: async () => String(body), json: async () => JSON.parse(JSON.stringify(body)), arrayBuffer: async () => new ArrayBuffer(0)});
const box = {console: {...console, error: e => errors.push(e)}, URLSearchParams, TextEncoder, Promise, Date, Math, JSON, Uint32Array, Uint8Array, Blob,
  FormData: class { append() {} }, XMLHttpRequest: class { constructor() { this.upload = {}; box.xhr = this; } open() {} setRequestHeader() {} send() {} },
  URL: {createObjectURL: () => '', revokeObjectURL() {}}, localStorage: {getItem: () => null, setItem() {}, removeItem() {}}, location: {reload() { box.reloaded = true; }, host: 'x'},
  confirm: () => confirmed, alert() {}, setTimeout: () => 0, clearTimeout() {}, setInterval: () => 0, clearInterval() {}, requestAnimationFrame: () => 0, addEventListener() {}, devicePixelRatio: 1,
  getComputedStyle: () => ({getPropertyValue: () => '#000', color: '#000'}), matchMedia: () => ({matches: false, addEventListener() {}}), navigator: {userAgent: ''},
  document: {hidden: false, documentElement: el(), body: el(), createElement: el, createTextNode: t => ({textContent: t}), addEventListener() {}, querySelectorAll: () => [], querySelector: () => el(),
    getElementById: id => ids.has(id) ? nodes[id] ??= el() : null},
  fetch: async (url, opt) => {
    if (!online) throw new Error('offline');
    if (opt?.method === 'POST') { posts.push([url, String(opt.body)]); return answer(postReply.status, postReply.text); }
    if (url.startsWith('/api/state')) return answer(200, dev);
    if (url.startsWith('/api/logs')) return answer(200, {sd: true, cur: 'LOG0002.TXT', busy: false, files: [{n: 'LOG0002.TXT', s: 1000, t: 12}, {n: 'LOG0001.TXT', s: 2000, t: -1}]});
    return answer(200, 'TD: 1.000 L1800 R1800 TD +0.0 Ok G0/0\n', {'X-Next': '10'});
  }};
box.window = box.self = box.globalThis = box;
vm.createContext(box);
vm.runInContext(script + '\n;globalThis.T={poll,edit:()=>edit,writing:()=>writing}', box);
const settle = () => new Promise(r => setTimeout(r, 5));
const poll = async o => { if (o) dev = state(o); await box.T.poll(); await settle(); assert.deepStrictEqual(errors.map(e => e.stack || e), [], 'script error'); };
const text = id => nodes[id]?.textContent ?? '';
const cfg = o => ({...state().cfg, ...o});
const edited = () => JSON.stringify(box.T.edit());

(async () => {
  await settle();
  await poll();
  assert.equal(text('eng'), 'Engine stopped');
  assert.match(text('cfgOn'), /settings can be changed/);
  assert.equal(text('cfgAge'), 'live from both ignitions');
  await poll({locked: true});
  assert.equal(text('eng'), 'Engine turning');
  assert.equal(nodes.lockBan.hidden, false);
  await poll({cfg: cfg({on: false, sides: [side({live: false}), side({live: false})]})});
  assert.match(text('cfgOn'), /open the Config page/);
  for (const rs of [0, 1, 2]) await poll({disp: {...state().disp, rs}});
  for (const o of [0, 1]) await poll({vib: {rpm: 1800, rms: .5, x1: .04, x2: .07, o, lost: 0}});

  // Not as written: the line and both buttons
  await poll({cfg: cfg({sides: [side({st: {...side().st, r: 'differs', t: 1766000000, x: ['n']}}), side()]})});
  assert.match(text('cfgStored'), /Left not as written/);
  assert.equal(nodes.cfgStoredAct.children.length, 2);
  await nodes.cfgStoredAct.children[0].onclick();
  assert.equal(posts.pop()[0], '/api/stored');

  // Copy: all or nothing, and the hint goes away
  await poll({cfg: cfg({sides: [side({m: null}), side({n: 24, c: 0})]})});
  nodes.copy.onclick();
  assert.equal(edited(), '[{},{}]');
  assert.match(text('cfgMsg'), /still being read/);
  await poll({cfg: cfg({sides: [side(), side({n: 24})]})});
  nodes.copy.onclick();
  assert.equal(edited(), '[{},{"n":25}]');
  assert.equal(text('cfgMsg'), '');

  // Write: asks first, sends the write counter, follows the result
  confirmed = false;
  await nodes.write.onclick();
  assert.equal(posts.length, 0);
  confirmed = true;
  await nodes.write.onclick();
  assert.match(posts.pop()[1], /^r=1&rc=-3&rn=25&.*wn=0/);
  await poll({cfg: cfg({wn: 1, w: 'writing', msg: 'Writing'})});
  assert(box.T.writing());
  await poll({cfg: cfg({wn: 1, w: 'done', msg: 'Written and read back', sides: [side(), side()]})});
  assert.equal(text('cfgMsg'), 'Written and read back');
  assert.equal(edited(), '[{},{}]');

  // A side a failed write didn't store can be written again without an edit
  assert.equal(nodes.write.disabled, true);
  await poll({cfg: cfg({wn: 2, w: 'failed', sides: [side({ts: true}), side()]})});
  assert.equal(nodes.write.disabled, false);
  await nodes.write.onclick();
  assert.match(posts.pop()[1], /^l=1&lc=-3&ln=25&(?!.*r=1)/);
  await poll({cfg: cfg({wn: 1, w: 'done', sides: [side(), side()]})});
  await poll({cfg: cfg({wn: 2, sides: [side({ts: true, n: null}), side()]})});
  assert.equal(nodes.write.disabled, true);

  // One lost answer isn't a restart; an install waiting on the device stays waiting
  await poll({upd: {wait: true, ver: '2026-12-19-0000', msg: ''}});
  for (let i = 0; i < 3; i++) { online = false; await poll(); online = true; await poll(); }
  assert.match(text('fwMsg'), /Confirm the install/);
  assert.equal(text('eng'), 'Engine stopped');
  online = false;
  await poll();
  assert.equal(text('eng'), 'Device not reachable');
  online = true;
  await poll({});
  assert.equal(text('eng'), 'Engine stopped');

  // A refused upload shows the device's reason
  box.document.getElementById('file').files = [{name: 'x.m5fw', size: 10}];
  nodes.inst.onclick();
  dev = state({upd: {wait: false, ver: '', msg: 'Not an IGN-MC firmware'}});
  await box.xhr.onerror();
  assert.equal(text('fwMsg'), 'Not an IGN-MC firmware');

  // Every other button once: nothing undefined behind it
  for (const id of Object.keys(nodes)) for (const h of ['onclick', 'oninput', 'onchange'])
    if (nodes[id][h]) { await nodes[id][h]({target: nodes[id]}); await settle(); }
  await poll({});
  console.log('Web page script: all tests passed');
  process.exit(0);
})().catch(e => { console.error(e); process.exit(1); });
process.on('unhandledRejection', e => { console.error(e); process.exit(1); });
