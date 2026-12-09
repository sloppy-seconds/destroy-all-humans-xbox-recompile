// Pointer relocations (docs/formats/assets.md, "Relocations"). Records are used in
// place, and every pointer field in them is zero on disc: when a group is entered the
// game (0x19EC10, 0x19EAE0) writes each one from the block's relocation table.
//
// Where the table is: the low half of the block descriptor's word 4, signed. -2 or 0:
// the block has none. Other negative n: the table is the block's last -n bytes.
// Otherwise: the whole of block n is the table.
//
//   +0   u32 0x73934FB2
//   +4   u32 inner count
//   +8   u32 outer count
//   +12  five words, not read
//   +32  inner entries, 8 bytes: field offset, target offset (same block)
//        outer entries, 12 bytes: field offset, block index, target offset
// A field becomes the target block's base plus the target offset.

import type { Group } from "./group.ts";

export const RELOC_MAGIC = 0x73934fb2;

export interface Target { readonly block: number; readonly offset: number }

export class RelocError extends Error {}

/** One block's relocations: field offset -> target. Null when the block has none. */
export function relocations(g: Group, block: number): Map<number, Target> | null {
  const b = g.dir.blocks[block];
  const where = (b.word4 << 16) >> 16;
  if (where === -2 || where === 0) return null;
  let t: Uint8Array;
  if (where < 0) {
    const data = g.block(block);
    t = data.subarray(data.length + where);
  } else {
    t = g.block(where);
  }
  const dv = new DataView(t.buffer, t.byteOffset, t.byteLength);
  if (t.length < 32 || dv.getUint32(0, true) !== RELOC_MAGIC)
    throw new RelocError(`block ${block}: no relocation table where word 4 says`);
  const inner = dv.getUint32(4, true), outer = dv.getUint32(8, true);
  if (32 + 8 * inner + 12 * outer > t.length) throw new RelocError(`block ${block}: relocation table runs past its end`);
  const out = new Map<number, Target>();
  for (let i = 0; i < inner; i++) {
    const o = 32 + 8 * i;
    out.set(dv.getUint32(o, true), { block, offset: dv.getUint32(o + 4, true) });
  }
  for (let i = 0; i < outer; i++) {
    const o = 32 + 8 * inner + 12 * i;
    out.set(dv.getUint32(o, true), { block: dv.getUint32(o + 4, true), offset: dv.getUint32(o + 8, true) });
  }
  return out;
}

/** Relocations for a whole group, read per block on demand. */
export class Pointers {
  private readonly g: Group;
  private readonly cache = new Map<number, Map<number, Target> | null>();
  constructor(g: Group) { this.g = g; }

  /** What the pointer field at `offset` in `block` points to, if anything. */
  at(block: number, offset: number): Target | undefined {
    let m = this.cache.get(block);
    if (m === undefined) { m = relocations(this.g, block); this.cache.set(block, m); }
    return m?.get(offset);
  }

  /** Every relocated field of a block: field offset -> target. */
  all(block: number): ReadonlyMap<number, Target> {
    let m = this.cache.get(block);
    if (m === undefined) { m = relocations(this.g, block); this.cache.set(block, m); }
    return m ?? new Map();
  }

  /** `count` consecutive pointer fields from `offset`; missing ones are undefined. */
  array(block: number, offset: number, count: number): (Target | undefined)[] {
    return Array.from({ length: count }, (_, i) => this.at(block, offset + 4 * i));
  }
}
