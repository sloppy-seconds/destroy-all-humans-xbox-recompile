// The browser build (tools/wasm_boot_build.sh, step 5): the module runs in a Worker the
// page creates (web/render/src/gameWorker.ts), which is the runtime's main thread; the
// game's own main runs in a pthread (PROXY_TO_PTHREAD), so this worker stays free to
// serve the filesystem the game's threads reach through it.
//
// Before main, from the dev server (web/render/vite.config.ts):
//   /disc-list      the player's disc as [path, size]: each file a lazy file under
//                   /disc, read by byte range only when the game reads it
//   /saves-list     the save directory (a scratch copy the server names): copied into
//                   /saves, which the game reads and writes in memory
//   ?route=<name>   an optional route (tools/routes), as DAH_ROUTE
//   ?env=K=V,...    further variables
// The variables are the headless node run's (tools/wasm_boot_run.sh).
// Only in the runtime's own worker: a pthread worker's messages go to emscripten's
// handler, which proxies their output here anyway.
// [WEB] t=... lines: seconds since this worker started, per startup stage.
const webT = () => (performance.now() / 1000).toFixed(1);
if (!ENVIRONMENT_IS_PTHREAD) {
  Module.print = (s) => postMessage({ log: String(s) });
  Module.printErr = (s) => postMessage({ log: String(s) });
  postMessage({ log: '[WEB] t=' + webT() + ' script running' });
  // The WebGL back end's frames (src/dah_gpu_webgl.c dwg_post_frame): its thread posts
  // {dahBitmap} to this worker, which hands the bitmap on to the page. Listened for
  // beside emscripten's own handler on each thread's Worker; it ignores a message with
  // no `cmd`.
  const BaseWorker = self.Worker;
  self.Worker = class extends BaseWorker {
    constructor(...a) {
      super(...a);
      this.addEventListener('message', (e) => {
        const d = e.data;
        if (d && d.dahBitmap) postMessage({ bitmap: d.dahBitmap, seq: d.seq }, [d.dahBitmap]);
      });
    }
  };
}
// Two ways to get the disc and the saves:
//   the dev server (web/render/vite.config.ts): /disc-list, /saves-list, ranges by sync XHR;
//   ?local=1, the static page (GitHub Pages; issue 056): the page posts {dahFiles} with the
//   player's own disc -- a folder's files, or one .iso read through its XDVDFS -- and
//   save files to import. Saves then live in this browser (IndexedDB, under /saves/UDATA
//   and /saves/TDATA), written back every 10 s; {dahExportSaves} posts them as a zip.
const webQ = new URLSearchParams(self.location.search);
const webLocal = webQ.get('local') === '1';
let webFiles = null, webFilesWaiting = null;
if (!ENVIRONMENT_IS_PTHREAD) {
  self.addEventListener('message', (e) => {
    const d = e.data;
    if (d && d.dahFiles) { webFiles = d.dahFiles; if (webFilesWaiting) webFilesWaiting(); }
    if (d && d.dahExportSaves) webExportSaves();
    if (d && d.dahExportTextures) webExportTextures();
  });
}
const CHUNK = 1 << 20;
const webMade = new Set();
function webMkdirs(p) {
  let d = '';
  for (const part of p.split('/').slice(1, -1)) {
    d += '/' + part;
    if (webMade.has(d)) continue;
    webMade.add(d);
    try { FS.mkdir(d); } catch (e) { /* exists */ }
  }
}
// A file the game reads lazily: `read(from, toInclusive)` gives the bytes, by the MB.
function webLazy(full, size, read) {
  webMkdirs(full);
  const i = full.lastIndexOf('/');
  const node = FS.createLazyFile(full.slice(0, i), full.slice(i + 1), 'about:blank', true, false);
  // The size is known: emscripten's lazy file would otherwise ask a server for it.
  node.contents.cacheLength = function () {
    this.setDataGetter((n) => {
      if (this.chunks[n] === undefined) this.chunks[n] = read(n * CHUNK, Math.min((n + 1) * CHUNK, size) - 1);
      return this.chunks[n];
    });
    this._length = size;
    this._chunkSize = CHUNK;
    this.lengthKnown = true;
  };
}
const webReader = () => (webReader.r ??= new FileReaderSync());
const webSlice = (file, from, toIncl) => new Uint8Array(webReader().readAsArrayBuffer(file.slice(from, toIncl + 1)));

// An Xbox disc image: XDVDFS, its volume descriptor at sector 32 of the game partition,
// which starts at 0 (an extracted "xiso") or further in (a full image: XGD1 at
// 0x18300000, XGD2 at 0xFD90000, XGD3 at 0x2080000). Directories are binary trees of
// entries: left and right subtree offsets (in 4-byte units), first sector, size,
// attributes (0x10 a directory), name length, name.
function webIsoFiles(iso) {
  const MAGIC = 'MICROSOFT*XBOX*MEDIA';
  let base = -1, rootSector = 0, rootSize = 0;
  for (const off of [0, 0x18300000, 0xFD90000, 0x2080000]) {
    if (off + 0x10000 + 2048 > iso.size) continue;
    const v = webSlice(iso, off + 0x10000, off + 0x10000 + 2047);
    if (String.fromCharCode(...v.subarray(0, 20)) !== MAGIC) continue;
    const dv = new DataView(v.buffer);
    base = off; rootSector = dv.getUint32(20, true); rootSize = dv.getUint32(24, true);
    break;
  }
  if (base < 0) throw new Error('not an Xbox disc image (no XDVDFS volume descriptor)');
  const out = [];
  const dir = (sector, size, prefix) => {
    if (!size) return;
    const t = webSlice(iso, base + sector * 2048, base + sector * 2048 + size - 1);
    const dv = new DataView(t.buffer);
    const seen = new Set();
    const walk = (o) => {
      if (o + 14 > size || seen.has(o)) return;
      seen.add(o);
      const left = dv.getUint16(o, true), right = dv.getUint16(o + 2, true);
      if (left === 0xFFFF && right === 0xFFFF && dv.getUint32(o + 4, true) === 0xFFFFFFFF) return;
      const sec = dv.getUint32(o + 4, true), len = dv.getUint32(o + 8, true);
      const attr = t[o + 12], nlen = t[o + 13];
      const name = String.fromCharCode(...t.subarray(o + 14, o + 14 + nlen));
      if (left && left !== 0xFFFF) walk(left * 4);
      if (attr & 0x10) dir(sec, len, prefix + name + '/');
      else out.push([prefix + name, len, base + sec * 2048]);
      if (right && right !== 0xFFFF) walk(right * 4);
    };
    walk(0);
  };
  dir(rootSector, rootSize, '');
  return out;
}

// The saves this browser keeps, as one zip (stored, no compression) for the page.
function webCrc32(b) {
  let t = webCrc32.t;
  if (!t) {
    t = webCrc32.t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  }
  let c = 0xFFFFFFFF;
  for (let i = 0; i < b.length; i++) c = t[(c ^ b[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
function webZip(entries) {
  const parts = [], central = [];
  let at = 0;
  const enc = new TextEncoder();
  for (const [name, data] of entries) {
    const n = enc.encode(name), crc = webCrc32(data);
    const h = new DataView(new ArrayBuffer(30));
    h.setUint32(0, 0x04034b50, true); h.setUint16(4, 20, true); h.setUint32(14, crc, true);
    h.setUint32(18, data.length, true); h.setUint32(22, data.length, true); h.setUint16(26, n.length, true);
    const c = new DataView(new ArrayBuffer(46));
    c.setUint32(0, 0x02014b50, true); c.setUint16(4, 20, true); c.setUint16(6, 20, true); c.setUint32(16, crc, true);
    c.setUint32(20, data.length, true); c.setUint32(24, data.length, true); c.setUint16(28, n.length, true);
    c.setUint32(42, at, true);
    parts.push(new Uint8Array(h.buffer), n, data);
    central.push(new Uint8Array(c.buffer), n);
    at += 30 + n.length + data.length;
  }
  const size = central.reduce((a, b) => a + b.length, 0);
  const e = new DataView(new ArrayBuffer(22));
  e.setUint32(0, 0x06054b50, true); e.setUint16(8, entries.length, true); e.setUint16(10, entries.length, true);
  e.setUint32(12, size, true); e.setUint32(16, at, true);
  return new Blob([...parts, ...central, new Uint8Array(e.buffer)], { type: 'application/zip' });
}
function webSaveFiles() {
  const out = [];
  const walk = (d, rel) => {
    let names = [];
    try { names = FS.readdir(d); } catch (e) { return; }
    for (const n of names) {
      if (n === '.' || n === '..') continue;
      const st = FS.stat(d + '/' + n);
      if (FS.isDir(st.mode)) walk(d + '/' + n, rel + n + '/');
      else out.push([rel + n, FS.readFile(d + '/' + n)]);
    }
  };
  walk('/saves/UDATA', 'UDATA/');
  walk('/saves/TDATA', 'TDATA/');
  return out;
}
// The textures DAH_TEX_DUMP wrote (src/dah_gpu_webgl.c tex_dump: /texdump/<name>_<w>x<h>.rgba)
// as <name>.png in one zip: the names a texture pack uses.
async function webExportTextures() {
  let names = [];
  try { names = FS.readdir('/texdump').filter((n) => n.endsWith('.rgba')); } catch (e) { /* none */ }
  const out = [];
  for (const n of names) {
    const m = /^([0-9a-f]{16})_(\d+)x(\d+)\.rgba$/.exec(n);
    if (!m) continue;
    const w = +m[2], h = +m[3];
    const px = new Uint8ClampedArray(FS.readFile('/texdump/' + n));
    if (px.length !== w * h * 4) continue;
    const cv = new OffscreenCanvas(w, h);
    cv.getContext('2d').putImageData(new ImageData(px, w, h), 0, 0);
    const png = new Uint8Array(await (await cv.convertToBlob({ type: 'image/png' })).arrayBuffer());
    out.push([m[1] + '.png', png]);
  }
  postMessage({ texZip: webZip(out), count: out.length });
}
function webExportSaves() {
  const files = webSaveFiles();
  postMessage({ savesZip: webZip(files), count: files.length });
}

Module.preRun = Module.preRun || [];
Module.preRun.push(() => {
  postMessage({ log: '[WEB] t=' + webT() + ' preRun (the module is compiled and instantiated)' });
  const get = (url, binary) => {
    const x = new XMLHttpRequest();
    x.open('GET', url, false);
    if (binary) x.responseType = 'arraybuffer';
    x.send();
    if (x.status !== 200) throw new Error(url + ': HTTP ' + x.status);
    return binary ? new Uint8Array(x.response) : x.responseText;
  };
  // A byte range of a disc file, by synchronous XHR (this is a worker).
  const range = (url, from, to) => {
    const x = new XMLHttpRequest();
    x.open('GET', url, false);
    x.setRequestHeader('Range', 'bytes=' + from + '-' + to);
    x.responseType = 'arraybuffer';
    x.send();
    if (x.status !== 206 && x.status !== 200) throw new Error(url + ': HTTP ' + x.status);
    return new Uint8Array(x.response);
  };
  try { FS.mkdir('/saves'); } catch (e) { /* exists */ }
  if (!webLocal) {
    const disc = JSON.parse(get('/disc-list'));
    for (const [path, size] of disc) {
      const url = '/disc/' + path.split('/').map(encodeURIComponent).join('/');
      webLazy('/disc/' + path, size, (a, b) => range(url, a, b));
    }
    // Not the partition images: they are the emulated disk's raw devices, sparse on the
    // host and ~5.2 GB in all, and the runtime makes its own at start (kernel_path.c:
    // Partition0.img's partition table, the others sized to it). Only that table is read.
    const saves = JSON.parse(get('/saves-list')).filter((p) => !/^Partition\d\.img$/.test(p));
    for (const path of saves) {
      const full = '/saves/' + path;
      webMkdirs(full);
      FS.writeFile(full, get('/saves/' + path.split('/').map(encodeURIComponent).join('/'), true));
    }
    postMessage({ log: '[WEB] t=' + webT() + ' disc ' + disc.length + ' files, saves ' + saves.length + ' files' });
  } else {
    // The player's own files, from the page; the saves this browser kept, from IndexedDB.
    addRunDependency('dah-local');
    const go = () => {
      webFilesWaiting = null;
      const f = webFiles;
      let n = 0;
      if (f.iso) {
        for (const [path, size, at] of webIsoFiles(f.iso)) {
          webLazy('/disc/' + path, size, (a, b) => webSlice(f.iso, at + a, at + b));
          n++;
        }
      } else {
        for (const [path, file] of f.disc) {
          webLazy('/disc/' + path, file.size, (a, b) => webSlice(file, a, b));
          n++;
        }
      }
      postMessage({ log: '[WEB] t=' + webT() + ' disc: ' + n + ' files' + (f.iso ? ' in ' + f.iso.name : '') });
      // a texture pack, decoded by the page: /texpack/<name>.rgba, u32 width, u32 height, RGBA
      if (f.pack && f.pack.length) {
        FS.mkdir('/texpack');
        for (const [name, w, h, px] of f.pack) {
          const b = new Uint8Array(8 + px.length);
          new DataView(b.buffer).setUint32(0, w, true);
          new DataView(b.buffer).setUint32(4, h, true);
          b.set(px, 8);
          FS.writeFile('/texpack/' + name + '.rgba', b);
        }
        postMessage({ log: '[WEB] texture pack: ' + f.pack.length + ' replacements' });
      }
      for (const d of ['/saves/UDATA', '/saves/TDATA']) {
        try { FS.mkdir(d); } catch (e) { /* exists */ }
        FS.mount(IDBFS, {}, d);
      }
      FS.syncfs(true, (err) => {
        if (err) postMessage({ log: '[WEB] saves: IndexedDB not read: ' + err });
        const kept = webSaveFiles().length;
        for (const [path, file] of f.saves || []) {
          webMkdirs('/saves/' + path);
          FS.writeFile('/saves/' + path, webSlice(file, 0, file.size - 1));
        }
        postMessage({ log: '[WEB] saves: ' + kept + ' files kept in this browser' +
          (f.saves && f.saves.length ? ', ' + f.saves.length + ' imported' : '') });
        const persist = () => FS.syncfs(false, (e) => { if (e) postMessage({ log: '[WEB] saves not written: ' + e }); });
        persist();
        setInterval(persist, 10000);
        removeRunDependency('dah-local');
      });
    };
    if (webFiles) go(); else webFilesWaiting = go;
  }
  const q = webQ;
  const draw = q.get('draw') ?? 'gl';
  Object.assign(ENV, {
    RECOMP_HEADLESS: '1', DAH_GPU_NOWIN: '1', RECOMP_MISSING_FILES: '1', DAH_INTRO: '0',
    DAH_GAME_DISC: '/disc', DAH_SAVE_DIR: '/saves',
    // ?draw=gl (default) WebGL2 (src/dah_gpu_webgl.c), cpu the CPU rasteriser, 0 nothing
    DAH_WASM_WEBGL: draw === 'gl' ? '1' : '0', DAH_WASM_NODRAW: draw === '0' ? '1' : '0',
    // the console's "widescreen TV" setting, on as in tools/play.sh: the game then renders
    // anamorphic 16:9 into its 640x480 frame and the page stretches it (?widescreen=0: 4:3)
    RECOMP_VIDEO_WIDESCREEN: q.get('widescreen') === '0' ? '0' : '1',
    // The picture (src/dah_gpu_webgl.c; docs/graphics-improvement-plan.md): on as
    // tools/play.sh has them, each its own query value; ?enhance=0 turns them all off
    // (the game's own 640x480, level-0 textures, as the console drew it).
    // ?present=0: the frame goes through guest memory and the page's 2D canvas instead.
    DAH_WEBGL_PRESENT: q.get('present') ?? '1',
    // ?texdump=1: every texture kept for F4's zip (a texture pack's names and originals)
    DAH_TEX_DUMP: q.get('texdump') === '1' ? '1' : '0',
    ...(q.get('enhance') === '0' ? {} : {
      DAH_GPU_RES_SCALE: q.get('scale') ?? '2', DAH_GPU_MSAA: q.get('msaa') ?? '4',
      DAH_GPU_ANISO: q.get('aniso') ?? '16', DAH_GPU_TRILINEAR: q.get('trilinear') ?? '1',
      // past play.sh: alpha to coverage (cut-out edges under MSAA); FXAA off and CAS 0.4,
      // play.sh's own choice for its present pass
      DAH_GPU_A2C: q.get('a2c') ?? '1', DAH_GPU_FXAA: q.get('fxaa') ?? '0', DAH_GPU_CAS: q.get('cas') ?? '0.4',
    }),
  });
  // ?env=K=V,K=V: further switches, as on a native command line (e.g. DAH_POSLOG=1)
  for (const kv of (q.get('env') || '').split(',').filter(Boolean)) {
    const i = kv.indexOf('=');
    if (i > 0) ENV[kv.slice(0, i)] = kv.slice(i + 1);
  }
  // a route: the dev server's tools/routes, or (static page) a routes/ folder beside the
  // page, which the published build does not have -- for local tests of it only
  if (q.get('route')) {
    FS.mkdir('/routes');
    const at = webLocal ? new URL('../routes/', self.location.href).href : '/routes/';
    FS.writeFile('/routes/route.txt', get(at + encodeURIComponent(q.get('route')) + '.txt', true));
    ENV.DAH_ROUTE = '/routes/route.txt';
  }
});
// The page reads and writes guest memory directly: hand it the shared memory and the
// pad block's address once the module is up.
Module.onRuntimeInitialized = () => {
  postMessage({ log: '[WEB] t=' + webT() + ' runtime initialised' });
  postMessage({ memory: wasmMemory, pad: Module._dah_web_pad_addr(), frame: Module._dah_web_frame_addr(), audio: Module._dah_web_audio_addr() });
};
