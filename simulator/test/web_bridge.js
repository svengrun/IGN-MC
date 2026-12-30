// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

// The browser version's firmware (core.js) behind the Mac version's command line and port, so sim_test.py can test
// it: a Node thread in place of the page's, a folder in place of the browser's storage.
//   node web_bridge.js core.js --data DIR --window FILE --port N
const fs = require("fs"), net = require("net"), path = require("path"), {Worker} = require("worker_threads");
const arg = n => process.argv[process.argv.indexOf("--" + n) + 1];
const core = path.resolve(process.argv[2]), dir = arg("data");
const glue = `const {parentPort} = require("worker_threads"); globalThis.postMessage = (m, t) => parentPort.postMessage(m, t);
parentPort.on("message", data => globalThis.onmessage({data})); globalThis.self = globalThis;
(0, eval)(require("fs").readFileSync(${JSON.stringify(core)}, "utf8"));`;
const files = {}, waiting = new Map();
let worker = null, id = 0;

function start(how) {
  if (worker) worker.terminate();
  for (const s of waiting.values()) s.destroy();
  waiting.clear();
  const w = worker = new Worker(glue, {eval: true});
  w.on("message", m => {
    if (w !== worker) return;
    if (m.files) for (const f in m.files) {
      const to = path.join(dir, f);
      if (!m.files[f]) { delete files[f]; fs.rmSync(to, {force: true}); continue; }
      files[f] = m.files[f];
      fs.mkdirSync(path.dirname(to), {recursive: true});
      fs.writeFileSync(to, m.files[f]);
    } else if (m.restart) start([m.restart]);
    else if (m.text !== undefined) console.log(m.text);
    else if (m.taken === undefined && waiting.has(m.id)) {
      const s = waiting.get(m.id);
      waiting.delete(m.id);
      if (m.res) s.end(m.res); else s.destroy();
    }
  });
  w.on("error", e => { console.error("Sanitizer or crash:", e); process.exit(1); });
  w.postMessage({start: how, files, every: 200});
}

net.createServer(s => {
  let all = Buffer.alloc(0), sent = false;
  s.on("error", () => {});
  s.on("data", d => {
    if (sent) return;
    all = Buffer.concat([all, d]);
    const h = all.indexOf("\r\n\r\n");
    if (h < 0) return;
    const n = /\r\ncontent-length: *(\d+)/i.exec(all.toString("latin1", 0, h + 2));
    if (all.length < h + 4 + (n ? +n[1] : 0)) return;
    sent = true;
    waiting.set(++id, s);
    const head = all.toString("latin1", 0, h).replace(/^(host: *(?:127\.0\.0\.1|localhost)):\d+/im, "$1:8080");   // the port it knows
    all = Buffer.concat([Buffer.from(head, "latin1"), all.subarray(h)]);
    worker.postMessage({id, req: new Uint8Array(all)});
  });
}).listen(+arg("port"), "127.0.0.1", () => start([]));
process.on("SIGTERM", () => process.exit(0));
