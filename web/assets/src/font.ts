// A `font` record: a glyph table and its page materials (docs/formats/assets.md, "Fonts").
//
//   +0   pointer to the page list (at the record's end): `pages` material pointers
//   +4   pages
//   +8   not yet read
//   +12  u16 line height (the high half has held the same value in every font seen)
//   +16  0x1FF: the table's mask; the table has 512 slots of 16 bytes from +20
// A glyph is in slot (code & 0x1FF), with its code in the slot's first word (0: empty).
//   +4   x0 (u16), y0 (u16)     the glyph's box in its page, in texels
//   +8   x1 (u16), y1 (u16)
//   +12  advance (u8), - (u8), top: offset below the line's top (u8), page (u8)
// Every glyph on the disc is in its slot and inside its page.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Materials } from "./material.ts";

export interface Glyph {
  code: number;
  x0: number; y0: number; x1: number; y1: number;
  advance: number; top: number; page: number;
}

export interface Font {
  lineHeight: number;
  pages: (Entry | undefined)[];
  glyphs: Map<number, Glyph>;
}

export const FONT_SLOTS = 512;

export function readFont(g: Group, e: Entry, mats: Materials): Font {
  const b = g.bytes(e);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const npages = dv.getUint32(4, true);
  const list = mats.ptr.at(e.block, e.offset);
  const pages = list && npages <= 16
    ? mats.ptr.array(list.block, list.offset, npages).map((t) => (t ? mats.entryAt(t) : undefined))
    : [];
  const glyphs = new Map<number, Glyph>();
  const mask = dv.getUint32(16, true);
  for (let i = 0; i <= mask && 20 + i * 16 + 16 <= b.length; i++) {
    const o = 20 + i * 16;
    const code = dv.getUint32(o, true);
    if (!code || (code & mask) !== i) continue;
    const c = dv.getUint32(o + 12, true);
    glyphs.set(code, {
      code,
      x0: dv.getUint16(o + 4, true), y0: dv.getUint16(o + 6, true),
      x1: dv.getUint16(o + 8, true), y1: dv.getUint16(o + 10, true),
      advance: c & 0xff, top: (c >>> 16) & 0xff, page: c >>> 24,
    });
  }
  return { lineHeight: dv.getUint16(12, true), pages, glyphs };
}
