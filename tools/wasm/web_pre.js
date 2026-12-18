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
  const made = new Set();
  const mkdirs = (p) => {
    let d = '';
    for (const part of p.split('/').slice(1, -1)) {
      d += '/' + part;
      if (made.has(d)) continue;
      made.add(d);
      try { FS.mkdir(d); } catch (e) { /* exists */ }
    }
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
  const CHUNK = 1 << 20;
  const disc = JSON.parse(get('/disc-list'));
  for (const [path, size] of disc) {
    const full = '/disc/' + path;
    mkdirs(full);
    const i = full.lastIndexOf('/');
    const url = '/disc/' + path.split('/').map(encodeURIComponent).join('/');
    const node = FS.createLazyFile(full.slice(0, i), full.slice(i + 1), url, true, false);
    // The size is in the list: emscripten's lazy file would ask the server for it with
    // a HEAD request the first time anything looks at it, one file at a time.
    node.contents.cacheLength = function () {
      this.setDataGetter((n) => {
        if (this.chunks[n] === undefined) this.chunks[n] = range(url, n * CHUNK, Math.min((n + 1) * CHUNK, size) - 1);
        return this.chunks[n];
      });
      this._length = size;
      this._chunkSize = CHUNK;
      this.lengthKnown = true;
    };
  }
  // Not the partition images: they are the emulated disk's raw devices, sparse on the
  // host and ~5.2 GB in all, and the runtime makes its own at start (kernel_path.c:
  // Partition0.img's partition table, the others sized to it). Only that table is read.
  const saves = JSON.parse(get('/saves-list')).filter((p) => !/^Partition\d\.img$/.test(p));
  for (const path of saves) {
    const full = '/saves/' + path;
    mkdirs(full);
    FS.writeFile(full, get('/saves/' + path.split('/').map(encodeURIComponent).join('/'), true));
  }
  try { FS.mkdir('/saves'); } catch (e) { /* exists */ }
  const q = new URLSearchParams(self.location.search);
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
    ...(q.get('enhance') === '0' ? {} : {
      DAH_GPU_RES_SCALE: q.get('scale') ?? '2', DAH_GPU_MSAA: q.get('msaa') ?? '4',
      DAH_GPU_ANISO: q.get('aniso') ?? '16', DAH_GPU_TRILINEAR: q.get('trilinear') ?? '1',
    }),
  });
  // ?env=K=V,K=V: further switches, as on a native command line (e.g. DAH_POSLOG=1)
  for (const kv of (q.get('env') || '').split(',').filter(Boolean)) {
    const i = kv.indexOf('=');
    if (i > 0) ENV[kv.slice(0, i)] = kv.slice(i + 1);
  }
  if (q.get('route')) {
    FS.mkdir('/routes');
    FS.writeFile('/routes/route.txt', get('/routes/' + encodeURIComponent(q.get('route')) + '.txt', true));
    ENV.DAH_ROUTE = '/routes/route.txt';
  }
  postMessage({ log: '[WEB] t=' + webT() + ' disc ' + disc.length + ' files, saves ' + saves.length + ' files' });
});
// The page reads and writes guest memory directly: hand it the shared memory and the
// pad block's address once the module is up.
Module.onRuntimeInitialized = () => {
  postMessage({ log: '[WEB] t=' + webT() + ' runtime initialised' });
  postMessage({ memory: wasmMemory, pad: Module._dah_web_pad_addr(), frame: Module._dah_web_frame_addr(), audio: Module._dah_web_audio_addr() });
};
