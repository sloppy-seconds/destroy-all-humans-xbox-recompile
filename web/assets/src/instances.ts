// An `instances` record: one small mesh drawn many times (docs/formats/assets.md,
// "Instances"). Ground cover on the farm. Its pointers are relocated (src/reloc.ts).
//
//   +0xB4  its material          +0xC0  instance count
//   +0xC4  the instances, 80 bytes: a 3x4 matrix, rows, translation in the fourth
//          column (relative to the placement entry), an RGB colour, a word
//   +0xC8  vertex count (low half), index count (high half)
//   +0xCC  vertices, 24 bytes: position, UV, a word (a copy number: eight copies
//          follow; the first is read)
//   +0xD0  16-bit indices, one triangle strip

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Pointers } from "./reloc.ts";

export interface Instances {
  readonly material?: { block: number; offset: number };
  /** per instance: 12 floats (3x4 rows) */
  readonly transforms: Float32Array[];
  readonly colors: [number, number, number][];
  readonly position: Float32Array;
  readonly uv: Float32Array;
  readonly indices: Uint16Array;
}

export function instances(g: Group, p: Pointers, e: Entry): Instances | null {
  const b = g.block(e.block);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const u32 = (o: number) => dv.getUint32(e.offset + o, true);
  const n = u32(0xc0), counts = u32(0xc8);
  const nv = counts & 0xffff, ni = counts >>> 16;
  const tx = p.at(e.block, e.offset + 0xc4), vx = p.at(e.block, e.offset + 0xcc), ix = p.at(e.block, e.offset + 0xd0);
  if (!tx || !vx || !ix || n > 100000 || !nv || !ni) return null;
  const at = (t: { block: number }) => { const bb = g.block(t.block); return new DataView(bb.buffer, bb.byteOffset, bb.byteLength); };
  const tv = at(tx), vv = at(vx), iv = at(ix);
  const transforms: Float32Array[] = [], colors: [number, number, number][] = [];
  for (let i = 0; i < n; i++) {
    const o = tx.offset + 80 * i;
    transforms.push(Float32Array.from({ length: 12 }, (_, k) => tv.getFloat32(o + 4 * k, true)));
    colors.push([tv.getFloat32(o + 64, true), tv.getFloat32(o + 68, true), tv.getFloat32(o + 72, true)]);
  }
  const position = new Float32Array(3 * nv), uv = new Float32Array(2 * nv);
  for (let i = 0; i < nv; i++) {
    const o = vx.offset + 24 * i;
    for (let k = 0; k < 3; k++) position[3 * i + k] = vv.getFloat32(o + 4 * k, true);
    uv[2 * i] = vv.getFloat32(o + 12, true); uv[2 * i + 1] = vv.getFloat32(o + 16, true);
  }
  const indices = Uint16Array.from({ length: ni }, (_, i) => iv.getUint16(ix.offset + 2 * i, true));
  return { material: p.at(e.block, e.offset + 0xb4), transforms, colors, position, uv, indices };
}
