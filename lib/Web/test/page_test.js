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
const side = o => ({live: true, fresh: true, ts: false, c: -3, n: 25, m: 11, d: 0, t: 2, p: 265.7, u: 41, l: 3, run: 'base', x: [], ...o});
const none = {c: null, n: null, m: null, d: null, t: null, p: null, l: null, live: false, fresh: false, run: 'none'};
const BASE = {c: -3, n: 25, m: 11, d: 0, t: 2, l: 3};
const state = o => ({fw: '2026-12-18-0000', locked: false, lockRpm: 50, bus: 12.4, pw: {v: 4.94, vmin: 4.9, t: 39, chip: 'AXP2101'}, vib: null,
  disp: {coil: 0, vm: 0, vr: 2000, rs: 0, rc: 1400, bmin: 15}, rst: {wait: false, msg: ''}, base: BASE,
  cfg: {wn: 0, bn: 7, tw: 0, eq: true, on: true, w: 'idle', msg: '', sides: [side(), side()]},
  tp: {on: 0, nr: 0, max: 4, p: [null, null]}, upd: {wait: false, ver: '', msg: ''}, wifi: {mode: 1, ssid: ''}, ...o});

const nodes = {}, errors = [], posts = [];
let finished = false;
let dev = state(), online = true, postReply = {status: 200, text: '1'}, confirmed = true, asked = '';
const answer = (status, body, h = {}) => ({ok: status < 400, status, headers: {get: k => h[k] ?? null}, text: async () => String(body), json: async () => JSON.parse(JSON.stringify(body)), arrayBuffer: async () => new ArrayBuffer(0)});
const box = {console: {...console, error: e => errors.push(e)}, URLSearchParams, TextEncoder, Promise, Date, Math, JSON, Uint32Array, Uint8Array, Blob,
  FormData: class { append() {} }, XMLHttpRequest: class { constructor() { this.upload = {}; box.xhr = this; } open() {} setRequestHeader() {} send() {} },
  URL: {createObjectURL: () => '', revokeObjectURL() {}}, localStorage: {getItem: () => null, setItem() {}, removeItem() {}}, location: {reload() { box.reloaded = true; }, host: 'x'},
  confirm() { throw new Error('browser pop-up'); }, alert() { throw new Error('browser pop-up'); }, setTimeout: () => 0, clearTimeout() {}, setInterval: () => 0, clearInterval() {}, requestAnimationFrame: () => 0, addEventListener() {}, devicePixelRatio: 1,
  getComputedStyle: () => ({getPropertyValue: () => '#000', color: '#000'}), matchMedia: () => ({matches: false, addEventListener() {}}), navigator: {userAgent: ''},
  document: {hidden: false, documentElement: el(), body: el(), createElement: el, createTextNode: t => ({textContent: t}), addEventListener() {}, querySelectorAll: () => [], querySelector: () => el(),
    getElementById: id => ids.has(id) ? nodes[id] ??= Object.assign(el(), {hidden: id === 'ask'}) : null},
  fetch: async (url, opt) => {
    if (!online) throw new Error('offline');
    if (opt?.method === 'POST') { posts.push([url, String(opt.body)]); return answer(postReply.status, postReply.text); }
    if (url.startsWith('/api/state')) return answer(200, dev);
    if (url.startsWith('/api/logs')) return answer(200, {sd: true, cur: 'LOG0002.TXT', busy: false, files: [{n: 'LOG0002.TXT', s: 1000, t: 12}, {n: 'LOG0001.TXT', s: 2000, t: -1}]});
    return answer(200, 'TD: 1.000 L1800 R1800 TD +0.0 Ok G0/0\n', {'X-Next': '10'});
  }};
box.window = box.self = box.globalThis = box;
vm.createContext(box);
vm.runInContext(script + '\n;globalThis.T={poll,edit:()=>edit,writing:()=>writing,sel,cell}', box);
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
  await poll({cfg: cfg({on: false, sides: [side(none), side(none)]})});
  assert.match(text('cfgOn'), /open the Config page/);
  assert.equal(nodes.cfgOn.className, 'note cfgn');
  assert.equal(box.T.sel.n.value, 25);        // BASE is known without the ignitions
  assert.deepEqual([box.T.sel.n.disabled, box.T.cell.n[0].textContent], [true, '--']);
  for (const rs of [0, 1, 2]) await poll({disp: {...state().disp, rs}});
  for (const o of [0, 1]) await poll({vib: {rpm: 1800, rms: .5, x1: .04, x2: .07, o, lost: 0}});

  // A button that may ask first: answers the box in the page
  const click = async b => {
    const done = b.onclick({target: b});
    await settle();
    if (!nodes.ask.hidden) { asked = text('askQ'); assert(nodes.main.inert); await nodes[confirmed ? 'askYes' : 'askNo'].onclick(); assert(nodes.ask.hidden && !nodes.main.inert); }
    await done;
  };
  const acts = () => nodes.cfgAct.hidden ? [] : nodes.cfgAct.children.map(b => b.textContent + (b.disabled ? ' (off)' : ''));
  const press = async t => { posts.length = 0; asked = ''; await click(nodes.cfgAct.children.find(b => b.textContent === t)); return posts.pop(); };
  const looks = k => box.T.cell[k].map(c => c.className);

  // All as BASE: nothing to say, nothing to do
  await poll({});
  assert.deepEqual([nodes.cfgBox.hidden, acts(), nodes.write.disabled, looks('n')], [true, [], true, ['', '']]);
  assert.equal(box.T.cell.n[0].textContent, '35.0°');

  // No BASE: both the same, different, one answering
  await poll({base: null, cfg: cfg({bn: 0})});
  assert.match(text('cfgBox'), /^No BASE stored yet.*Store these values/);
  assert.deepEqual(acts(), ['Store as BASE']);
  assert.deepEqual(await press('Store as BASE'), ['/api/base', 'act=take&side=0&bn=0']);
  assert.match(asked, /both ignitions have now as BASE\?/);
  assert.equal(nodes.tpBody.hidden, true);
  assert.equal(nodes.tpTodo.hidden, false);
  await poll({base: null, cfg: cfg({bn: 0, eq: false, sides: [side({run: 'none'}), side({n: 24, run: 'none'})]})});
  assert.deepEqual([acts(), looks('n'), looks('c')], [['Use left as BASE', 'Use right as BASE'], ['x', 'x'], ['', '']]);
  assert.equal(box.T.sel.n.value, '');        // not chosen yet
  assert.deepEqual(await press('Use right as BASE'), ['/api/base', 'act=take&side=1&bn=0']);
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  assert.equal(nodes.write.disabled, false);
  posts.length = 0;
  await click(nodes.write);
  assert.deepEqual(posts.pop(), ['/api/base', 'act=save&bn=0&sides=3&n=24']);
  await poll({cfg: cfg({wn: 1, w: 'done', msg: 'Written and read back'})});
  // They differ in two settings, one entered: says which one is missing
  await poll({base: null, cfg: cfg({bn: 0, eq: false, sides: [side({run: 'none'}), side({n: 24, c: -2, run: 'none'})]})});
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  assert.equal(nodes.write.disabled, true);
  assert.match(text('cfgBox'), /Left and right differ, so also choose: [^,]*shift[^,]*\.$/i);
  nodes.undo.onclick();
  await poll({base: null, cfg: cfg({bn: 0, eq: false, sides: [side({run: 'none'}), side(none)]})});
  assert.deepEqual(acts(), ['Use left as BASE', 'Use right as BASE (off)']);
  assert.equal(box.T.sel.n.value, '');        // nothing stored: nothing shown as BASE
  box.T.sel.m.value = 12; box.T.sel.m.onchange();
  assert.deepEqual([box.T.sel.m.value, box.T.sel.n.value], [12, 25]);
  nodes.undo.onclick();

  // Left not on BASE, the LED mode with it
  await poll({cfg: cfg({tw: 1, eq: false, sides: [side({n: 19, l: 1, run: 'other', x: ['n', 'l']}), side()]})});
  assert.equal(text('cfgBox'), 'Left is not on BASE: max ADV 26.6°, BASE 35.0°; LED mode Mode, BASE Sens.');
  assert.deepEqual([acts(), looks('n'), looks('l'), looks('c')], [['Write BASE to left', 'Use left as BASE'], ['x', ''], ['x', ''], ['', '']]);
  confirmed = false;
  assert.equal(await press('Write BASE to left'), undefined);
  confirmed = true;
  assert.deepEqual(await press('Write BASE to left'), ['/api/base', 'act=write&sides=1&bn=7']);
  assert.match(asked, /LED mode of the left ignition changes from Mode to Sens/);
  assert(box.T.writing());
  await poll({cfg: cfg({wn: 1, w: 'writing', msg: 'Writing'})});
  assert(box.T.writing());
  await poll({cfg: cfg({wn: 1, w: 'done', msg: 'Written and read back'})});
  assert.equal(text('cfgMsg'), 'Written and read back');
  assert(!box.T.writing());
  await poll({cfg: cfg({wn: 1})});
  assert.equal(text('cfgMsg'), 'Written and read back');
  await poll({cfg: cfg({wn: 2, w: 'failed', msg: 'x'})});   // a later one, from the unit
  assert.equal(text('cfgMsg'), '');
  // Both wrong, one of them on a preset; and a write that wasn't finished
  const p = [{name: 'CLIMB', n: 23, c: -3, k: 3, ok: 1}, null];
  await poll({tp: {...state().tp, p}, cfg: cfg({tw: 3, sides: [side({run: 'other', d: 1, x: ['d']}), side({n: 23, run: 'p1', x: ['n']})]})});
  assert.equal(text('cfgBox'), 'Left is not on BASE: start delay 1, BASE 0. Right runs CLIMB.');
  assert.deepEqual(acts(), ['Write BASE to both', 'Use left as BASE']);
  await poll({cfg: cfg({tw: 2, sides: [side(), side({ts: true, fresh: false})]})});
  assert.match(text('cfgBox'), /^Right: the last write failed/);
  assert.deepEqual(acts(), ['Write BASE to right']);
  // An unfinished write, other values: they can become BASE as well
  await poll({cfg: cfg({tw: 1, eq: false, sides: [side({n: 18, run: 'other', x: ['n'], ts: true}), side()]})});
  assert.deepEqual(acts(), ['Write BASE to left', 'Use left as BASE']);
  assert.deepEqual(await press('Use left as BASE'), ['/api/base', 'act=take&side=0&bn=7']);
  assert.match(asked, /^Use the values the left ignition has now as BASE\? Nothing is written to the ignitions\.$/);
  // Can't become BASE: why
  await poll({cfg: cfg({tw: 1, sides: [side({t: 0, run: 'other', x: ['t'], fresh: false, no: 'Tach ppr out of range'}), side()]})});
  assert.match(text('cfgBox'), /Left can't be used as BASE: Tach ppr out of range\. Enter the right values in the BASE column\.$/);
  // Nobody answers: nothing to write to
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  assert.equal(nodes.write.disabled, false);
  await poll({cfg: cfg({sides: [side(none), side(none)]})});
  assert.equal(nodes.write.disabled, true);
  nodes.undo.onclick();
  // An unfinished write to a side that is silent, or with the Config page closed
  await poll({cfg: cfg({sides: [side(), side({ts: true, live: false, fresh: false, run: 'none'})]})});
  assert.match(text('cfgBox'), /^The last write to the right ignition wasn't finished: BASE may not be stored in it\./);
  assert.deepEqual(acts(), []);
  await poll({cfg: cfg({on: false, sides: [side({ts: true}), side()]})});
  assert.match(text('cfgBox'), /The last write to the left ignition wasn't finished/);
  // A preset's timing with another setting off: no button to go back, so the values can be entered
  await poll({tp: {...state().tp, p}, cfg: cfg({tw: 2, eq: false, sides: [side(), side({n: 23, d: 1, run: 'other', x: ['n', 'd'], no: "A preset's timing is running"})]})});
  assert.match(text('cfgBox'), /Right can't be used as BASE: A preset's timing is running\. To keep its values, enter them in the BASE column\.$/);
  // Presets running
  await poll({tp: {...state().tp, p}, cfg: cfg({sides: [side({n: 23, run: 'p1', x: ['n']}), side({n: 23, run: 'p1', x: ['n']})]})});
  assert.deepEqual([text('cfgBox'), nodes.cfgBox.className, looks('n'), acts()], ['Both run CLIMB.', 'banner yel', ['w', 'w'], ['Back to BASE', 'Write BASE to both']]);
  await poll({tp: {...state().tp, p}, cfg: cfg({sides: [side({n: 23, run: 'p1', x: ['n']}), side()]})});
  assert.deepEqual([text('cfgBox'), looks('n')], ['Left runs CLIMB. Right runs BASE.', ['x', '']]);
  assert.deepEqual(acts(), ['Back to BASE', 'Write BASE to left']);
  assert.deepEqual(await press('Back to BASE'), ['/api/base', 'act=back']);
  await poll({cfg: cfg({wn: 1, w: 'done', msg: 'Back on BASE'})});
  // Engine turning: shown, no buttons
  await poll({locked: true, tp: {...state().tp, p}, cfg: cfg({on: false, sides: [side({...none, run: 'p1', x: ['n']}), side({...none, run: 'p1', x: ['n']})]})});
  assert.deepEqual([text('cfgBox'), acts()], ['Both run CLIMB.', []]);
  // Not on the Config page: ADV shift and max ADV of the set each side was last known on, the rest unknown
  const shown = k => box.T.cell[k].map(e => e.textContent);
  const offCfg = (l, r, o) => ({tp: {...state().tp, p}, cfg: cfg({on: false, sides: [side({...none, ...l}), side({...none, ...r})]}), ...o});
  await poll(offCfg({run: 'p1', x: ['n']}, {run: 'p1', x: ['n']}));
  const base = {n: '35.0°', c: '-4.2°'}, climb = shown('n')[0];
  assert.notEqual(climb, '--');
  assert.notEqual(climb, base.n);
  assert.deepEqual([shown('n'), looks('n'), shown('m'), acts()], [[climb, climb], ['w', 'w'], ['--', '--'], []]);
  assert.match(text('cfgAge'), /not live/);
  await poll(offCfg({run: 'p1', x: ['n']}, {run: 'base'}));
  assert.deepEqual([shown('n'), shown('c')[1], looks('n')], [[climb, base.n], base.c, ['x', '']]);
  await poll(offCfg({run: 'other', x: ['n']}, {run: 'none'}));     // no known set: nothing made up
  assert.deepEqual([shown('n'), shown('c'), text('cfgAge')], [['--', '--'], ['--', '--'], '']);
  await poll(offCfg({run: 'p1', x: ['n']}, {run: 'p1', x: ['n']}, {disp: {...state().disp, fit: 1}}));
  assert.deepEqual(shown('n'), [climb, '--']);                     // the right isn't fitted
  await poll(offCfg({run: 'p2'}, {run: 'base'}, {base: null}));    // set gone
  assert.deepEqual(shown('n'), ['--', '--']);
  await poll({cfg: cfg({sides: [side(none), side()]})});           // Config page shown: only what is read
  assert.equal(shown('n')[0], '--');
  // [hidden] has to win over the button row's display:flex (the fake DOM knows no CSS)
  assert.match(html, /\.row\[hidden\]\{display:none\}/);

  // An edited BASE: asks first, sends all of it with BASE's number, back to the same = no edit
  await poll({});
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  assert.deepEqual([edited(), nodes.write.disabled], ['{"n":24}', false]);
  await poll({});                             // not overwritten by the next answer
  assert.equal(box.T.sel.n.value, 24);
  box.T.sel.n.value = 25; box.T.sel.n.onchange();
  assert.deepEqual([edited(), nodes.write.disabled], ['{}', true]);
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  posts.length = 0;
  confirmed = false;
  await click(nodes.write);
  assert.equal(posts.length, 0);
  confirmed = true;
  await click(nodes.write);
  assert.deepEqual(posts.pop(), ['/api/base', 'act=save&bn=7&sides=3&n=24']);
  await poll({base: {...BASE, n: 24}, cfg: cfg({wn: 1, w: 'failed', msg: 'Left max ADV not confirmed'})});
  assert.equal(text('cfgMsg'), 'Left max ADV not confirmed');
  await poll({base: {...BASE, n: 24}, cfg: cfg({wn: 2})});
  nodes.undo.onclick();
  assert.equal(edited(), '{}');

  // The page goes on while a question is open: it stays while it still fits, and closes when it doesn't
  assert.doesNotMatch(script, /\b(confirm|alert|prompt)\(/);      // apps showing the page may hide the browser's own
  const wrong = cfg({tw: 1, eq: false, sides: [side({n: 19, run: 'other', x: ['n']}), side()]});
  const left = o => ({...wrong, sides: [side({n: 19, run: 'other', x: ['n'], ...o}), side()]});
  for (const [button, change] of [
    ['Write BASE to left', {locked: true, cfg: wrong}], ['Write BASE to left', {cfg: {...wrong, on: false}}],
    ['Write BASE to left', {cfg: {...wrong, bn: 8}}], ['Write BASE to left', {cfg: {...wrong, w: 'writing', wn: 9}}],
    ['Write BASE to left', {cfg: left({l: 1})}],                    // the question has to name the LED mode now
    ['Use left as BASE', {cfg: left({n: 18})}]]) {                  // not the values that were on the page
    await poll({cfg: wrong});
    posts.length = 0;
    const done = nodes.cfgAct.children.find(b => b.textContent === button).onclick();
    assert.equal(nodes.ask.hidden, false);
    await poll({cfg: wrong});
    assert.equal(nodes.ask.hidden, false);
    await poll(change);
    await done;
    assert.deepEqual([nodes.ask.hidden, posts.length], [true, 0], button);
    assert.match(text('cfgMsg'), /^Not done: something changed/);
    nodes.askYes.onclick();                                         // a late tap does nothing
    await settle();
    assert.equal(posts.length, 0);
  }
  // Reset and Wi-Fi ask in the page as well
  await poll({wifi: {mode: 1, ssid: 'HANGAR'}});
  for (const [id, url, q] of [['rst', '/api/reset', /^Reset to factory defaults\?/], ['wfgt', '/api/wifi', /^Forget the saved network\?/]])
    for (const yes of [false, true]) {
      posts.length = 0; asked = ''; confirmed = yes;
      await click(nodes[id]);
      assert.match(asked, q);
      assert.deepEqual(posts.map(p => p[0]), yes ? [url] : []);
    }
  await poll({wifi: {mode: 2, ssid: 'HANGAR'}});
  box.document.getElementById('ssid').value = 'HOME'; box.document.getElementById('wpass').value = ''; posts.length = 0; asked = '';
  await click(nodes.wsave);
  assert.match(asked, /^Join HOME now\?/);
  assert.deepEqual(posts.map(p => p[0]), ['/api/wifi']);

  // Unsaved changes: the other buttons wait, and a write they didn't ask for keeps them
  const off = cfg({tw: 1, eq: false, sides: [side({n: 19, run: 'other', x: ['n']}), side()]});
  await poll({cfg: off});
  assert.deepEqual(acts(), ['Write BASE to left', 'Use left as BASE']);
  await press('Write BASE to left');
  await poll({cfg: {...off, wn: 1, w: 'writing', msg: 'Writing'}});
  assert.deepEqual([text('cfgBox'), acts()], ['A write is running.', []]);
  box.T.edit().m = 12;
  await poll({cfg: cfg({wn: 1, w: 'done', msg: 'Left written and read back'})});
  assert.equal(edited(), '{"m":12}');
  await poll({cfg: off});
  assert.deepEqual(acts(), ['Write BASE to left (off)', 'Use left as BASE (off)']);
  assert.match(text('cfgBox'), /Save or undo your changes first/);
  await poll({base: {...BASE, m: 12}, cfg: off});   // stored after all (its answer was lost): no change any more
  assert.equal(edited(), '{}');
  assert.deepEqual(acts(), ['Write BASE to left', 'Use left as BASE']);
  // A write started elsewhere: nothing to press here
  await poll({cfg: cfg({wn: 5, w: 'writing', msg: 'Writing', tw: 1})});
  assert.deepEqual([acts(), box.T.sel.n.disabled], [[], true]);
  // One side silent: asked about the other only, and said afterwards
  await poll({cfg: cfg({eq: false, sides: [side(), side(none)]})});
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  posts.length = 0;
  await click(nodes.write);
  assert.deepEqual(posts.pop(), ['/api/base', 'act=save&bn=7&sides=1&n=24']);
  assert.match(asked, /write them to the left ignition only\?.*right ignition doesn't answer/s);
  await poll({base: {...BASE, n: 24}, cfg: cfg({wn: 1, w: 'done', msg: 'Left written and read back', sides: [side(), side({...none, un: true})]})});
  assert.deepEqual([edited(), nodes.cfgBox.hidden], ['{}', false]);
  assert.match(text('cfgBox'), /^ ?The right ignition hasn't been compared with this BASE yet/);

  // One ignition fitted: the other one is missed nowhere
  const one = {disp: {...state().disp, fit: 2}};
  await poll({...one, base: null, cfg: cfg({bn: 0, eq: false, sides: [side(none), side(none)]})});
  assert.deepEqual([text('cfgBox'), acts()], ['No BASE stored yet. Reading the right ignition.', []]);
  await poll({...one, base: null, cfg: cfg({bn: 0, eq: false, sides: [side(none), side({run: 'none', t: 0, fresh: false, no: 'Tach ppr out of range'})]})});
  assert.equal(text('cfgBox'), 'No BASE stored yet. Right can\'t be used as BASE: Tach ppr out of range. Enter the right values in the BASE column.');
  await poll({...one, base: null, cfg: cfg({bn: 0, sides: [side(none), side({run: 'none'})]})});
  assert.deepEqual([text('thL'), text('thR'), text('cfgAge'), acts()], ['Left (not fitted)', 'Right', 'live from the right ignition', ['Store as BASE']]);
  assert.deepEqual(await press('Store as BASE'), ['/api/base', 'act=take&side=1&bn=0']);
  assert.match(asked, /the right ignition has now as BASE\?/);
  await poll({...one, cfg: cfg({sides: [side(none), side()]})});
  assert.equal(nodes.cfgBox.hidden, true);
  box.T.sel.n.value = 24; box.T.sel.n.onchange();
  posts.length = 0;
  await click(nodes.write);
  assert.deepEqual(posts.pop(), ['/api/base', 'act=save&bn=7&sides=2&n=24']);
  assert.match(asked, /write them to the right ignition\?/);
  assert.doesNotMatch(asked, /doesn't answer|only\?/);
  await poll({...one, base: {...BASE, n: 24}, cfg: cfg({wn: 1, w: 'done', msg: 'Written and read back', sides: [side(none), side({n: 24})]})});
  await poll({});
  assert.deepEqual([text('thL'), nodes.dFit.value], ['Left', '3']);
  nodes.dFit.value = '1'; nodes.dFit.oninput();
  nodes.dVr.value = 2000; nodes.dRc.value = 1400;
  posts.length = 0;
  await nodes.dSave.onclick();
  assert.match(posts.pop()[1], /^fit=1&coil=0&/);
  // Only if it was changed here: another browser may have changed it meanwhile
  await poll({});
  nodes.dCoil.value = '1'; nodes.dCoil.oninput();
  await poll({...one});
  await nodes.dSave.onclick();
  assert.match(posts.pop()[1], /^coil=1&/);
  await poll({});

  // Discrete alert output: why it is on, the test also with the engine turning
  const so = (o, more = {}) => poll({so: {on: true, why: 0, test: 0, ...o}, disp: {...state().disp, so: 2}, ...more});
  assert.equal(nodes.soBox.hidden, true);
  await so({on: false});
  assert.deepEqual([nodes.soBox.hidden, text('soNow'), nodes.dSo.value], [false, 'Off', '2']);
  await so({why: 1}); assert.equal(text('soNow'), 'On: TD alarm');
  await so({why: 2}); assert.equal(text('soNow'), 'On: not on BASE');
  await so({why: 3, test: 4200}, {locked: true}); assert.equal(text('soNow'), 'On (test, 5 s)');
  assert.ok(!nodes.soTest.disabled);
  posts.length = 0;
  await nodes.soTest.onclick();
  assert.deepEqual(posts.pop(), ['/api/status', 'test=1']);
  await poll({});

  // Timing presets: the fields, saving
  const tp = o => ({...state().tp, p: [{name: 'CLIMB', n: 23, c: -3, k: 3, ok: 1}, null], ...o});
  // Factory reset: warns while a preset could still run unseen
  await poll({tp: tp({nr: 1})});
  await click(nodes.rst);
  assert.match(asked, /may still run a timing preset/);
  await poll({tp: tp()});
  await click(nodes.rst);
  assert.doesNotMatch(asked, /timing preset/);
  posts.length = 0;
  await poll({rst: {wait: false, msg: 'Cancelled on the device'}, tp: tp()});
  assert.equal(nodes.tpBody.hidden, false);
  assert.equal(text('tpBn'), '35.0°');
  assert.equal(nodes.tpN1.value, 'CLIMB');
  assert.equal(nodes.tpA1.value, 23);
  assert.deepEqual([nodes.tpA1.children[0].value, nodes.tpA1.children.at(-1).value], [21, 29]);
  assert.equal(nodes.tpA1.children[2].textContent, '32.2° (-2.8°)');
  assert.deepEqual([nodes.tpS1.children[0].value, nodes.tpS1.children.at(-1).value], [-7, 1]);
  assert.deepEqual([nodes.tpK1.value, nodes.tpK1.children.length, nodes.tpK1.style.borderLeftColor, nodes.tpK2.value], [3, 6, '#b040ff', 0]);
  assert.equal(nodes.tpSave.disabled, true);
  assert.equal(nodes.tpN2.disabled, true);
  assert.equal(nodes.tpCfg.hidden, true);
  await poll({tp: tp(), cfg: cfg({on: false})});   // only with the Config page open on the device
  assert.equal(nodes.tpCfg.hidden, false);
  assert.match(text('tpCfg'), /^To change presets, open the Config page/);
  for (const id of ['tpOn', 'tpU1', 'tpU2', 'tpN1', 'tpSave']) assert.equal(nodes[id].disabled, true, id);
  for (const on of [false, true]) {              // engine turning: says so, whatever page the unit shows
    await poll({locked: true, tp: tp(), cfg: cfg({on})});
    assert.equal(nodes.tpCfg.hidden, false);
    assert.match(text('tpCfg'), /^Engine turning: presets can't be changed/);
    assert.equal(nodes.tpSave.disabled, true);
    for (const id of ['inst', 'rst']) assert.equal(nodes[id].disabled, true, id);
    for (const id of ['fwLock', 'rLock']) assert.equal(nodes[id].hidden, false, id);
  }
  await poll({tp: tp()});
  for (const id of ['fwLock', 'rLock']) assert.equal(nodes[id].hidden, true, id);
  await poll({tp: tp()});
  assert.equal(nodes.tpCfg.hidden, true);
  nodes.tpU2.checked = true; nodes.tpN2.value = ' lean-1 '; nodes.tpS2.value = -2; nodes.tpOn.checked = true; nodes.tpU2.oninput();
  nodes.tpK2.value = 4; nodes.tpK2.oninput();
  assert.equal(nodes.tpK2.style.borderLeftColor, '#00c8e0');
  assert.equal(nodes.tpN2.disabled, false);
  await poll({tp: tp()});                     // typing isn't overwritten by the next answer
  assert.equal(nodes.tpN2.value, ' lean-1 ');
  assert.equal(nodes.tpSave.disabled, false);
  postReply = {status: 409, text: 'Both presets have the same values'};
  await nodes.tpSave.onclick();
  assert.equal(text('tpMsg'), 'Both presets have the same values');
  assert.equal(nodes.tpN2.value, ' lean-1 ');
  postReply = {status: 200, text: '1'};
  posts.length = 0;
  await nodes.tpSave.onclick();
  assert.deepEqual(posts.pop(), ['/api/presets', 'on=1&n1=CLIMB&a1=23&s1=-3&k1=3&n2=LEAN-1&a2=25&s2=-2&k2=4']);
  await poll({base: {...BASE, n: 15, c: 8}, tp: tp({p: [null, null]})});   // ranges end at 14 and +9
  assert.equal(nodes.tpA1.children[0].value, 14);
  assert.equal(nodes.tpS1.children.at(-1).value, 9);
  await poll({base: {...BASE, n: 30}, tp: tp({p: [{name: 'CLIMB', n: 23, c: -3, k: 3, ok: 0}, null]})});
  assert.match(text('tpMsg'), /^CLIMB doesn't fit BASE any more/);
  assert.equal(nodes.tpSave.disabled, false);
  await poll({tp: tp()});
  assert.equal(text('tpMsg'), '');

  // One lost answer isn't a restart; an install waiting on the device stays waiting
  await poll({upd: {wait: true, ver: '2026-12-19-0000', msg: ''}});
  for (let i = 0; i < 3; i++) { online = false; await poll(); online = true; await poll(); }
  assert.match(text('fwMsg'), /Confirm the install/);
  assert.equal(text('eng'), 'Engine stopped');
  online = false;
  await poll({});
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
    if (nodes[id][h]) { await (h === 'onclick' ? click(nodes[id]) : nodes[id][h]({target: nodes[id]})); await settle(); }
  await poll({});
  finished = true;
  console.log('Web page script: all tests passed');
  process.exit(0);
})().catch(e => { console.error(e); process.exit(1); });
// Waiting for something that never comes ends node without an error
process.on('exit', () => { if (!finished) { console.error('Test stopped before its end'); process.exitCode = 1; } });
process.on('unhandledRejection', e => { console.error(e); process.exit(1); });
