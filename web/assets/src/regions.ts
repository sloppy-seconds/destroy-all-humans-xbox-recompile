// Trigger regions (record type `regions`, 0xD0894AB3; docs/formats/assets.md,
// "Regions"): the boxes objectives test positions against.
//
// One record of a group is the index: +0 mask, then (mask + 1) slots of 8 bytes, key
// CRC (0 = empty) and a pointer to a region record; the engine looks a name up with
// 0x110570 in the registry at [0x28677C]. Every other record is one region, 80 bytes:
//   +0   4x4 matrix, world to the box's own space (row-vector order: x' = m0 x + m4 y +
//        m8 z + m12, as 0x0D68C0 applies it)
//   +64  the box's centre in world space (3 floats), then a word not read here
// A point is inside when each of its three coordinates in box space is in [-1, 1]
// (0x119470; the test is web/headless/src/systems/objectives.ts, inRegion).
import type { Group } from "./group.ts";
import { Pointers } from "./reloc.ts";
import { T } from "./types.ts";

export interface Region { matrix: Float32Array; centre: [number, number, number] }

export function readRegions(g: Group): Map<number, Region> {
  const out = new Map<number, Region>();
  const es = g.ofType(T.regions);
  const P = new Pointers(g);
  for (const e of es) {
    if (e.size === 80) continue;
    const b = g.bytes(e);
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    const mask = dv.getUint32(0, true);
    if (4 + (mask + 1) * 8 > e.size) continue;
    for (let s = 0; s <= mask; s++) {
      const key = dv.getUint32(4 + s * 8, true);
      if (!key) continue;
      const t = P.at(e.block, e.offset + 8 + s * 8);
      if (!t) continue;
      const blk = g.block(t.block);
      const rv = new DataView(blk.buffer, blk.byteOffset + t.offset, 80);
      const matrix = new Float32Array(16);
      for (let i = 0; i < 16; i++) matrix[i] = rv.getFloat32(i * 4, true);
      out.set(key >>> 0, { matrix, centre: [rv.getFloat32(64, true), rv.getFloat32(68, true), rv.getFloat32(72, true)] });
    }
  }
  return out;
}
