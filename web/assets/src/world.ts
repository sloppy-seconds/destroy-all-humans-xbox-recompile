// The world record's placement entries (docs/formats/assets.md, "Placement"). After
// the record (type T.world), a run of 64-byte entries:
//   +0  class CRC (0xE3554C44 in every entry seen)
//   +4  name: of a `Lod` (and the top-detail terrain or mesh of the same name), or
//       of an `instances` record
//   +8  five words, zero in every entry seen
//   +28 position, 3 f32, world space
//   +40 three words, +52 1.0f, 1.0f, +60 0x2000
// Checked on the farm: every Lod node the game draws sits at its entry's position
// (193,347 of 193,349 consecutive same-view draws agree within 0.088; the two
// misses straddle a camera move), and the terrain the GPU draws is translated by
// these positions (321,923 of 321,923 same-frame pairs).

import type { Group } from "./group.ts";
import { T } from "./types.ts";
import type { Pointers, Target } from "./reloc.ts";

export const PLACEMENT_CLASS = 0xe3554c44;

export interface Placement {
  readonly name: number;
  readonly cls: number;
  readonly position: readonly [number, number, number];
  /** what the name names: "Lod", "terrain", "mesh", "instances" */
  readonly kinds: readonly string[];
}

export function placements(g: Group): Placement[] {
  const world = g.ofType(T.world)[0];
  if (!world) return [];
  const kinds = new Map<number, string[]>();
  const add = (n: number, k: string) => { const l = kinds.get(n) ?? []; if (!l.includes(k)) l.push(k); kinds.set(n, l); };
  for (const e of g.dir.entries) {
    if (e.type === T.lod) add(e.name, "Lod");
    else if (e.type === T.terrain) add(e.name, "terrain");
    else if (e.type === T.instances) add(e.name, "instances");
    else if (e.type === T.mesh) add(recordName(g, e), "mesh");
  }
  const es = g.sortedIn(world.block);
  const i = es.findIndex((e) => e.index === world.index);
  const b = g.block(world.block);
  const end = i + 1 < es.length ? es[i + 1].offset : b.length;
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  // the first entry: a class word followed by a name the group knows
  let o = world.offset + world.size;
  while (o + 64 <= end && !(dv.getUint32(o, true) === PLACEMENT_CLASS && kinds.has(dv.getUint32(o + 4, true)))) o += 4;
  const out: Placement[] = [];
  for (; o + 64 <= end && dv.getUint32(o, true) === PLACEMENT_CLASS; o += 64) {
    const name = dv.getUint32(o + 4, true);
    out.push({ name, cls: PLACEMENT_CLASS,
               position: [dv.getFloat32(o + 28, true), dv.getFloat32(o + 32, true), dv.getFloat32(o + 36, true)],
               kinds: kinds.get(name) ?? [] });
  }
  return out;
}

/** A record's own name, its second word. For most records it is the directory
 *  name; for meshes and materials it often is not. */
export function recordName(g: Group, e: { block: number; offset: number; size: number }): number {
  if (e.size < 8) return 0;
  const b = g.block(e.block);
  return new DataView(b.buffer, b.byteOffset + e.offset, 8).getUint32(4, true);
}

/** The level's water (`world.GetWaterHeight`, 0x114C60 -> 0x4F590). The world record's
 *  +0x20 points to a settings block whose first word is the CRC of "water"; the
 *  height is its +0xCC and two material records are at +0xB4 and +0xB8 (relocated
 *  pointers: a ripple layer, and a half-opaque ripple layer with a reflection
 *  texture on stage 1). The level is flooded to that one height: wherever the
 *  terrain lies lower, there is water.
 *  Checked on the farm: the running game's water object (the world object's +0x30,
 *  read from memory at the farm) holds 8.0, this block's +0xCC; no other word in the
 *  block is 8.0. Levels with no water store -1, under their terrain. */
export const WATER_NAME = 0x6ade7843;

export interface Water {
  readonly height: number;
  /** material records, as Materials.blend/stages take them */
  readonly materials: readonly Target[];
}

export function water(g: Group, p: Pointers): Water | null {
  const w = g.ofType(T.world)[0];
  if (!w || w.size < 0x24) return null;
  const t = p.at(w.block, w.offset + 0x20);
  if (!t) return null;
  const b = g.block(t.block);
  if (t.offset + 0xd0 > b.length) return null;
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (dv.getUint32(t.offset, true) !== WATER_NAME) return null;
  const materials = [0xb4, 0xb8].map((o) => p.at(t.block, t.offset + o)).filter((m): m is Target => !!m);
  return { height: dv.getFloat32(t.offset + 0xcc, true), materials };
}
