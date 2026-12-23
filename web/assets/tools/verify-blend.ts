// Checks Materials.blend (src/material.ts) against the blend state the game's draws
// use, from one run of the recompiled game (counts only):
//
//   DAH_GPU_BATCH_AT=160 DAH_GPU_TEX_LOG=4000 DAH_GPU_TEX_RAW=<dir>/tex \
//     ... ./build/dah_recomp > <dir>/log 2>&1    (tools/routes/farm_from_title.txt)
//   node tools/verify-blend.ts <dir> [group dir]
//
// The log's "tex" lines (in upload order, one raw file each) give each texture's
// address; the raw bytes find its texturedata on the disc, and the materials whose
// stage 0 uses it. Each "batch" line of the logged frame is a draw: its texture's
// address, blend enable and factors, alpha test, depth write. A draw counts only when
// every material using its texture is predicted the same. BLEND_FLAGS=1 adds each
// material's 0xF00 flags to its kind.

import { readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { openGroup } from "../src/node.ts";
import { T } from "../src/types.ts";
import { Materials } from "../src/material.ts";
import { textureSlots } from "../src/texture.ts";
import { geometryBuffer } from "../src/geometry.ts";

const cap = process.argv[2];
if (!cap) throw new Error("usage: verify-blend.ts <capture dir> [group dir]");
const g = openGroup(process.argv[3] ?? join(import.meta.dirname, "../../../game_files/blocks/sites/farm"));
const mats = new Materials(g);

// disc texturedata by its first 32 bytes
const key = (b: Uint8Array) => Buffer.from(b.subarray(0, 32)).toString("hex");
const dataByKey = new Map<string, number[]>();
const slots = textureSlots(g);
for (const e of g.ofType(T.texturedata)) {
  if (!slots.has(e.name) || e.size < 32) continue;
  const k = key(g.bytes(e));
  dataByKey.set(k, [...(dataByKey.get(k) ?? []), e.name]);
}
// terrain materials, by the pass they are drawn in (the draw group's high byte)
const terrainPass = new Map<number, number>();
for (const te of g.ofType(T.terrain)) {
  const r = g.bytes(te);
  const ge = g.find(T.terrainGeometry, new DataView(r.buffer, r.byteOffset, r.byteLength).getUint32(r.length - 4, true));
  if (!ge) continue;
  const list = mats.forTerrain(te);
  for (const d of geometryBuffer(g, ge).drawGroups ?? []) { const me = list[d.material & 0xff]; if (me) terrainPass.set(me.index, Math.max(terrainPass.get(me.index) ?? 0, d.material >> 8)); }
}
// materials by their stage-0 texture
const matsByData = new Map<number, string[]>();
for (const m of g.ofType(T.material)) {
  const s = mats.stages(m)[0];
  if (!s) continue;
  const b = g.block(m.block), flags = new DataView(b.buffer, b.byteOffset).getUint32(m.offset + 0x7c, true);
  const tp = terrainPass.get(m.index);
  const kind = (tp === undefined ? "" : tp > 0 ? "terrain pass>0, " : "terrain pass 0, ") + mats.blend(m).kind
    + (process.env.BLEND_FLAGS ? ` flags&0xF00 ${(flags & 0xf00).toString(16)}` : "");
  matsByData.set(s.data, [...(matsByData.get(s.data) ?? []), kind]);
}

// upload order -> address; raw file n -> bytes
const log = readFileSync(join(cap, "log"), "utf8").split("\n");
const addrs = log.filter((l) => l.includes("] tex fmt=")).map((l) => /off=0x([0-9A-F]+)/.exec(l)![1]);
const kindsAt = new Map<string, Set<string>>();
for (const f of readdirSync(join(cap, "tex")).sort()) {
  const m = /^(\d+)_[0-9A-F]{2}_\d+x\d+\.raw$/.exec(f);
  if (!m || +m[1] >= addrs.length) continue;
  const raw = new Uint8Array(readFileSync(join(cap, "tex", f)));
  if (raw.length < 32) continue;
  for (const d of dataByKey.get(key(raw)) ?? []) for (const k of matsByData.get(d) ?? []) {
    const s = kindsAt.get(addrs[+m[1]]) ?? new Set();
    s.add(k); kindsAt.set(addrs[+m[1]], s);
  }
}

const out = new Map<string, number>();
const inc = (k: string) => out.set(k, (out.get(k) ?? 0) + 1);
for (const l of log) {
  const b = /batch \d+ verts tex=yes off=0x([0-9A-F]+).* blend=(\d) src=(\d+) dst=(\d+) .*atest=(\d).* dw=(\d)/.exec(l);
  if (!b) continue;
  const ks = kindsAt.get(b[1]);
  if (!ks) { inc("draw: texture not a farm material's"); continue; }
  if (ks.size > 1) { inc("draw: texture shared by materials of different kinds"); continue; }
  const blend = b[2] === "0" ? "no blend" : b[3] === "1" && b[4] === "1" ? "additive" : b[3] === "770" && b[4] === "771" ? "source alpha" : `blend ${b[3]}/${b[4]}`;
  inc(`predicted ${[...ks][0]}: game ${blend}, alpha test ${b[5]}, depth write ${b[6]}`);
}
console.log([...out].sort((a, b) => b[1] - a[1]));
