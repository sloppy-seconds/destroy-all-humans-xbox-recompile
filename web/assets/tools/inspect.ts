// Checks every format this package reads, on every group of the player's disc, and
// prints counts only (no game data):
//
//   node tools/inspect.ts [game_files/blocks]
//
// blocks: each unpacks to the size the block table gives;
// textures: every texturedata entry has exactly one slot, its size is the slot's
//   mip chain, and every level decodes;
// geometry: every buffer's indices and vertices fit its block, indices < vertices;
// relocations: every block's table is where its descriptor says, and every field and
//   target lies inside its block.

import { readdirSync, statSync, existsSync } from "node:fs";
import { join, basename } from "node:path";
import { openGroup } from "../src/node.ts";
import { T, typeName } from "../src/types.ts";
import { textureSlots, pixelFormat, chainSize, levels, decodeLevel } from "../src/texture.ts";
import { geometryBuffer } from "../src/geometry.ts";
import { relocations } from "../src/reloc.ts";

const root = process.argv[2] ?? join(import.meta.dirname, "../../../game_files/blocks");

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

const total: Record<string, number> = {};
const add = (k: string, n = 1) => (total[k] = (total[k] ?? 0) + n);
const fmts: Record<string, number> = {};
const strides: Record<string, number> = {};

for (const dir of groups(root)) {
  const g = openGroup(dir);
  let blocksOk = 0;
  for (let i = 0; i < g.dir.blocks.length; i++) {
    try { if (g.block(i).length === g.dir.blocks[i].size) blocksOk++; } catch { /* counted */ }
  }
  add("blocks", g.dir.blocks.length); add("blocks unpacked", blocksOk);

  const slots = textureSlots(g);
  const data = g.ofType(T.texturedata);
  let sized = 0, decoded = 0;
  for (const e of data) {
    const s = slots.get(e.name);
    if (!s) continue;
    const f = pixelFormat(s.format)!;
    fmts[f.name] = (fmts[f.name] ?? 0) + 1;
    if (chainSize(f, s.width, s.height, s.levels) === e.size && s.size === e.size) sized++;
    try {
      const b = g.bytes(e);
      for (const l of levels(f, s.width, s.height, s.levels)) decodeLevel(f, b.subarray(l.offset, l.offset + l.size), l.width, l.height);
      decoded++;
    } catch { /* counted */ }
  }
  add("textures", data.length); add("textures with a slot", data.filter((e) => slots.has(e.name)).length);
  add("textures sized as their chain", sized); add("textures decoded", decoded);

  let geo = 0, geoOk = 0;
  for (const e of [...g.ofType(T.geometry), ...g.ofType(T.terrainGeometry)]) {
    geo++;
    try {
      const gb = geometryBuffer(g, e);
      strides[gb.stride] = (strides[gb.stride] ?? 0) + 1;
      if (gb.indices.every((i) => i < gb.vertexCount)) geoOk++;
      add(gb.drawGroups ? "geometry with draw groups read" : "geometry with draw groups not found");
    } catch { /* counted */ }
  }
  add("geometry buffers", geo); add("geometry buffers in range", geoOk);

  let tables = 0, none = 0, bad = 0, rel = 0, relOk = 0, outer = 0;
  for (let i = 0; i < g.dir.blocks.length; i++) {
    try {
      const m = relocations(g, i);
      if (!m) { none++; continue; }
      tables++;
      const size = g.dir.blocks[i].size;
      for (const [f, t] of m) {
        rel++;
        if (t.block !== i) outer++;
        if (f + 4 <= size && t.block < g.dir.blocks.length && t.offset <= g.dir.blocks[t.block].size) relOk++;
      }
    } catch { bad++; }
  }
  add("blocks with a relocation table", tables); add("blocks without", none); add("relocation tables unreadable", bad);
  add("relocations", rel); add("relocations in range", relOk); add("relocations to another block", outer);

  const types = new Map<number, number>();
  for (const e of g.dir.entries) types.set(e.type, (types.get(e.type) ?? 0) + 1);
  console.log(`${basename(dir).padEnd(10)} blocks ${blocksOk}/${g.dir.blocks.length}  entries ${g.dir.entries.length}  types ${types.size}  textures ${decoded}/${data.length}  geometry ${geoOk}/${geo}`);
  g.drop();
}
console.log("total:", total);
console.log("texture formats:", fmts);
console.log("geometry strides:", strides);
void typeName;
