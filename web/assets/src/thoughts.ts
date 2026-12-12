// Thoughts: what a mind read plays (record type 0xED5F16B8; loaded by the script binding
// thoughts.Load, 0x0970C0; looked up by 0x097200 for the scan, 0x0A1AF0).
//
//   +0x00  -> the types table   (keyed by a target type's name CRC: the type record's +0x08)
//   +0x04  -> the tags table    (keyed by a target's instance tag)
//   +0x08  -> a third table, not read
// A table: +0 its mask, then (mask + 1) slots of 12 bytes from +4: the key's CRC (0 =
// empty), a pointer to its options, a pointer to a number map (GetTypeThought(type, n);
// not read). A slot is found at (crc & mask), probing on to the next slot.
// Options: a count, then that many pairs of words: a cue's name CRC (the voice; the
// audio group's cues, assets/src/audio.ts) and the line's: the CRC of a string table
// key (assets/src/strings.ts; the startup table holds 164 of the farm's 169), the text
// the game shows in a box while the voice plays.
//
// Checked on the farm: one record, a types table of 64 slots, a tags table of 32; the
// cow's type has 4 options, all on one cue of 10 sounds.

import type { Group } from "./group.ts";
import type { Pointers } from "./reloc.ts";

export const T_THOUGHTS = 0xed5f16b8;

export interface Thought {
  /** the voice: a cue's name CRC */
  readonly cue: number;
  /** the thought's line: a key of the string table (startup/e) by its CRC */
  readonly line: number;
}

export interface Thoughts {
  readonly types: ReadonlyMap<number, readonly Thought[]>;
  readonly tags: ReadonlyMap<number, readonly Thought[]>;
}

/** The group's thoughts, or null when it has none. */
export function readThoughts(g: Group, p: Pointers): Thoughts | null {
  const rec = g.ofType(T_THOUGHTS)[0];
  if (!rec) return null;
  const dv = (block: number) => { const b = g.block(block); return new DataView(b.buffer, b.byteOffset, b.byteLength); };
  const table = (field: number): Map<number, Thought[]> => {
    const out = new Map<number, Thought[]>();
    const t = p.at(rec.block, rec.offset + field);
    if (!t) return out;
    const v = dv(t.block);
    const mask = v.getUint32(t.offset, true);
    if (mask > 0xffff) return out;
    for (let i = 0; i <= mask; i++) {
      const s = t.offset + 4 + 12 * i;
      const crc = v.getUint32(s, true) >>> 0;
      const o = crc ? p.at(t.block, s + 4) : undefined;
      if (!o) continue;
      const ov = dv(o.block);
      const n = ov.getUint32(o.offset, true);
      const list: Thought[] = [];
      for (let k = 0; k < n && k < 256; k++)
        list.push({ cue: ov.getUint32(o.offset + 4 + 8 * k, true) >>> 0, line: ov.getUint32(o.offset + 8 + 8 * k, true) >>> 0 });
      out.set(crc, list);
    }
    return out;
  };
  return { types: table(0), tags: table(4) };
}
