// The game itself, compiled to wasm (tools/wasm_boot_build.sh WEB=1), running in a
// worker; this page feeds it the pad and reads its state from the shared memory.
// Issue 042: Crypto's position here is the game's own, from its own step.
//
// Query: ?route=<name> replays tools/routes/<name>.txt first (default
// farm_from_title; the keyboard takes over when it ends, or never with ?keys=0); ?draw=1 keeps the CPU rasteriser (slow; the page draws nothing of it yet);
// ?env=K=V,... passes further variables to the game (e.g. DAH_POSLOG=1);
// ?report=1 sends the log every second and a state line every 0.25 s to the dev server's /log
// (DAH_PAGE_LOG), for headless checks.
//
// Guest memory is the wasm memory, guest VA == offset (tools/wasm/web_pre.js).

const q = new URLSearchParams(location.search);
const report = q.get("report") === "1";
const stateEl = document.getElementById("state")!;
const logEl = document.getElementById("log")!;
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

// With no ?route the page plays the front end blind (nothing is drawn): by default
// tools/routes/farm_from_title.txt takes it to the farm, then the keyboard takes over
// (DAH_ROUTE_HANDOFF). ?route=<name>&keys=0 replays a route with no keyboard.
const route = q.get("route") ?? "farm_from_title";
const keys = q.get("keys") !== "0";
const workerQuery = new URLSearchParams();
workerQuery.set("route", route);
for (const k of ["draw"]) if (q.get(k)) workerQuery.set(k, q.get(k)!);
workerQuery.set("env", [q.get("env"), keys ? "DAH_ROUTE_HANDOFF=1" : ""].filter(Boolean).join(","));
const worker = new Worker(`/wasm/dah.js?${workerQuery}`);
worker.onerror = (e) => log(`[PAGE] worker error: ${e.message}`);

let mem: DataView | null = null;
let pad = 0;
worker.onmessage = (e: MessageEvent) => {
  const d = e.data;
  if (d.log !== undefined) log(d.log);
  if (d.memory) {
    mem = new DataView((d.memory as WebAssembly.Memory).buffer);
    pad = (d.pad as number) >>> 0;   // an i32 from the module: the block is above 2 GB
    log(`[PAGE] guest memory shared (${mem.byteLength} bytes), pad block at 0x${pad.toString(16)}`);
    if (keys) mem.setUint32(pad, 1, true);   // the page's pad drives port 0 (after any route)
  }
};

// ---- the pad: keyboard as the native build maps it (src/dah_gpu_sdl3.c), plus a stick
// Z/X/C/V = A/B/X/Y (analog 255), Enter = START, Backspace = BACK, arrows = D-pad,
// WASD = left stick, IJKL = right stick, Q/E = left/right trigger.
const held = new Set<string>();
addEventListener("keydown", (e) => { held.add(e.code); writePad(); });
addEventListener("keyup", (e) => { held.delete(e.code); writePad(); });
let packet = 0;
function writePad(): void {
  if (!mem || !pad || !keys) return;
  const h = (c: string) => held.has(c);
  const buttons = (h("ArrowUp") ? 1 : 0) | (h("ArrowDown") ? 2 : 0) | (h("ArrowLeft") ? 4 : 0) |
    (h("ArrowRight") ? 8 : 0) | (h("Enter") ? 0x10 : 0) | (h("Backspace") ? 0x20 : 0);
  const analog = [h("KeyZ"), h("KeyX"), h("KeyC"), h("KeyV"), false, false, h("KeyQ"), h("KeyE")];
  const axis = (neg: string, pos: string) => (h(pos) ? 32767 : 0) - (h(neg) ? 32767 : 0);
  const g = pad + 8;
  mem.setUint16(g, buttons, true);
  analog.forEach((on, i) => mem!.setUint8(g + 2 + i, on ? 255 : 0));
  mem.setInt16(g + 10, axis("KeyA", "KeyD"), true);
  mem.setInt16(g + 12, axis("KeyS", "KeyW"), true);
  mem.setInt16(g + 14, axis("KeyJ", "KeyL"), true);
  mem.setInt16(g + 16, axis("KeyK", "KeyI"), true);
  mem.setUint32(pad + 4, ++packet, true);
}

// ---- the game's state, read each frame
// The player object is [[0x25FCEC]+0x38] (the HUD's 0x60CA0 reads it there and calls
// player.GetFocus, 0x082550, on it); the focused body is at +0x30, and the
// character's position at [body+0x28]+0x2C (issue 042).
const u32 = (va: number) => mem!.getUint32(va >>> 0, true);
const okVa = (va: number) => (va >= 0x10000 && va < 0x04000000) || (va >= 0x80000000 && va < 0x84000000);
function crypto(): [number, number, number] | null {
  if (!mem) return null;
  const mgr = u32(0x25fcec); if (!okVa(mgr)) return null;
  const player = u32(mgr + 0x38); if (!okVa(player)) return null;
  const body = u32(player + 0x30); if (!okVa(body)) return null;
  const xf = u32(body + 0x28); if (!okVa(xf)) return null;
  return [mem.getFloat32(xf + 0x2c, true), mem.getFloat32(xf + 0x30, true), mem.getFloat32(xf + 0x34, true)];
}

let lastReport = 0;
function frame(t: number): void {
  const p = crypto();
  const line = p ? `Crypto ${p.map((v) => v.toFixed(3)).join(" ")}${keys ? "   (keys: WASD move, Z = A jump/jetpack)" : ""}`
    : `Crypto: not on a level yet - the route "${route}" is playing the front end (nothing is drawn; ~90 s)`;
  stateEl.textContent = line;
  if (report && t - lastReport > 250) { lastReport = t; pending.push(`[STATE] t=${(t / 1000).toFixed(1)} ${line}`); }
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
