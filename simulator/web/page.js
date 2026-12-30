// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// The browser version's side of the window: starts the firmware (worker.js), answers the window's and the unit's
// web page's requests with it, and keeps settings, SD card and ignitions in this browser (IndexedDB).
"use strict";
window.SIM = (() => {
  const code = URL.createObjectURL(new Blob([document.getElementById("core").textContent], {type: "text/javascript"}));
  let worker = null, files = {}, waiting = new Map(), id = 0, db = null, keep = false;

  // --- Files kept in the browser; without IndexedDB only until the page is closed
  const idb = r => new Promise((ok, no) => { r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); });
  async function load() {
    // Only one tab saves; others start with a copy.
    keep = !navigator.locks || await new Promise(ok => navigator.locks.request("ign-mc-simulator", {ifAvailable: true}, l => { ok(!!l); return l ? new Promise(() => {}) : null; }).catch(() => ok(true)));
    try {
      const r = indexedDB.open("ign-mc-simulator", 1);
      r.onupgradeneeded = () => r.result.createObjectStore("files");
      db = await idb(r);
      const s = db.transaction("files").objectStore("files"), [k, v] = await Promise.all([idb(s.getAllKeys()), idb(s.getAll())]);
      k.forEach((n, i) => files[n] = v[i]);
    } catch (e) { db = null; }
  }
  function save(f) {
    for (const n in f) if (f[n]) files[n] = f[n]; else delete files[n];
    if (!db || !keep) return;
    try {
      const t = db.transaction("files", "readwrite"), s = t.objectStore("files");
      for (const n in f) if (f[n]) s.put(f[n], n); else s.delete(n);
      if (t.commit) t.commit();                // at once: the page may be closed the next moment
    } catch (e) {}
  }

  // --- The unit
  function start(how) {
    if (worker) worker.terminate();
    for (const w of waiting.values()) w.no(new TypeError("The unit restarts"));
    waiting.clear();
    const w = worker = new Worker(code);
    w.onmessage = e => {
      if (w !== worker) return;
      const m = e.data;
      if (m.files) save(m.files);
      else if (m.restart) start([m.restart]);
      else if (m.text !== undefined) console.log(m.text);
      else if (waiting.has(m.id)) {
        const r = waiting.get(m.id);
        if (m.taken) { if (r.taken) r.taken(m.taken); return; }
        waiting.delete(m.id);
        if (m.res) r.ok(m.res); else r.no(new TypeError("No answer"));
      }
    };
    w.onerror = e => { document.getElementById("msg").textContent = "The simulator stopped: " + e.message; };
    w.postMessage({start: how, files});
  }
  const ready = load().then(() => start([]));
  addEventListener("pagehide", () => worker && worker.postMessage({flush: true}));
  document.addEventListener("visibilitychange", () => { if (document.hidden && worker) worker.postMessage({flush: true}); });

  // --- fetch(), answered by the unit
  async function request(path, opt = {}, taken) {
    await ready;
    const q = new Response(opt.body ?? null), body = new Uint8Array(await q.arrayBuffer());
    const h = {"Host": "127.0.0.1:8080", ...(q.headers.get("content-type") ? {"Content-Type": q.headers.get("content-type")} : {}), ...opt.headers};
    if (opt.method === "POST") h["Content-Length"] = body.length;
    const head = new TextEncoder().encode((opt.method || "GET") + " " + path + " HTTP/1.1\r\n" + Object.entries(h).map(([k, v]) => k + ": " + v + "\r\n").join("") + "\r\n");
    const all = new Uint8Array(head.length + body.length);
    all.set(head); all.set(body, head.length);
    const n = ++id, size = all.length, res = await new Promise((ok, no) => { waiting.set(n, {ok, no, taken: taken && (t => taken(t, size))}); worker.postMessage({id: n, req: all}, [all.buffer]); });
    let e = 0;
    while (e < res.length && !(res[e] === 13 && res[e + 1] === 10 && res[e + 2] === 13 && res[e + 3] === 10)) e++;
    const lines = new TextDecoder().decode(res.subarray(0, e)).split("\r\n"), status = +lines[0].split(" ")[1];
    const heads = lines.slice(1).map(l => [l.slice(0, l.indexOf(":")), l.slice(l.indexOf(":") + 1).trim()]);
    const len = heads.find(x => x[0].toLowerCase() === "content-length"), data = res.subarray(e + 4);
    if (len && data.length < +len[1]) throw new TypeError("Cut off");       // as a browser does
    return new Response(status === 204 ? null : data, {status, headers: heads});
  }

  // --- The unit's web page in its frame: as it is, but its requests go to the unit above
  function inFrame() {
    const S = parent.SIM, real = window.fetch;
    window.fetch = (u, o) => String(u)[0] === "/" ? S.fetch(u, o) : real(u, o);
    window.XMLHttpRequest = class {
      constructor() { this.upload = {}; this.h = {}; this.status = 0; this.responseText = ""; }
      open(m, u) { this.m = m; this.u = u; }
      setRequestHeader(k, v) { this.h[k] = v; }
      send(body) {
        S.fetch(this.u, {method: this.m, headers: this.h, body}, (loaded, total) => this.upload.onprogress && this.upload.onprogress({lengthComputable: true, loaded, total}))
          .then(async r => { this.status = r.status; this.responseText = await r.text(); this.onload && this.onload(); }, () => this.onerror && this.onerror());
      }
    };
    const click = HTMLAnchorElement.prototype.click;               // a log file's Download
    HTMLAnchorElement.prototype.click = function () {
      const u = this.getAttribute("href");
      if (!u || u[0] !== "/") return click.call(this);
      S.fetch(u).then(async r => { if (!r.ok) return; this.href = URL.createObjectURL(await r.blob()); click.call(this); }, () => {});
    };
  }
  async function page(frame) {
    for (;;) {
      try {
        const r = await request("/web");
        if (r.ok) {
          const t = (await r.text()).replaceAll("location.reload()", "parent.SIM.page(frameElement)");
          frame.srcdoc = t.replace("<head>", () => "<head><script>(" + inFrame + ")()<\/script>");
          return;
        }
      } catch (e) {}
      await new Promise(r => setTimeout(r, 500));
    }
  }
  async function reset() {
    if (worker) worker.terminate();
    worker = null;
    save(Object.fromEntries(Object.keys(files).map(n => [n, null])));
    start([]);
  }
  return {fetch: request, page, reset, web: true};
})();
