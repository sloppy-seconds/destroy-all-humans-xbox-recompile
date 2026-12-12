// The string table (record type 0xD2BB2C13; docs/formats/assets.md, "String table"):
// text the GUI shows for a "#key" (0x1013E0 -> 0x101340, lookup 0x0F84A0).
//
//   +0          mask (0x1FFF)
//   +4          (mask + 1) slots of 8 bytes: key CRC (0 = empty), pointer to the value
// Lookup (0x19E6E0): slot = crc & mask, then linear probing until the key or an empty
// slot. The key is the text after '#'.
//
// A value starts with 2 bytes, then the encoded text (0x0F8250). Bits are read low bit
// first. A 16-bit header gives the decoded length in bytes; then, until it is reached:
//   0, n (5 bits) + 1 literal bytes of 8 bits each
//   1, n (5 bits) + 4 bytes copied from the dictionary at a 15-bit position
// The dictionary is the value of the key 0xBC1CE7A7 (from +2). If its bytes +3 or +5
// are not 0, each decoded byte is one character; otherwise the bytes are UTF-16.
// With no dictionary a value is UTF-16 as stored.

import type { Group } from "./group.ts";
import { Pointers } from "./reloc.ts";
import { stringCrc } from "./crc.ts";

export const T_STRINGS = 0xd2bb2c13;
const DICT_KEY = 0xbc1ce7a7;

class Bits {
  private p: number;
  private mask = 1;
  private readonly b: Uint8Array;
  constructor(b: Uint8Array, p: number) { this.b = b; this.p = p; }
  bit(): number {
    if (this.mask === 0x100) { this.p++; this.mask = 1; }
    const v = this.b[this.p] & this.mask;
    this.mask <<= 1;
    return v ? 1 : 0;
  }
  read(n: number): number {
    let v = 0;
    for (let i = 0; i < n; i++) v |= this.bit() << i;
    return v >>> 0;
  }
}

export class StringTable {
  private readonly b: Uint8Array;
  private readonly dv: DataView;
  private readonly mask: number;
  private readonly values = new Map<number, number>();   // slot -> value offset in the record
  private readonly dict: number | undefined;
  private readonly narrow: boolean;

  constructor(g: Group) {
    const e = g.dir.entries.find((x) => (x.type >>> 0) === T_STRINGS);
    if (!e) throw new Error("no string table in this group");
    this.b = g.bytes(e);
    this.dv = new DataView(this.b.buffer, this.b.byteOffset, this.b.byteLength);
    this.mask = this.dv.getUint32(0, true);
    const P = new Pointers(g);
    for (let s = 0; s <= this.mask; s++) {
      if (!this.dv.getUint32(4 + s * 8, true)) continue;
      const t = P.at(e.block, e.offset + 4 + s * 8 + 4);
      if (t && t.block === e.block) this.values.set(s, t.offset - e.offset);
    }
    const ds = this.slot(DICT_KEY);
    this.dict = ds >= 0 ? this.values.get(ds) : undefined;
    this.narrow = this.dict !== undefined && (this.b[this.dict + 3] !== 0 || this.b[this.dict + 5] !== 0);
  }

  get size(): number { return this.values.size; }

  private slot(crc: number): number {
    for (let i = 0, s = crc & this.mask; i <= this.mask; i++, s = (s + 1) & this.mask) {
      const k = this.dv.getUint32(4 + s * 8, true);
      if (!k) return -1;
      if (k === crc) return s;
    }
    return -1;
  }

  /** the text for `key` (with or without its leading '#'), or undefined */
  get(key: string): string | undefined {
    const k = key.startsWith("#") ? key.slice(1) : key;
    const s = this.slot(stringCrc(k) >>> 0);
    const v = s >= 0 ? this.values.get(s) : undefined;
    return v === undefined ? undefined : this.decode(v);
  }

  /** the text whose key's CRC is `crc` (a thought's line: assets/src/thoughts.ts) */
  byCrc(crc: number): string | undefined {
    const s = this.slot(crc >>> 0);
    const v = s >= 0 ? this.values.get(s) : undefined;
    return v === undefined ? undefined : this.decode(v);
  }

  /** decode the value at `v` (every slot: for checks) */
  decodeSlot(s: number): string | undefined {
    const v = this.values.get(s);
    return v === undefined ? undefined : this.decode(v);
  }
  slots(): number[] { return [...this.values.keys()]; }

  private decode(v: number): string {
    if (this.dict === undefined) {
      const n = this.dv.getUint16(v, true);
      let out = "";
      for (let i = 0; i < n / 2; i++) out += String.fromCharCode(this.dv.getUint16(v + 2 + i * 2, true));
      return out.replace(/\0+$/, "");
    }
    const r = new Bits(this.b, v + 2);
    const len = r.read(16);
    const out = new Uint8Array(len);
    let o = 0;
    while (o < len) {
      if (r.bit() === 0) {
        const n = r.read(5) + 1;
        for (let i = 0; i < n && o < len; i++) out[o++] = r.read(8);
      } else {
        const n = r.read(5) + 4;
        const pos = r.read(15);
        for (let i = 0; i < n && o < len; i++) out[o++] = this.b[this.dict + 2 + pos + i];
      }
    }
    let s = "";
    if (this.narrow) for (const c of out) s += String.fromCharCode(c);
    else for (let i = 0; i + 1 < len; i += 2) s += String.fromCharCode(out[i] | (out[i + 1] << 8));
    return s.replace(/\0+$/, "");
  }
}
