// Placed game objects (docs/formats/assets.md, "Objects"): buildings, trees, props.
// Each is an 84-byte record, used in place, in unnamed data after other records:
//
//   +0x00  0 on disc (the class's vtable once loaded)
//   +0x04  a number, +0x08 and +0x0C two words (0x5FC on the farm)
//   +0x10  position, 3 f32, world space
//   +0x1C  rotation: a unit quaternion, 4 x int16 / 32767, x y z w
//   +0x24  uniform scale, f32
//   +0x3C  pointer (relocated) to its `type` record
//   +0x50  a pointer into the same data
// The type names what is drawn: a relocated pointer in the type record to a `Lod`.
// Checked on the farm route: the 746 objects the game ran are all such records
// byte for byte, and every Lod draw of theirs located in world space sits on one
// (9,872 of 9,872), rotated and scaled as these fields say.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import { T } from "./types.ts";
import type { Pointers, Target } from "./reloc.ts";

export interface GameObject {
  readonly at: Target;
  readonly position: [number, number, number];
  readonly rotation: [number, number, number, number];
  readonly scale: number;
  readonly type: Entry;
  /** the Lod the type points to, if any */
  readonly lod?: Entry;
}

export function objects(g: Group, p: Pointers): GameObject[] {
  const byAt = new Map<string, Entry>();
  for (const e of g.dir.entries) byAt.set(`${e.block}:${e.offset}`, e);
  const lodOfType = new Map<number, Entry | undefined>();
  const lodOf = (t: Entry) => {
    if (!lodOfType.has(t.index)) {
      let found: Entry | undefined;
      for (let f = t.offset; f < t.offset + t.size && !found; f += 4) {
        const x = p.at(t.block, f);
        const e = x && byAt.get(`${x.block}:${x.offset}`);
        if (e && e.type === T.lod) found = e;
      }
      lodOfType.set(t.index, found);
    }
    return lodOfType.get(t.index);
  };
  const out: GameObject[] = [];
  for (let bi = 0; bi < g.dir.blocks.length; bi++) {
    const rel = p.all(bi);
    if (!rel.size) continue;
    const b = g.block(bi);
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    for (const [field, tgt] of rel) {
      const type = byAt.get(`${tgt.block}:${tgt.offset}`);
      if (!type || type.type !== T.type) continue;
      const s = field - 0x3c;
      if (s < 0 || s + 84 > b.length || dv.getUint32(s, true) !== 0) continue;
      const q = [0, 1, 2, 3].map((k) => dv.getInt16(s + 0x1c + 2 * k, true) / 32767) as [number, number, number, number];
      if (Math.abs(Math.hypot(...q) - 1) > 0.01) continue;
      const position = [0, 1, 2].map((k) => dv.getFloat32(s + 0x10 + 4 * k, true)) as [number, number, number];
      if (!position.every((v) => Number.isFinite(v) && Math.abs(v) < 1e5)) continue;
      out.push({ at: { block: bi, offset: s }, position, rotation: q, scale: dv.getFloat32(s + 0x24, true), type, lod: lodOf(type) });
    }
  }
  return out;
}

/** A Lod's top-detail child: the first of its children (relocated list at +0xC0). */
export function lodTop(g: Group, p: Pointers, lod: Entry): Entry | undefined {
  const list = p.at(lod.block, lod.offset + 0xc0);
  const first = list && p.at(list.block, list.offset);
  if (!first) return undefined;
  return g.sortedIn(first.block).find((e) => e.offset === first.offset);
}
