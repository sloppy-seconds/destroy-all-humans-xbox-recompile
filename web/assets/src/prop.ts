// A prop: an object the game attaches to a character, built from a type record by the
// prop base constructor 0x0010AE50 (14 callers; the jetpack's movement object is one,
// issues/041). Everything here is read the way that code reads it:
//
// - the type record (kind 0x1D9D48EC) +0x18: a list, a count then pointers to Lods; the
//   constructor picks one through the game's RNG (0x000D4290 on 0x278A58) when there
//   are several, and builds the prop's animated object from it (0x001092A0). +0x1C is
//   a name, 0 for the default 0xB8586215.
// - the Lod's clip table: the Lod load method 0x000F2F10 fetches the `animation`
//   record named at Lod +0xE4 and files it under the Lod's name (0x000CE770). The
//   record has a skin clip table's layout (anim.ts clipTable).
// - the model: the Lod's top detail (Lod +0xC0, its details) is a `model` named like
//   the Lod. Its +0xC0 is its hierarchy (kind 0xBA81AC90, filed under its name by the
//   hierarchy load 0x000E1FC0), +0xC4 its parts (node index, mesh), +0xCC its own clip
//   table, which the model load 0x000F71D0 files under the model's name - the same
//   key as the Lod's, and for the jetpack the same eight clip records.
// - the message table (PropType records, read on the jetpack's 22A0C6A1): +0x1D0 a
//   count, then (message crc, pointer to a response list); a list is a count, then
//   12-byte items { kind, crc, node }. `announce` (0x001095A0) hands a message to the
//   dispatcher 0x0010CD40, which acts on the items; what each kind does is being read
//   (issues/041), so the items are returned raw.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Pointers } from "./reloc.ts";
import { T } from "./types.ts";
import { clipTable, type Clip } from "./anim.ts";
import { hierarchy, lodTop, type HNode } from "./objects.ts";

const view = (g: Group, block: number) => { const b = g.block(block); return new DataView(b.buffer, b.byteOffset, b.byteLength); };

/** The Lods a prop type can be built from (type record +0x18). */
export function propLods(g: Group, p: Pointers, type: Entry): Entry[] {
  const list = p.at(type.block, type.offset + 0x18);
  if (!list) return [];
  const n = view(g, list.block).getUint32(list.offset, true);
  const out: Entry[] = [];
  for (let i = 0; i < n && i < 64; i++) {
    const t = p.at(list.block, list.offset + 4 + 4 * i);
    const e = t && g.sortedIn(t.block).find((x) => x.offset === t.offset && (x.type >>> 0) === (T.lod >>> 0));
    if (e) out.push(e);
  }
  return out;
}

/** A Lod's clip table (Lod +0xE4 names an `animation` record). */
export function lodClips(g: Group, p: Pointers, lod: Entry): Clip[] {
  const name = view(g, lod.block).getUint32(lod.offset + 0xe4, true);
  const rec = name ? g.find(T.animation, name) : undefined;
  return rec ? clipTable(g, p, rec) : [];
}

export interface PropPart { readonly node: number; readonly mesh: Entry }

/** What a prop's Lod builds: the skeleton, the rigid parts on it, the clips. */
export interface PropModel {
  readonly lod: Entry;
  readonly model: Entry;
  readonly nodes: HNode[];
  readonly parts: PropPart[];
  readonly clips: Clip[];
}

export function propModel(g: Group, p: Pointers, lod: Entry): PropModel | null {
  const model = lodTop(g, p, lod);
  if (!model || (model.type >>> 0) !== (T.model >>> 0)) return null;
  const mv = view(g, model.block);
  const list = p.at(model.block, model.offset + 0xc4);
  const n = mv.getUint32(model.offset + 0xc8, true);
  const parts: PropPart[] = [];
  if (list && n < 512) {
    const lv = view(g, list.block);
    for (let i = 0; i < n; i++) {
      const m = p.at(list.block, list.offset + 8 * i + 4);
      const mesh = m && g.sortedIn(m.block).find((e) => e.offset === m.offset);
      if (mesh) parts.push({ node: lv.getUint32(list.offset + 8 * i, true), mesh });
    }
  }
  const table = p.at(model.block, model.offset + 0xcc);
  return { lod, model, nodes: hierarchy(g, p, model), parts, clips: table ? clipTable(g, p, table) : lodClips(g, p, lod) };
}

export interface PropItem { readonly kind: number; readonly crc: number; readonly node: number }

/** A PropType record's message table (+0x1D0): message crc -> response items. */
export function propMessages(g: Group, p: Pointers, type: Entry): Map<number, PropItem[]> {
  const v = view(g, type.block);
  const n = v.getUint32(type.offset + 0x1d0, true);
  const out = new Map<number, PropItem[]>();
  if (n > 256) return out;
  for (let i = 0; i < n; i++) {
    const msg = v.getUint32(type.offset + 0x1d4 + 8 * i, true);
    const l = p.at(type.block, type.offset + 0x1d8 + 8 * i);
    if (!l) continue;
    const lv = view(g, l.block);
    const c = lv.getUint32(l.offset, true);
    const items: PropItem[] = [];
    for (let k = 0; k < c && k < 64; k++) {
      const o = l.offset + 4 + 12 * k;
      items.push({ kind: lv.getUint32(o, true), crc: lv.getUint32(o + 4, true), node: lv.getUint32(o + 8, true) });
    }
    out.set(msg, items);
  }
  return out;
}
