// The game itself, compiled to wasm (tools/wasm_boot_build.sh WEB=1), run in a worker
// under the page (issues 042, 054). The page hands it the pad it already reads and
// takes the player's state from it, instead of moving a stand-in of its own.
//
// The page shows the game's own frames (src/game.ts) and the player presses through its
// menus. A route (tools/routes/<name>.txt) can play them instead, for headless checks:
// the pad then takes over when the route ends (DAH_ROUTE_HANDOFF). Guest memory is the worker's wasm memory, shared with the page,
// guest VA == offset (tools/wasm/web_pre.js).

import type { RawPad } from "../../headless/src/systems/input.ts";

/** the jetpack state machine's states, in the order of its table at 0x247598 (handlers
 *  0x4F7D0 ... 0x505E0, docs/mind-read-fidelity-plan.md) */
export const JET_STATES = ["closed", "opening", "active", "sputter", "hit", "inactive", "closing"] as const;
export type JetState = (typeof JET_STATES)[number];

/** The player's own files, for the static page (tools/wasm/web_pre.js ?local=1): a disc
 *  folder's files by path below the folder, or one disc image; saves to import, by path
 *  below the save directory (UDATA/..., TDATA/...). */
export interface LocalFiles { disc?: [string, File][]; iso?: File; saves?: [string, File][]; pack?: [string, number, number, Uint8Array][] }

export interface GameFrame { seq: number; va: number; pitch: number; x: number; y: number; w: number; h: number; bpp: number; aa: number }

const okVa = (va: number) => (va >= 0x10000 && va < 0x04000000) || (va >= 0x80000000 && va < 0x84000000);

export class WasmGame {
  private mem: DataView | null = null;
  private padAt = 0;
  private frameAt = 0;
  private audioAt = 0;
  private buffer: ArrayBufferLike | null = null;
  private packet = 0;
  private last = "";
  /** the worker's log lines, newest last (bounded) */
  readonly log: string[] = [];
  private readonly worker: Worker;
  private constructor(worker: Worker) {
    this.worker = worker;
    worker.onmessage = (e: MessageEvent) => {
      const d = e.data;
      if (d.log !== undefined) {
        this.log.push(String(d.log));
        this.onLog?.(String(d.log));
        if (this.log.length > 2000) this.log.splice(0, 1000);
      }
      if (d.savesZip) this.onSavesZip?.(d.savesZip as Blob, d.count as number);
      if (d.texZip) this.onTexZip?.(d.texZip as Blob, d.count as number);
      if (d.bitmap) {
        // a finished frame from the GPU (DAH_WEBGL_PRESENT): the page shows it, or it is let go
        if (this.onBitmap) this.onBitmap(d.bitmap as ImageBitmap, d.seq as number);
        else (d.bitmap as ImageBitmap).close();
      }
      if (d.memory) {
        this.mem = new DataView((d.memory as WebAssembly.Memory).buffer);
        this.padAt = (d.pad as number) >>> 0;   // an i32 from the module
        this.frameAt = (d.frame as number) >>> 0;
        this.audioAt = ((d.audio as number) ?? 0) >>> 0;
        this.buffer = (d.memory as WebAssembly.Memory).buffer;
        if (this.keys) this.mem.setUint32(this.padAt, 1, true);   // port 0 is the page's, once the route ends
      }
    };
    worker.onerror = (e) => this.log.push(`[PAGE] worker error: ${e.message ?? "(no message: the script did not load)"}`);
  }

  /** null where the browser cannot run it (no cross-origin isolation: not HTTPS or
   *  localhost). `keys`: the pad takes over when the route ends; `env`: more variables
   *  for the game, "K=V,K=V"; `draw`: "gl" WebGL2 (the default), "cpu" the CPU
   *  rasteriser, "0" nothing drawn (full speed, black); `widescreen`: false sets the
   *  console to a 4:3 TV (default on: the game renders anamorphic 16:9); `picture`: the
   *  picture switches passed to the worker as they are (present, enhance, scale, msaa,
   *  aniso, trilinear: tools/wasm/web_pre.js). */
  static start(route = "", o: { keys?: boolean; env?: string; draw?: string; widescreen?: boolean; picture?: Record<string, string>; files?: LocalFiles } = {}): WasmGame | null {
    if (!self.crossOriginIsolated) return null;
    const env = [o.env, o.keys === false || !route ? "" : "DAH_ROUTE_HANDOFF=1"].filter(Boolean).join(",");
    const q = new URLSearchParams({ env, ...(route ? { route } : {}), ...(o.draw ? { draw: o.draw } : {}),
      ...(o.widescreen === false ? { widescreen: "0" } : {}), ...(o.picture ?? {}), ...(o.files ? { local: "1" } : {}) });
    // relative: the page may live under a path (GitHub Pages serves /<repo>/)
    const g = new WasmGame(new Worker(`wasm/dah.js?${q}`));
    if (o.files) g.worker.postMessage({ dahFiles: o.files });
    g.keys = o.keys !== false;
    return g;
  }
  private keys = true;
  /** ask for the saves this browser keeps (the static page only): onSavesZip gets them */
  exportSaves(): void { this.worker.postMessage({ dahExportSaves: 1 }); }
  onSavesZip: ((zip: Blob, count: number) => void) | null = null;
  /** ask for the textures ?texdump=1 kept, as PNGs named for a texture pack: onTexZip */
  exportTextures(): void { this.worker.postMessage({ dahExportTextures: 1 }); }
  onTexZip: ((zip: Blob, count: number) => void) | null = null;
  /** called with each frame the WebGL back end presents from the GPU; it owns the bitmap */
  onBitmap: ((bitmap: ImageBitmap, seq: number) => void) | null = null;
  /** called with each log line as it arrives */
  onLog: ((line: string) => void) | null = null;

  /** the page's pad into the game's pad block (tools/wasm/boot_stubs.c): read each poll */
  pad(p: RawPad): void {
    if (!this.mem) return;
    const key = `${p.buttons},${p.analog.join(",")},${p.sticks.join(",")}`;
    if (key === this.last) return;
    this.last = key;
    const g = this.padAt + 8;
    this.mem.setUint16(g, p.buttons, true);
    for (let i = 0; i < 8; i++) this.mem.setUint8(g + 2 + i, p.analog[i]);
    for (let i = 0; i < 4; i++) this.mem.setInt16(g + 10 + 2 * i, p.sticks[i], true);
    this.mem.setUint32(this.padAt + 4, ++this.packet, true);
  }

  /** Crypto's position in the game, or null before he is on a level. The player object
   *  is [[0x25FCEC]+0x38] (the HUD's 0x60CA0 reads it there and calls player.GetFocus,
   *  0x082550, on it), its focused body at +0x30, the position at [body+0x28]+0x2C. */
  position(): [number, number, number] | null {
    const m = this.mem;
    if (!m) return null;
    let v = m.getUint32(0x25fcec, true);
    for (const off of [0x38, 0x30, 0x28]) {
      if (!okVa(v)) return null;
      v = m.getUint32(v + off, true);
    }
    if (!okVa(v)) return null;
    return [m.getFloat32(v + 0x2c, true), m.getFloat32(v + 0x30, true), m.getFloat32(v + 0x34, true)];
  }

  /** The jetpack's state while Crypto flies, else null: the movement owner
   *  [body+0x130] (vtable 0x229C48) points at its active mode at +0xC4; the flight mode
   *  (vtable 0x229A50) keeps its state machine's current record at +0xD8, in the table
   *  at 0x247598 (measured on farm_jetpack, src/dah_route.c DAH_POSLOG). */
  jetpack(): JetState | null {
    const m = this.mem;
    if (!m) return null;
    let v = m.getUint32(0x25fcec, true);
    for (const off of [0x38, 0x30, 0x130, 0xc4]) {
      if (!okVa(v)) return null;
      v = m.getUint32(v + off, true);
    }
    if (!okVa(v) || m.getUint32(v, true) !== 0x229a50) return null;
    const r = m.getUint32(v + 0xd8, true);
    return r >= 0x247598 && r < 0x247608 ? JET_STATES[(r - 0x247598) / 16] : null;
  }

  /** The frame the game last finished (src/dah_fb_stub.c, s_web_frame): its sequence
   *  number, then the surface in guest memory, or null before the first flip or while
   *  the description is being written. `bpp` 4 is X8R8G8B8, 2 is R5G6B5; `aa` 2 means
   *  the surface has two rows per displayed row. */
  frame(): GameFrame | null {
    const m = this.mem;
    if (!m || !this.frameAt) return null;
    const at = this.frameAt;
    const seq = m.getUint32(at, true);
    if (seq === 0 || seq & 1) return null;
    const u = (k: number) => m.getUint32(at + 4 * k, true);
    const f: GameFrame = { seq, va: u(1), pitch: u(2), x: u(3), y: u(4), w: u(5), h: u(6), bpp: u(7), aa: u(8) };
    return m.getUint32(at, true) === seq ? f : null;
  }

  /** the sound ring (tools/wasm/boot_stubs.c, s_web_audio) and the shared memory it is
   *  in, once the module is up */
  get audio(): { buffer: ArrayBufferLike; at: number } | null {
    return this.buffer && this.audioAt ? { buffer: this.buffer, at: this.audioAt } : null;
  }

  /** the guest memory (shared with the worker), once the module is up */
  get memory(): DataView | null { return this.mem; }

  stop(): void { this.worker.terminate(); }
}
