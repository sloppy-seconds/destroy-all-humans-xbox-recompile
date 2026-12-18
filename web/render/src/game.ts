// The game itself (src/wasmGame.ts): the whole recompiled game in wasm, in a worker,
// its own frames on the page and the page's keyboard or controller as its pad. The
// picture is the game's: each flip, the surface it finished is copied from the shared
// guest memory to the canvas. The frames are drawn with WebGL2 in the worker
// (src/dah_gpu_webgl.c, issue 055); ?draw=cpu uses the CPU rasteriser instead.
//
// Query: ?route=<name> plays tools/routes/<name>.txt and then hands over the pad
// (?keys=0: never); ?env=K=V,... more variables for the game; ?draw=gl|cpu|0 (0:
// nothing drawn, full speed, black screen); ?report=1 sends the log and a state line every 0.25 s to
// the dev server's /log (DAH_PAGE_LOG). F2 shows the log.
import { WasmGame, type GameFrame, type LocalFiles } from "./wasmGame.ts";
import { AudioOut } from "./audioOut.ts";
import { KeyboardPad, gamepadState, gamepadName, mergePads } from "./pad.ts";

const q = new URLSearchParams(location.search);
const report = q.get("report") === "1";
const stateEl = document.getElementById("state")!;
const logEl = document.getElementById("log")!;
const canvas = document.getElementById("screen") as HTMLCanvasElement;
// With WebGL drawing (the default) the frame comes straight from the GPU as a bitmap;
// ?present=0 sends it through guest memory and a 2D canvas, as the CPU rasteriser's always is.
const gpuPresent = (q.get("draw") ?? "gl") === "gl" && q.get("present") !== "0";
const ctx = gpuPresent ? null : canvas.getContext("2d")!;
const bctx = gpuPresent ? canvas.getContext("bitmaprenderer")! : null;
const pending: string[] = [];
const log = (s: string) => {
  logEl.textContent += s + "\n";
  if (logEl.textContent!.length > 200_000) logEl.textContent = logEl.textContent!.slice(-100_000);
  logEl.scrollTop = logEl.scrollHeight;
  if (report) pending.push(s);
};
if (report) setInterval(() => {
  if (pending.length) fetch("/log", { method: "POST", body: pending.splice(0).join("\n") });
}, 1000);
addEventListener("keydown", (e) => {
  if (e.code === "F2") { document.body.classList.toggle("showlog"); e.preventDefault(); }
  // F3: the saves this browser keeps, as a zip (the static page; the dev server's are a scratch copy)
  if (e.code === "F3" && game) { game.exportSaves(); e.preventDefault(); }
  // F4: with ?texdump=1, every texture seen so far as <name>.png (a texture pack's names)
  if (e.code === "F4" && game) { game.exportTextures(); e.preventDefault(); }
});

const route = q.get("route") ?? "";
const draw = q.get("draw") ?? "gl";
// the console's widescreen setting (?widescreen=0: a 4:3 TV): the game draws 16:9 squeezed
// into 640x480, and the canvas is shaped 16:9 to stretch it back, as a widescreen TV does
const widescreen = q.get("widescreen") !== "0";
if (widescreen) document.body.classList.add("widescreen");
// the picture switches (tools/wasm/web_pre.js), passed on as given
const picture: Record<string, string> = {};
for (const k of ["present", "enhance", "scale", "msaa", "aniso", "trilinear", "a2c", "fxaa", "cas", "texdump"]) { const v = q.get(k); if (v !== null) picture[k] = v; }
let game: WasmGame | null = null;
// frames from the GPU (launch): shown as they come, the compositor takes the latest at its vsync
let gpuSize = "";
function launch(files?: LocalFiles): void {
  game = WasmGame.start(route, { keys: q.get("keys") !== "0", env: q.get("env") ?? "", draw, widescreen, picture, files });
  if (!game) { log("[PAGE] the game cannot run here: the page is not cross-origin isolated (needs HTTPS or localhost)"); return; }
  game.onLog = log;
  if (bctx) game.onBitmap = (b, seq) => {
    if (report && shotSeq.has(seq)) {
      shadowCv.width = b.width; shadowCv.height = b.height;
      shadowCtx.drawImage(b, 0, 0);
      pending.push(`[SHOTSEQ] seq=${seq} gl ${shadowCv.toDataURL("image/png")}`);
    }
    gpuSize = `${b.width}x${b.height}`;
    bctx.transferFromImageBitmap(b);
    shown++;
    flips.push(performance.now());
  };
  game.onSavesZip = (zip, count) => { download(zip, "destroy-all-humans-saves.zip"); log(`[PAGE] saves downloaded: ${count} files`); };
  game.onTexZip = (zip, count) => { download(zip, "destroy-all-humans-textures.zip"); log(`[PAGE] textures downloaded: ${count} PNGs`); };
}

function download(blob: Blob, name: string): void {
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob);
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 10_000);
}
// A texture pack: a folder of <name>.png (names from ?texdump=1's zip), decoded here.
let packFiles: File[] = [];
async function decodePack(files: File[]): Promise<[string, number, number, Uint8Array][]> {
  const out: [string, number, number, Uint8Array][] = [];
  for (const f of files) {
    const b = await createImageBitmap(f);
    const cv = new OffscreenCanvas(b.width, b.height);
    const c = cv.getContext("2d")!;
    c.drawImage(b, 0, 0);
    out.push([f.name.slice(0, 16).toLowerCase(), b.width, b.height, new Uint8Array(c.getImageData(0, 0, b.width, b.height).data.buffer)]);
    b.close();
  }
  return out;
}

// Where the disc comes from: the dev server when it serves one (web/render/vite.config.ts
// DAH_DISC), else the player's own, chosen on the page (the static build, issue 056).
const pick = document.getElementById("pick")!;
let chosen: LocalFiles = {};
const below = (f: File) => f.webkitRelativePath.split("/").slice(1).join("/");
function savePath(f: File): string {
  // a folder holding UDATA/TDATA, the title's 54510026 folder, or one save's own folder
  const parts = f.webkitRelativePath.split("/");
  const at = parts.findIndex((p) => /^(UDATA|TDATA)$/i.test(p));
  if (at >= 0) return [parts[at].toUpperCase(), ...parts.slice(at + 1)].join("/");
  const t = parts.indexOf("54510026");
  if (t >= 0) return ["UDATA", ...parts.slice(t)].join("/");
  return ["UDATA", "54510026", ...parts].join("/");
}
function pickState(): void {
  const d = chosen.iso ? chosen.iso.name : chosen.disc ? `${chosen.disc.length} files` : "none yet";
  const xbe = chosen.iso || chosen.disc?.some(([p]) => /^default\.xbe$/i.test(p));
  document.getElementById("pick-disc")!.textContent = `Disc: ${d}` +
    (chosen.disc && !xbe ? " (no default.xbe at the top of that folder: is it the disc?)" : "");
  document.getElementById("pick-saves")!.textContent = chosen.saves ? `Saves to import: ${chosen.saves.length} files` : "";
  (document.getElementById("pick-go") as HTMLButtonElement).disabled = !xbe;
}
(document.getElementById("in-disc") as HTMLInputElement).onchange = (e) => {
  const files = [...((e.target as HTMLInputElement).files ?? [])];
  chosen = { ...chosen, disc: files.map((f) => [below(f), f] as [string, File]), iso: undefined };
  pickState();
};
(document.getElementById("in-iso") as HTMLInputElement).onchange = (e) => {
  const f = (e.target as HTMLInputElement).files?.[0];
  if (f) chosen = { ...chosen, iso: f, disc: undefined };
  pickState();
};
(document.getElementById("in-saves") as HTMLInputElement).onchange = (e) => {
  // only the save folders: a whole emulated drive has partition images of gigabytes
  let files = [...((e.target as HTMLInputElement).files ?? [])].filter((f) => !/\.img$/i.test(f.name));
  if (files.some((f) => /(^|\/)(UDATA|TDATA)\//i.test(f.webkitRelativePath)))
    files = files.filter((f) => /(^|\/)(UDATA|TDATA)\//i.test(f.webkitRelativePath));
  chosen = { ...chosen, saves: files.map((f) => [savePath(f), f] as [string, File]) };
  pickState();
};
(document.getElementById("in-pack") as HTMLInputElement).onchange = (e) => {
  packFiles = [...((e.target as HTMLInputElement).files ?? [])].filter((f) => /^[0-9a-f]{16}\.png$/i.test(f.name));
  document.getElementById("pick-pack")!.textContent = `Texture pack: ${packFiles.length} replacements`;
};
document.getElementById("pick-go")!.onclick = async () => {
  if (packFiles.length) {
    document.getElementById("pick-pack")!.textContent = `Texture pack: decoding ${packFiles.length} PNGs…`;
    chosen = { ...chosen, pack: await decodePack(packFiles) };
  }
  document.body.classList.remove("picking");
  launch(chosen);
};
void fetch("disc-config").then((r) => (r.ok ? r.json() : null)).catch(() => null).then((c) => {
  if (c?.served) launch();
  else { document.body.classList.add("picking"); pickState(); }
});
const pad = new KeyboardPad();
// the game's sound (?sound=0: none); starts on the first click or key press
const sound = q.get("sound") === "0" ? null : new AudioOut();
let soundStarted = false;
let soundPeak = 0, soundAt = 0, soundText = "";
function soundLine(): string {
  if (!sound || sound.state !== "playing") return "";
  const now = performance.now();
  const st = sound.stats();
  soundPeak = Math.max(soundPeak, st.peak);
  if (now - soundAt > 1000) {   // the loudest sample over about a second
    soundAt = now;
    soundText = ` (${st.underruns} gaps, ${st.resyncs} skips, ${(st.played / 48000).toFixed(0)} s played, peak ${soundPeak.toFixed(2)})`;
    soundPeak = 0;
  }
  return soundText;
}
// ?report=1&capture=<t>,<secs>: record what is played from t s after load and post it to
// the log as "[WAV] t=<t> <base64 of s16 stereo 48 kHz>"
const capture = (q.get("capture") ?? "").split(",").map(Number);
if (report && sound && capture.length === 2 && capture.every((v) => v > 0)) {
  sound.onCapture = (pcm) => {
    const b = new Uint8Array(pcm.buffer, pcm.byteOffset, pcm.byteLength);
    let bin = "";
    for (let i = 0; i < b.length; i += 0x8000) bin += String.fromCharCode(...b.subarray(i, i + 0x8000));
    pending.push(`[WAV] t=${capture[0]} ${btoa(bin)}`);
  };
  setTimeout(() => sound.capture(capture[1]), capture[0] * 1000);
}

// the last frame shown, and the frame rate over the last second
let shown = 0;
let mainImage: ImageData | null = null;
// RECOMP_PB_SHADOW_CPU=1 with ?shotseq: the CPU rasteriser also draws every frame into
// guest memory, so at each listed seq the page keeps both pictures of that one flip:
// "[SHOTSEQ] seq=n gl" (the GPU's bitmap) and "seq=n cpu" (guest memory)
const shadowCv = document.createElement("canvas");
const shadowCtx = shadowCv.getContext("2d")!;
const shotCpuDone = new Set<number>();
const flips: number[] = [];

/** copy the finished surface to the canvas: X8R8G8B8 is B G R X in memory, R5G6B5 is
 *  little-endian 16-bit; with `aa` 2 every other row is shown (the display's own
 *  downsample is a filter; rows are what the CPU path's window took, fb_present_sdl.c) */
function present(f: GameFrame, mem: DataView, into = ctx): void {
  const rows = Math.floor(f.h / Math.max(1, f.aa));
  if (!f.w || !rows || (f.bpp !== 4 && f.bpp !== 2)) return;
  if (!into) return;
  const cv = into.canvas as HTMLCanvasElement;
  if (cv.width !== f.w || cv.height !== rows) { cv.width = f.w; cv.height = rows; if (into === ctx) mainImage = null; }
  const image = into === ctx ? (mainImage ??= into.createImageData(f.w, rows)) : into.createImageData(f.w, rows);
  const px = image.data;
  const src = new Uint8Array(mem.buffer);
  for (let y = 0; y < rows; y++) {
    let s = f.va + (f.y + y * Math.max(1, f.aa)) * f.pitch + f.x * f.bpp;
    let d = y * f.w * 4;
    if (f.bpp === 4) {
      for (let x = 0; x < f.w; x++, s += 4, d += 4) {
        px[d] = src[s + 2]; px[d + 1] = src[s + 1]; px[d + 2] = src[s]; px[d + 3] = 255;
      }
    } else {
      for (let x = 0; x < f.w; x++, s += 2, d += 4) {
        const v = src[s] | (src[s + 1] << 8);
        px[d] = ((v >> 11) & 0x1f) << 3; px[d + 1] = ((v >> 5) & 0x3f) << 2; px[d + 2] = (v & 0x1f) << 3; px[d + 3] = 255;
      }
    }
  }
  into.putImageData(image, 0, 0);
  // ?report=1&shotseq=a,b,...: the frames with those seq values, exactly, for comparing
  // the WebGL and CPU paths flip by flip (tools/wasm/frame_compare.py)
  if (report && into === ctx && shotSeq.has(f.seq)) pending.push(`[SHOTSEQ] seq=${f.seq} ${canvas.toDataURL("image/png")}`);
}
const shotSeq = new Set((q.get("shotseq") ?? "").split(",").filter(Boolean).map(Number));

// ?report=1 STATE lines carry "seq <n>": the frame block's seqlock, two per game flip, so the
// game's own flip rate is the seq difference / 2 over the time difference.
// ?report=1 also sends the canvas every 10 s as a PNG ("[SHOT] t=<s> data:..."), so a
// headless check can see the picture
if (report) setInterval(() => { if (shown) pending.push(`[SHOT] t=${(performance.now() / 1000).toFixed(0)} ${canvas.toDataURL("image/png")}`); }, 10_000);


let lastReport = 0;
function frame(t: number): void {
  if (game) {
    game.pad(mergePads(pad.state(), gamepadState()));
    const a = game.audio;
    if (sound && a && !soundStarted) { soundStarted = true; void sound.start(a.buffer, a.at); }
    const f = game.frame();
    const mem = game.memory;
    if (gpuPresent && report && f && mem && shotSeq.has(f.seq) && !shotCpuDone.has(f.seq)) {
      shotCpuDone.add(f.seq);
      present(f, mem, shadowCtx);
      pending.push(`[SHOTSEQ] seq=${f.seq} cpu ${shadowCv.toDataURL("image/png")}`);
    }
    if (!gpuPresent && f && mem && f.seq !== shown) {
      shown = f.seq;
      flips.push(t);
      present(f, mem);
    }
    while (flips.length && flips[0] < t - 1000) flips.shift();
    const p = game.position();
    const line = `${flips.length} fps` + (f ? ` · ${f.w}x${f.h}${f.aa > 1 ? " (2 rows per row)" : ""}${gpuSize ? ` shown at ${gpuSize}` : ""}` : " · waiting for the first frame") +
      (p ? ` · Crypto ${p.map((v) => v.toFixed(2)).join(" ")}` : "") + ` · pad: ${gamepadName()}` +
      (sound ? ` · sound: ${sound.state}${soundLine()}` : "");
    stateEl.textContent = line;
    if (report && t - lastReport > 250) { lastReport = t; pending.push(`[STATE] t=${(t / 1000).toFixed(1)} seq ${f?.seq ?? 0} ${line}`); }
  }
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
