// Plays one of the disc's movies on a canvas: decoded in a worker (movie-worker.ts),
// the picture converted from YUV in WebGL2, the sound through Web Audio. The audio is
// the clock when the AudioContext is running; otherwise the page's clock and no sound.
import type { MovieFrame, MovieInfo } from "./movie-decode.ts";

export type MovieEnd = "ended" | "skipped";

/** frames decoded ahead of the one on screen (~430 KB each at 640x448) */
const AHEAD = 30;
/** frames buffered before playback starts */
const PREROLL = 12;

const VS = `#version 300 es
out vec2 uv;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  uv = vec2(p.x, 1.0 - p.y);   // one triangle past the corners: texture 0..1 across the screen
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}`;

// BT.601, studio range (16-235 luma, 16-240 chroma): FFmpeg reports color_range=tv
const FS = `#version 300 es
precision mediump float;
in vec2 uv;
uniform sampler2D ty, tu, tv;
out vec4 o;
void main() {
  float y = (texture(ty, uv).r - 16.0 / 255.0) * (255.0 / 219.0);
  float u = (texture(tu, uv).r - 128.0 / 255.0) * (255.0 / 224.0);
  float v = (texture(tv, uv).r - 128.0 / 255.0) * (255.0 / 224.0);
  o = vec4(clamp(vec3(y + 1.402 * v, y - 0.344136 * u - 0.714136 * v, y + 1.772 * u), 0.0, 1.0), 1.0);
}`;

class YuvView {
  private gl: WebGL2RenderingContext;
  private tex: WebGLTexture[] = [];
  private canvas: HTMLCanvasElement;
  private w: number;
  private h: number;
  constructor(canvas: HTMLCanvasElement, w: number, h: number) {
    this.canvas = canvas;
    this.w = w;
    this.h = h;
    const gl = canvas.getContext("webgl2");
    if (!gl) throw new Error("no WebGL2");
    this.gl = gl;
    const sh = (type: number, src: string) => {
      const s = gl.createShader(type)!;
      gl.shaderSource(s, src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) ?? "shader");
      return s;
    };
    const prog = gl.createProgram()!;
    gl.attachShader(prog, sh(gl.VERTEX_SHADER, VS));
    gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, FS));
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(prog) ?? "link");
    gl.useProgram(prog);
    gl.bindVertexArray(gl.createVertexArray());
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    ["ty", "tu", "tv"].forEach((name, i) => {
      const t = gl.createTexture()!;
      gl.activeTexture(gl.TEXTURE0 + i);
      gl.bindTexture(gl.TEXTURE_2D, t);
      const pw = i ? w >>> 1 : w, ph = i ? h >>> 1 : h;
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.R8, pw, ph, 0, gl.RED, gl.UNSIGNED_BYTE, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.uniform1i(gl.getUniformLocation(prog, name), i);
      this.tex.push(t);
    });
  }

  show(yuv: Uint8Array) {
    const { gl, w, h } = this;
    if (yuv.length === 0) return;
    const cw = w >>> 1, ch = h >>> 1;
    const planes = [yuv.subarray(0, w * h), yuv.subarray(w * h, w * h + cw * ch), yuv.subarray(w * h + cw * ch, w * h + 2 * cw * ch)];
    planes.forEach((p, i) => {
      gl.activeTexture(gl.TEXTURE0 + i);
      gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, i ? cw : w, i ? ch : h, gl.RED, gl.UNSIGNED_BYTE, p);
    });
    this.draw();
  }

  /** fit the picture in the canvas, keeping its shape */
  draw() {
    const { gl, canvas, w, h } = this;
    const dpr = globalThis.devicePixelRatio || 1;
    const cw = Math.round(canvas.clientWidth * dpr), chh = Math.round(canvas.clientHeight * dpr);
    if (canvas.width !== cw || canvas.height !== chh) { canvas.width = cw; canvas.height = chh; }
    const s = Math.min(cw / w, chh / h);
    const vw = Math.round(w * s), vh = Math.round(h * s);
    gl.viewport(0, 0, cw, chh);
    gl.clearColor(0, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.viewport((cw - vw) >> 1, (chh - vh) >> 1, vw, vh);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
}

/** Play `source` (a picked File, or a URL the page can fetch) on `canvas` until it ends
 * or `skip` is aborted. `ctx`: the page's AudioContext, if it has one. */
export async function playMovie(source: Blob | string, canvas: HTMLCanvasElement, skip: AbortSignal,
                                ctx?: AudioContext, onInfo?: (i: MovieInfo) => void): Promise<MovieEnd> {
  const worker = new Worker(new URL("./movie-worker.ts", import.meta.url), { type: "module" });
  const queue: MovieFrame[] = [];
  const sources: AudioBufferSourceNode[] = [];
  let info: MovieInfo | null = null;
  let ended = false;
  let failure: string | null = null;
  let wake: (() => void) | null = null;
  const poke = () => { const w = wake; wake = null; w?.(); };

  // set once playback starts: frames arriving after that send their sound at once
  let onFrame: ((f: MovieFrame) => void) | null = null;
  worker.onmessage = (ev: MessageEvent) => {
    const m = ev.data as { info?: MovieInfo; frame?: MovieFrame; end?: boolean; error?: string };
    if (m.info) info = m.info;
    if (m.frame) { queue.push(m.frame); onFrame?.(m.frame); }
    if (m.end) ended = true;
    if (m.error) failure = m.error;
    poke();
  };
  const until = async (cond: () => boolean) => {
    while (!cond() && !failure && !skip.aborted) await new Promise<void>((r) => { wake = r; });
  };
  skip.addEventListener("abort", poke);

  try {
    worker.postMessage({ open: source });
    await until(() => info !== null);
    if (failure) throw new Error(failure);
    if (skip.aborted) return "skipped";
    const mi = info!;
    onInfo?.(mi);
    const view = new YuvView(canvas, mi.width, mi.height);
    let requested = AHEAD;
    worker.postMessage({ want: AHEAD });
    await until(() => queue.length >= Math.min(PREROLL, mi.frames) || ended);
    if (failure) throw new Error(failure);
    if (skip.aborted) return "skipped";

    const withSound = !!(ctx && mi.audio && ctx.state === "running");
    const t0 = withSound ? ctx!.currentTime + 0.1 : performance.now() / 1000 + 0.1;
    const now = () => (withSound ? ctx!.currentTime : performance.now() / 1000) - t0;
    let audioAt = t0;
    const schedule = (f: MovieFrame) => {
      if (!withSound || !f.audio || !f.audio[0].length) return;
      const c = ctx!;
      const buf = c.createBuffer(f.audio.length, f.audio[0].length, mi.audio!.rate);
      f.audio.forEach((a, i) => buf.copyToChannel(a as Float32Array<ArrayBuffer>, i));
      const src = c.createBufferSource();
      src.buffer = buf;
      src.connect(c.destination);
      if (audioAt < c.currentTime) audioAt = c.currentTime;
      src.start(audioAt);
      audioAt += buf.duration;
      sources.push(src);
      src.onended = () => { const i = sources.indexOf(src); if (i >= 0) sources.splice(i, 1); };
    };
    // the sound goes out as soon as it is decoded, ahead of its pictures
    queue.forEach(schedule);
    onFrame = schedule;

    let shown = -1, taken = 0;
    for (;;) {
      if (skip.aborted) return "skipped";
      if (failure) throw new Error(failure);
      const due = Math.floor(now() * mi.fps);
      let pick: MovieFrame | null = null;
      while (queue.length && queue[0].index <= due) { pick = queue.shift()!; taken++; }
      if (pick) { view.show(pick.yuv); shown = pick.index; }
      const inFlight = requested - taken - queue.length;
      if (!ended && queue.length + inFlight < AHEAD) {
        const n = AHEAD - queue.length - inFlight;
        requested += n;
        worker.postMessage({ want: n });
      }
      if (ended && queue.length === 0 && due > shown) return "ended";
      await new Promise<void>((r) => {
        const id = requestAnimationFrame(() => r());
        skip.addEventListener("abort", () => { cancelAnimationFrame(id); r(); }, { once: true });
      });
    }
  } finally {
    worker.terminate();
    for (const s of sources.splice(0)) { try { s.stop(); } catch { /* not started */ } }
  }
}
