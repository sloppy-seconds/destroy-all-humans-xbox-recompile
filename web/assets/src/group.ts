// One group (a level, the menus, ...): its directory and its packages, with blocks
// unpacked on demand.

import { type Block, type Dir, type Entry, parseDir } from "./dir.ts";
import { unpack } from "./unpack.ts";

export class Group {
  readonly dir: Dir;
  readonly dirBytes: Uint8Array;
  private readonly packages: ReadonlyMap<string, Uint8Array>;
  private readonly cache = new Map<number, Uint8Array>();
  private readonly byName = new Map<string, Entry>();

  /** `packages`: file contents by package name ("resident", "discard", "stream"). */
  constructor(dirBytes: Uint8Array, packages: ReadonlyMap<string, Uint8Array>) {
    this.dirBytes = dirBytes;
    this.dir = parseDir(dirBytes);
    this.packages = packages;
    for (const e of this.dir.entries) this.byName.set(key(e.type, e.name), e);
  }

  /** The block's bytes, unpacked. */
  block(i: number): Uint8Array {
    let b = this.cache.get(i);
    if (b) return b;
    const blk: Block = this.dir.blocks[i];
    const name = this.dir.packages[blk.pkg];
    const file = this.packages.get(name);
    if (!file) throw new Error(`package ${name} not supplied`);
    if (blk.packed === blk.size) {
      if (blk.offset + blk.size > file.length) throw new Error(`block ${i} runs past ${name}.pkg`);
      b = file.subarray(blk.offset, blk.offset + blk.size);
    } else {
      b = unpack(file, blk.offset, blk.size);
    }
    this.cache.set(i, b);
    return b;
  }

  /** An entry's bytes (`size` of them, at its offset in its block). */
  bytes(e: Entry, extra = 0): Uint8Array {
    const b = this.block(e.block);
    return b.subarray(e.offset, Math.min(b.length, e.offset + e.size + extra));
  }

  find(type: number, name: number): Entry | undefined {
    return this.byName.get(key(type, name));
  }

  ofType(type: number): Entry[] {
    return this.dir.entries.filter((e) => e.type === type >>> 0);
  }

  /** Entries in one block, sorted by offset: a record's extent is up to the next. */
  sortedIn(block: number): Entry[] {
    return this.dir.entries.filter((e) => e.block === block).sort((a, b) => a.offset - b.offset);
  }

  /** Release unpacked blocks. */
  drop(): void {
    this.cache.clear();
  }
}

const key = (type: number, name: number) => `${type >>> 0}:${name >>> 0}`;
