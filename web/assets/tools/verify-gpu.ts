// Checks the formats against what the game itself gives the GPU, from one run of
// the recompiled game (counts only):
//
//   DAH_GPU_TEX_LOG=4000 DAH_GPU_TEX_RAW=<dir>/tex DAH_GPU_INPUT_LOG=<dir>/inputs.txt \
//     ... ./build/dah_recomp     (any route; tools/routes/farm_from_title.txt)
//   node tools/verify-gpu.ts <dir> [game_files/blocks] [group ...]
//
// textures: each upload the game made (<dir>/tex/NNN_FF_WxH.raw: the bytes the GPU
//   reads, its NV2A format, its size) is looked up among the disc's texturedata by
//   its first bytes; when found, the slot's format (through NV2A_FORMAT), width and
//   height must equal the upload's.
// geometry: each vertex the draws fetched (<dir>/inputs.txt) is looked up among the
//   disc's geometry buffers by its position; when found, the buffer's uv and normal
//   (src/geometry.ts) must equal the inputs the GPU fetched (attributes 2 and 1).
//   A position more than 16 disc vertices share (the origin) is counted as
//   ambiguous and not compared.

import { readdirSync, readFileSync, statSync, existsSync } from "node:fs";
import { join, basename } from "node:path";
import { openGroup } from "../src/node.ts";
import { T } from "../src/types.ts";
import { textureSlots, NV2A_FORMAT } from "../src/texture.ts";
import { geometryBuffer, attributes } from "../src/geometry.ts";

const cap = process.argv[2];
if (!cap) throw new Error("usage: verify-gpu.ts <capture dir> [blocks] [group ...]");
const root = process.argv[3] ?? join(import.meta.dirname, "../../../game_files/blocks");
const only = process.argv.slice(4);

function groups(dir: string): string[] {
  const out: string[] = [];
  for (const n of readdirSync(dir).sort()) {
    const p = join(dir, n);
    if (!statSync(p).isDirectory()) continue;
    if (existsSync(join(p, n + ".dir"))) out.push(p);
    else out.push(...groups(p));
  }
  return out;
}

const key16 = (b: Uint8Array) => Buffer.from(b.subarray(0, 32)).toString("hex");
interface TexRef { group: string; fmt: number; w: number; h: number; size: number; bytes: Uint8Array }
const texByPrefix = new Map<string, TexRef[]>();
interface VRef { uv?: [number, number]; normal?: [number, number, number]; color?: number[]; terrain: boolean }
const vertByPos = new Map<string, VRef[]>();
const posKey = (x: number, y: number, z: number) => `${Math.fround(x)},${Math.fround(y)},${Math.fround(z)}`;

for (const dir of groups(root)) {
  const name = basename(dir);
  if (only.length && !only.includes(name)) continue;
  const g = openGroup(dir);
  const slots = textureSlots(g);
  for (const e of g.ofType(T.texturedata)) {
    const s = slots.get(e.name);
    if (!s || e.size < 32) continue;
    const bytes = g.bytes(e);
    const k = key16(bytes);
    const l = texByPrefix.get(k) ?? [];
    l.push({ group: name, fmt: NV2A_FORMAT[s.format], w: s.width, h: s.height, size: e.size, bytes });
    texByPrefix.set(k, l);
  }
  for (const e of [...g.ofType(T.geometry), ...g.ofType(T.terrainGeometry)]) {
    const gb = geometryBuffer(g, e);
    const a = attributes(gb);
    for (let i = 0; i < gb.vertexCount; i++) {
      const k = posKey(a.position[3 * i], a.position[3 * i + 1], a.position[3 * i + 2]);
      const l = vertByPos.get(k) ?? [];
      l.push({
        terrain: e.type === T.terrainGeometry,
        uv: a.uv ? [a.uv[2 * i], a.uv[2 * i + 1]] : undefined,
        normal: a.normal ? [a.normal[3 * i], a.normal[3 * i + 1], a.normal[3 * i + 2]] : undefined,
        color: a.color ? Array.from(a.color.subarray(4 * i, 4 * i + 4)) : undefined,
      });
      vertByPos.set(k, l);
    }
  }
}

// textures
const t = { uploads: 0, found: 0, formatSame: 0, sizeSame: 0, bytesSame: 0 };
const texDir = join(cap, "tex");
for (const f of existsSync(texDir) ? readdirSync(texDir).sort() : []) {
  const m = /^\d+_([0-9A-F]{2})_(\d+)x(\d+)\.raw$/.exec(f);
  if (!m) continue;
  t.uploads++;
  const raw = new Uint8Array(readFileSync(join(texDir, f)));
  if (raw.length < 32) continue;
  const cands = texByPrefix.get(key16(raw));
  if (!cands) continue;
  t.found++;
  const fmt = parseInt(m[1], 16), w = +m[2], h = +m[3];
  if (cands.some((c) => c.fmt === fmt)) t.formatSame++;
  else if (process.env.VERIFY_DEBUG)
    console.log("texture", f, raw.length, "bytes; disc:", cands.map((c) => `${c.group} fmt ${c.fmt.toString(16)} ${c.w}x${c.h} ${c.size}`));
  if (cands.some((c) => c.w === w && c.h === h)) t.sizeSame++;
  const n = Math.min(raw.length, ...cands.map((c) => c.size));
  if (cands.some((c) => Buffer.compare(Buffer.from(c.bytes.subarray(0, n)), Buffer.from(raw.subarray(0, n))) === 0)) t.bytesSame++;
}
console.log("textures:", t);

// geometry
const v = { vertices: 0, found: 0, ambiguous: 0, models: 0, modelUvNormalSame: 0, terrain: 0, terrainUvColorSame: 0 };
// per vertex program: batches, and batches with a vertex found on the disc
const progs = new Map<string, { batches: number; found: number }>();
let prog = "", batchFound = false;
const endBatch = () => {
  if (!prog) return;
  const p = progs.get(prog) ?? { batches: 0, found: 0 };
  p.batches++; if (batchFound) p.found++;
  progs.set(prog, p);
};
const close = (a: number, b: number) => Math.abs(a - b) <= 1e-6 * Math.max(1, Math.abs(a));
for (const line of readFileSync(join(cap, "inputs.txt"), "utf8").split("\n")) {
  if (line.startsWith("B ")) { endBatch(); prog = line.split(" ")[1].slice(5); batchFound = false; continue; }
  if (!line.startsWith("V ")) continue;
  const attrs = line.split(" ").slice(2).map((a) => a.split(",").map((x) => parseFloat(x)));
  // %a hex floats: parseFloat does not read them
  const hx = line.split(" ").slice(2).map((a) => a.split(",").map(hexFloat));
  void attrs;
  v.vertices++;
  const rs = vertByPos.get(posKey(hx[0][0], hx[0][1], hx[0][2]));
  if (!rs) continue;
  // a position shared by many disc vertices (the origin) says nothing about which one
  if (rs.length > 16) { v.ambiguous++; continue; }
  v.found++;
  batchFound = true;
  // the buffer's attributes as the draw's inputs: models uv -> 2, normal -> 1;
  // terrain uv -> 1, colour -> 2 (rgb, alpha in w)
  const model = (r: VRef) => !r.terrain && r.uv && r.normal &&
    close(r.uv[0], hx[2][0]) && close(r.uv[1], hx[2][1]) && [0, 1, 2].every((k) => close(r.normal![k], hx[1][k]));
  const terr = (r: VRef) => r.terrain && r.uv && r.color &&
    close(r.uv[0], hx[1][0]) && close(r.uv[1], hx[1][1]) && [0, 1, 2, 3].every((k) => close(r.color![k], hx[2][k]));
  if (rs.some((r) => r.terrain)) { v.terrain++; if (rs.some(terr)) v.terrainUvColorSame++; }
  else {
    v.models++;
    if (rs.some(model)) v.modelUvNormalSame++;
    else if (process.env.VERIFY_DEBUG && v.models - v.modelUvNormalSame <= 4)
      console.log("miss", rs.length, "candidates; captured uv", hx[2].slice(0, 2), "n", hx[1].slice(0, 3),
                  "disc", rs.slice(0, 3).map((r) => [r.uv, r.normal]));
  }
}
endBatch();
console.log("vertices:", v);
console.log("vertex programs (batches, of which a vertex is on the disc):");
for (const [k, p] of [...progs].sort((a, b) => b[1].batches - a[1].batches).slice(0, 14))
  console.log(`  ${k} ${String(p.batches).padStart(6)} ${String(p.found).padStart(6)}`);

function hexFloat(s: string): number {
  const m = /^(-?)0x([0-9a-f])(?:\.([0-9a-f]*))?p([+-]\d+)$/i.exec(s.trim());
  if (!m) return Number(s);
  const frac = m[3] ? parseInt(m[3], 16) / 16 ** m[3].length : 0;
  return (m[1] ? -1 : 1) * (parseInt(m[2], 16) + frac) * 2 ** +m[4];
}
