// The world record's placement entries (docs/formats/assets.md, "Placement"). After
// the record (type T.world) comes, among other data, a run of 64-byte entries whose
// last two words are a class CRC and the name of an `instances` record or of a
// `Lod` (which shares its name with a terrain record). Words 5-7 are a position.
// Words 0-4 are zero in every entry seen. NOT YET CHECKED against the game: the
// translations the GPU applies to terrain differ from these (docs/formats/assets.md).

import type { Group } from "./group.ts";
import { T } from "./types.ts";

export interface Placement {
  readonly name: number;
  readonly cls: number;
  readonly position: readonly [number, number, number];
  /** what the name names: "instances", "Lod", ... */
  readonly kinds: readonly string[];
}

const KINDS: [number, string][] = [[T.instances, "instances"], [T.lod, "Lod"], [T.terrain, "terrain"], [T.mesh, "mesh"]];

export function placements(g: Group): Placement[] {
  const world = g.ofType(T.world)[0];
  if (!world) return [];
  const kinds = new Map<number, string[]>();
  for (const e of g.dir.entries)
    for (const [t, k] of KINDS) if (e.type === t) kinds.set(e.name, [...(kinds.get(e.name) ?? []), k]);
  const es = g.sortedIn(world.block);
  const i = es.findIndex((e) => e.index === world.index);
  const b = g.block(world.block);
  const start = world.offset + world.size, end = i + 1 < es.length ? es[i + 1].offset : b.length;
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const out: Placement[] = [];
  // find the first entry: a word naming a placeable record, then step 64 bytes
  for (let o = start + 60; o + 4 <= end; o += 4) {
    if (!kinds.has(dv.getUint32(o, true))) continue;
    for (let p = o; p + 4 <= end && kinds.has(dv.getUint32(p, true)); p += 64) {
      const e = p - 60;
      out.push({ name: dv.getUint32(p, true), cls: dv.getUint32(p - 4, true),
                 position: [dv.getFloat32(e + 20, true), dv.getFloat32(e + 24, true), dv.getFloat32(e + 28, true)],
                 kinds: kinds.get(dv.getUint32(p, true))! });
    }
    if (out.length > 1) break;
    out.length = 0;
  }
  return out;
}
