// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// Around the compiled firmware, in a background thread of the page (or of Node: test/web_bridge.js).
// In:  {start: ["--on"], files: {path: bytes}, every: ms}, {id, req: bytes}, {flush: true}
// Out: {id, res: bytes | null}, {id, taken: n}, {files: {path: bytes | null}}, {restart: how}, {text}
var simStart = null, simReady = false, simKnown = {}, simEarly = [];
var Module = {
  noInitialRun: true,
  onRuntimeInitialized() { simReady = true; simGo(); },
  print: t => postMessage({text: t}), printErr: t => postMessage({text: t}),
};
function simGo() {
  if (!simReady || !simStart) return;
  for (const d of ["/data", "/data/sd", "/data/cores3"]) FS.mkdir(d);
  for (const f in simStart.files) FS.writeFile("/data/" + f, simStart.files[f]);
  simChanges();                                    // what came in is known already
  setInterval(() => simSave(), simStart.every || 2000);
  for (const m of simEarly.splice(0)) simAsk(m);
  callMain(["--data", "/data"].concat(simStart.start));
}
// Files changed since the last call; soon: the big ones (firmware, a long log) can wait for the next full one.
function simChanges(soon) {
  const now = {}, out = {};
  let any = false;
  for (const d of ["", "sd/", "cores3/"]) for (const n of FS.readdir("/data/" + d)) {
    const s = FS.stat("/data/" + d + n);
    if (!FS.isFile(s.mode) || n.endsWith("tmp")) continue;
    now[d + n] = +s.mtime + "/" + s.size;
    if (soon && s.size > 100000) { now[d + n] = simKnown[d + n]; continue; }
    if (now[d + n] !== simKnown[d + n]) { out[d + n] = FS.readFile("/data/" + d + n); any = true; }
  }
  for (const f in simKnown) if (!(f in now)) { out[f] = null; any = true; }
  simKnown = now;
  return any ? out : null;
}
function simAsk(m) {
  const p = _malloc(m.req.length);
  HEAPU8.set(m.req, p);
  _simRequest(m.id, p, m.req.length);
  _free(p);
}
function simSave(soon) { const f = simChanges(soon); if (f) postMessage({files: f}); }
// What a request changed is on its way to the browser's storage before the answer.
function simReply(id, p, n) { simSave(true); postMessage({id, res: n ? HEAPU8.slice(p, p + n) : null}); }
function simTaken(id, n) { postMessage({id, taken: n}); }
function simRestart(how) { simSave(); postMessage({restart: how}); }
onmessage = e => {
  const m = e.data;
  if (m.start) { simStart = m; simGo(); }
  else if (!simReady || !simStart) { if (m.req) simEarly.push(m); }
  else if (m.flush) simSave();
  else if (m.req) simAsk(m);
};
