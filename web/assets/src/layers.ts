// Layers (docs/formats/assets.md, "Layers"): sets of placed objects that mission
// scripts switch on by name (mission.StartLayer / <object>.StartLayer, docs/lua-api.md).
// An object in a layer is not live until its layer is started (and then only once the
// layer manager brings it in); an object in no layer is live from the start.
//
// The level's layer table is the record of type 0xFE55FFAF: +4 the count, +8 that many
// relocated pointers to layer definitions, the manager's [+0x50]. A definition: +0 the
// name's CRC, +4 and +8 written when it starts, +0x14 the entry count, +0x18 the
// entries (relocated pointers). Entries are placed objects (src/objects.ts) or records
// of another class, not read.

import type { Group } from "./group.ts";
import type { Pointers, Target } from "./reloc.ts";

export const LAYER_TABLE = 0xfe55ffaf;

export interface Layer {
  /** the layer's name CRC */
  readonly name: number;
  /** its entries that are placed objects (where their records are) */
  readonly objects: Target[];
  /** its other entries */
  readonly others: number;
}

/** The level's layers. `isObject` says whether a record is a placed object. */
export function layers(g: Group, p: Pointers, isObject: (t: Target) => boolean): Layer[] {
  const out: Layer[] = [];
  for (const t of g.ofType(LAYER_TABLE)) {
    const b = g.block(t.block);
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    const n = dv.getUint32(t.offset + 4, true);
    for (let i = 0; i < n && i < 4096; i++) {
      const d = p.at(t.block, t.offset + 8 + 4 * i);
      if (!d) continue;
      const db = g.block(d.block);
      const dd = new DataView(db.buffer, db.byteOffset, db.byteLength);
      const count = dd.getUint32(d.offset + 0x14, true);
      const objects: Target[] = [];
      let others = 0;
      for (let k = 0; k < count && k < 65536; k++) {
        const e = p.at(d.block, d.offset + 0x18 + 4 * k);
        if (e && isObject(e)) objects.push(e); else others++;
      }
      out.push({ name: dd.getUint32(d.offset, true), objects, others });
    }
  }
  return out;
}
