// A group's directory, `<group>.dir` (docs/formats/assets.md). Layouts only; the
// player's disc supplies the content.
//
//   header   u32 magic 0x48BBC7FA, u32 version 2, u32 packages, u32 blocks,
//            u32 entries, u32 0, u32 section[9]
//   section 0  u32 count, then char[260] package names ("resident", ...)
//   section 1  u32 count, then 40-byte block records
//   section 2  u32 count, then 24-byte entries: type crc, name crc, block, offset,
//              size, flags
//   section 7  per block (its record's word 3 points here): u32 count, then the
//              indices of the entries stored in it
//   sections 3-6, 8: not yet read.

export const DIR_MAGIC = 0x48bbc7fa;

export interface Block {
  readonly index: number;
  /** index into Dir.packages */
  readonly pkg: number;
  /** byte offset in the package file */
  readonly offset: number;
  /** bytes it takes in the file; equal to `size` when stored unpacked */
  readonly packed: number;
  /** bytes once unpacked */
  readonly size: number;
  /** word 3: where its entry list starts in the .dir */
  readonly listOffset: number;
  /** word 4. Low half: where the block's relocation table is (src/reloc.ts): -2
   *  or 0 none, negative: that many bytes before the block's end, else the index of the
   *  block that holds it. High half 0xFFC0 in every block seen. */
  readonly word4: number;
}

export interface Entry {
  readonly index: number;
  readonly type: number;
  readonly name: number;
  readonly block: number;
  readonly offset: number;
  readonly size: number;
  readonly flags: number;
}

export interface Dir {
  readonly version: number;
  readonly packages: readonly string[];
  readonly blocks: readonly Block[];
  readonly entries: readonly Entry[];
  /** the 8-byte stamp that ends the .dir (and each package) */
  readonly stamp: Uint8Array;
}

export class DirError extends Error {}

export function parseDir(bytes: Uint8Array): Dir {
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const u32 = (o: number) => {
    if (o + 4 > bytes.length) throw new DirError(`read past the end at ${o}`);
    return dv.getUint32(o, true);
  };
  if (u32(0) !== DIR_MAGIC) throw new DirError("not a group directory");
  const version = u32(4), npk = u32(8), nblocks = u32(12), nentries = u32(16);
  const section = Array.from({ length: 9 }, (_, i) => u32(24 + 4 * i));

  const names = section[0];
  if (u32(names) !== npk) throw new DirError("package count disagrees with the header");
  const packages: string[] = [];
  for (let i = 0; i < npk; i++) {
    const s = bytes.subarray(names + 4 + 260 * i, names + 4 + 260 * (i + 1));
    const z = s.indexOf(0);
    packages.push(String.fromCharCode(...s.subarray(0, z < 0 ? s.length : z)));
  }

  if (u32(section[1]) !== nblocks) throw new DirError("block count disagrees with the header");
  const blocks: Block[] = [];
  for (let i = 0; i < nblocks; i++) {
    const o = section[1] + 4 + 40 * i;
    const w0 = u32(o);
    blocks.push({ index: i, pkg: w0 & 7, packed: w0 >>> 3, offset: u32(o + 4), size: u32(o + 8),
                  listOffset: u32(o + 12), word4: u32(o + 16) });
  }

  if (u32(section[2]) !== nentries) throw new DirError("entry count disagrees with the header");
  const entries: Entry[] = [];
  for (let i = 0; i < nentries; i++) {
    const o = section[2] + 4 + 24 * i;
    entries.push({ index: i, type: u32(o), name: u32(o + 4), block: u32(o + 8), offset: u32(o + 12),
                   size: u32(o + 16), flags: u32(o + 20) });
  }
  return { version, packages, blocks, entries, stamp: bytes.slice(bytes.length - 8) };
}

/** The entries a block's list (section 7) names, in order. */
export function blockEntries(bytes: Uint8Array, b: Block): number[] {
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const n = dv.getUint32(b.listOffset, true);
  return Array.from({ length: n }, (_, i) => dv.getUint32(b.listOffset + 4 + 4 * i, true));
}
