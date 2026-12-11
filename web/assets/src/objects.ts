// Placed game objects (docs/formats/assets.md, "Objects"): buildings, trees, props.
// Each is an 84-byte record, used in place, in unnamed data after other records:
//
//   +0x00  0 or 1 on disc (the class's vtable once loaded); see `kind`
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
  /** the record's +0x00 on disc: 0 for most; 1 for a few (20 on the farm) that the
   *  game draws but never runs through the per-frame visibility check of the rest */
  readonly kind: 0 | 1;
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
      if (s < 0 || s + 84 > b.length || dv.getUint32(s, true) > 1) continue;
      const q = [0, 1, 2, 3].map((k) => dv.getInt16(s + 0x1c + 2 * k, true) / 32767) as [number, number, number, number];
      if (Math.abs(Math.hypot(...q) - 1) > 0.01) continue;
      const position = [0, 1, 2].map((k) => dv.getFloat32(s + 0x10 + 4 * k, true)) as [number, number, number];
      if (!position.every((v) => Number.isFinite(v) && Math.abs(v) < 1e5)) continue;
      out.push({ at: { block: bi, offset: s }, position, rotation: q, scale: dv.getFloat32(s + 0x24, true),
                kind: dv.getUint32(s, true) as 0 | 1, type, lod: lodOf(type) });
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

/** A 4x4 matrix, row-major, column vectors (three.js `Matrix4.set` order). */
export type Mat4 = number[];

const mul = (a: Mat4, b: Mat4): Mat4 => {
  const o = new Array<number>(16).fill(0);
  for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) for (let k = 0; k < 4; k++) o[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
  return o;
};

/** Translation, rotation (unit quaternion x y z w), uniform scale. */
export function trs(p: readonly number[], q: readonly number[], s: number): Mat4 {
  const [x, y, z, w] = q;
  return [
    (1 - 2 * (y * y + z * z)) * s, 2 * (x * y - z * w) * s, 2 * (x * z + y * w) * s, p[0],
    2 * (x * y + z * w) * s, (1 - 2 * (x * x + z * z)) * s, 2 * (y * z - x * w) * s, p[1],
    2 * (x * z - y * w) * s, 2 * (y * z + x * w) * s, (1 - 2 * (x * x + y * y)) * s, p[2],
    0, 0, 0, 1,
  ];
}

/** One node of a model's or skin's hierarchy (record at model +0xC0; nodes are 56
 *  bytes from its +0x08 pointer, count in the low half of its +0x0C). */
export interface HNode {
  readonly name: number;
  readonly parent: number;   // a node name, 0 for the root
  readonly local: Mat4;      // position +0x14, quaternion +0x20, scale +0x30 (-1 mirrors)
}

export function hierarchy(g: Group, p: Pointers, rec: Entry): HNode[] {
  const h = p.at(rec.block, rec.offset + 0xc0);
  if (!h) return [];
  const hv = view(g, h.block);
  const n = hv.getUint32(h.offset + 0xc, true) & 0xffff;
  const arr = p.at(h.block, h.offset + 8);
  if (!arr || n > 512) return [];
  const av = view(g, arr.block);
  const out: HNode[] = [];
  for (let i = 0; i < n; i++) {
    const o = arr.offset + 0x38 * i;
    const f = (x: number) => av.getFloat32(o + x, true);
    out.push({
      name: av.getUint32(o + 4, true), parent: av.getUint32(o + 8, true),
      local: trs([f(0x14), f(0x18), f(0x1c)], [f(0x20), f(0x24), f(0x28), f(0x2c)], f(0x30)),
    });
  }
  return out;
}

/** Each node's transform relative to the model (the chain of parents' locals). */
export function poses(nodes: readonly HNode[]): Mat4[] {
  const index = new Map(nodes.map((nd, i) => [nd.name, i]));
  const done: (Mat4 | undefined)[] = [];
  const pose = (i: number, depth: number): Mat4 => {
    if (done[i]) return done[i]!;
    const pi = nodes[i].parent ? index.get(nodes[i].parent) : undefined;
    const m = pi === undefined || pi === i || depth > 64 ? nodes[i].local : mul(pose(pi, depth + 1), nodes[i].local);
    return (done[i] = m);
  };
  return nodes.map((_, i) => pose(i, 0));
}

/** A model's parts (model +0xC4, 8-byte items: node index, mesh; count +0xC8), each
 *  with its rest pose relative to the object. */
export function modelParts(g: Group, p: Pointers, model: Entry): { mesh: Entry; pose: Mat4 }[] {
  const ps = poses(hierarchy(g, p, model));
  const list = p.at(model.block, model.offset + 0xc4);
  const n = view(g, model.block).getUint32(model.offset + 0xc8, true);
  if (!list || n > 512) return [];
  const lv = view(g, list.block);
  const out: { mesh: Entry; pose: Mat4 }[] = [];
  for (let i = 0; i < n; i++) {
    const node = lv.getUint32(list.offset + 8 * i, true);
    const m = p.at(list.block, list.offset + 8 * i + 4);
    const mesh = m && g.sortedIn(m.block).find((e) => e.offset === m.offset);
    if (mesh && ps[node]) out.push({ mesh, pose: ps[node] });
  }
  return out;
}

/** A model's attach points (the hierarchy record's +0x18 list, count +0x1C; 0x44-byte
 *  items): name CRC, the node it hangs from (+6, a short), a 3x4 row-major matrix
 *  with the translation in the last column (+8), and a size (+0x38 width, +0x3C
 *  height, +0x40 depth). The HUD's bar code finds one by name and lays its blips
 *  along it (0x5FE50, 0x5F840). */
export interface Locator {
  readonly name: number;
  readonly node: number;
  readonly matrix: Mat4;
  readonly size: readonly [number, number, number];
}

export function locators(g: Group, p: Pointers, rec: Entry): Locator[] {
  const h = p.at(rec.block, rec.offset + 0xc0);
  if (!h) return [];
  const n = view(g, h.block).getUint32(h.offset + 0x1c, true);
  const list = p.at(h.block, h.offset + 0x18);
  if (!list || n > 256) return [];
  const v = view(g, list.block);
  const out: Locator[] = [];
  for (let i = 0; i < n; i++) {
    const o = list.offset + 0x44 * i;
    const f = (k: number) => v.getFloat32(o + 8 + 4 * k, true);
    out.push({
      name: v.getUint32(o, true), node: v.getInt16(o + 6, true),
      matrix: [f(0), f(1), f(2), f(3), f(4), f(5), f(6), f(7), f(8), f(9), f(10), f(11), 0, 0, 0, 1],
      size: [f(12), f(13), f(14)],
    });
  }
  return out;
}

function view(g: Group, block: number): DataView {
  const b = g.block(block);
  return new DataView(b.buffer, b.byteOffset, b.byteLength);
}
