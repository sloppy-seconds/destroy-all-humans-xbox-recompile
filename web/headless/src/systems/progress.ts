// The progress store (`progress` table; singleton at [0x249AE4], laid out by
// 0x08B3A0). docs/lua-api.md, "Progress store" and "The saved form".
//
// Four arrays sorted by key CRC, fixed capacity. Keys are string_crc(name); the
// names are never stored. The flag means "saved": only flagged entries are written.
import type { Value } from "../vm.ts";
import { lbool } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { flagArg, num, str, type Impl, type System } from "../system.ts";

export type Section = "key" | "f32" | "s32" | "str";
export const CAPACITY: Record<Section, number> = { key: 1024, f32: 384, s32: 128, str: 8 };
/** the stream writer (0x8C0D0) refuses a write that would pass this many bytes */
export const BLOCK_SIZE = 0x2230;
export const SLOTS = 3;
export const SLOT_EMPTY = 1, SLOT_USED = 2, SLOT_CORRUPT = 3;

export interface Entry { crc: number; flag: boolean; value: number | string | undefined }

const SLOT_STATE: Record<number, string> = { [SLOT_EMPTY]: "empty", [SLOT_USED]: "used", [SLOT_CORRUPT]: "corrupt" };

export interface Slot { state: number; a: number; b: number; time: number }

export class Progress implements System {
  readonly name = "progress";
  readonly arrays: Record<Section, Entry[]> = { key: [], f32: [], s32: [], str: [] };
  /** the progress in memory's header: SetInfo's a, b and a time (store +0x3A40..+0x3A48) */
  info = { a: 0, b: 0, time: 0 };
  /** the 16-byte slot records at [0x249AE0] */
  readonly slots: Slot[] = Array.from({ length: SLOTS }, () => ({ state: SLOT_EMPTY, a: 0, b: 0, time: 0 }));
  /** the slots' save files (loadSlots), for the storage flow's Load */
  readonly slotFiles: (Uint8Array | undefined)[] = [];
  /** nonvolatile XC_FACTORY_GAME_REGION; picks the date order (0x0D8340) */
  region = 1;

  // --- the store -------------------------------------------------------------

  private search(s: Section, crc: number): [number, boolean] {
    const a = this.arrays[s];
    let lo = 0, hi = a.length;
    while (lo < hi) {
      const mid = (lo + hi) >> 1;
      if (a[mid].crc < crc) lo = mid + 1; else hi = mid;
    }
    return [lo, lo < a.length && a[lo].crc === crc];
  }

  /** Insert or update; false when the array is full. */
  add(s: Section, name: string, value: number | string | undefined, flag: boolean): boolean {
    const crc = stringCrc(name);
    const [i, found] = this.search(s, crc);
    if (s === "f32" && typeof value === "number") value = Math.fround(value);
    if (s === "s32" && typeof value === "number") value = Math.trunc(value) | 0;
    if (s === "str" && typeof value === "string") value = value.slice(0, 63); // 0xD52A0: 64 bytes with NUL
    if (found) { this.arrays[s][i].value = value; this.arrays[s][i].flag = flag; return true; }
    if (this.arrays[s].length >= CAPACITY[s]) return false;
    this.arrays[s].splice(i, 0, { crc, flag, value });
    return true;
  }
  find(s: Section, name: string): Entry | undefined {
    const [i, found] = this.search(s, stringCrc(name));
    return found ? this.arrays[s][i] : undefined;
  }
  remove(s: Section, name: string): void {
    const [i, found] = this.search(s, stringCrc(name));
    if (found) this.arrays[s].splice(i, 1);
  }
  /** progress.Reset: every array emptied, whatever the flags */
  clear(): void { for (const s of Object.keys(this.arrays) as Section[]) this.arrays[s].length = 0; }

  // --- the saved form (0x8AA70 writes, 0x8B530 reads) --------------------------

  /** The block: per section a u32 count of flagged entries, then the entries.
   *  Throws if it would pass BLOCK_SIZE (the engine's writer drops such writes). */
  serialize(): Uint8Array {
    const out: number[] = [];
    const u32 = (v: number) => { out.push(v & 0xff, (v >>> 8) & 0xff, (v >>> 16) & 0xff, (v >>> 24) & 0xff); };
    const f32 = (v: number) => { const b = new Uint8Array(new Float32Array([v]).buffer); u32(b[0] | b[1] << 8 | b[2] << 16 | b[3] << 24); };
    for (const s of ["key", "f32", "s32", "str"] as Section[]) {
      const e = this.arrays[s].filter((x) => x.flag);
      u32(e.length);
      for (const x of e) {
        u32(x.crc);
        if (s === "f32") f32(Number(x.value ?? 0));
        else if (s === "s32") u32(Number(x.value ?? 0) | 0);
        else if (s === "str") {
          const t = String(x.value ?? "");
          out.push(t.length & 0xff);
          for (let i = 0; i < t.length; i++) out.push(t.charCodeAt(i) & 0xff);
        }
      }
    }
    if (out.length > BLOCK_SIZE) throw new Error(`progress block of ${out.length} bytes passes ${BLOCK_SIZE}`);
    return Uint8Array.from(out);
  }

  /** Load a block (as 0x898E0 does after a good read): reset, then every entry flagged. */
  deserialize(block: Uint8Array): void {
    this.clear();
    const dv = new DataView(block.buffer, block.byteOffset, block.byteLength);
    let p = 0;
    const u32 = () => { const v = dv.getUint32(p, true); p += 4; return v; };
    for (const s of ["key", "f32", "s32", "str"] as Section[]) {
      const n = u32();
      for (let k = 0; k < n; k++) {
        const crc = u32();
        let value: number | string | undefined;
        if (s === "f32") { value = dv.getFloat32(p, true); p += 4; }
        else if (s === "s32") { value = dv.getInt32(p, true); p += 4; }
        else if (s === "str") {
          const len = dv.getUint8(p++);
          value = String.fromCharCode(...block.subarray(p, p + len)); p += len;
        }
        const [i, found] = this.search(s, crc);
        if (found) this.arrays[s][i] = { crc, flag: true, value };
        else if (this.arrays[s].length < CAPACITY[s]) this.arrays[s].splice(i, 0, { crc, flag: true, value });
      }
    }
  }

  /** The save file's 8,804-byte layout without its signatures (zeroed here): header
   *  a, b, time; 20 bytes; the block padded to BLOCK_SIZE; 20 bytes. */
  saveFile(): Uint8Array {
    const f = new Uint8Array(0x2264);
    const dv = new DataView(f.buffer);
    dv.setInt32(0, this.info.a, true); dv.setInt32(4, this.info.b, true); dv.setUint32(8, this.info.time >>> 0, true);
    f.set(this.serialize(), 32);
    return f;
  }

  /** Load a save file (the layout above; signatures not checked), as 0x898E0 does. */
  loadSaveFile(f: Uint8Array): void {
    if (f.length !== 0x2264) throw new Error(`a save file is 8,804 bytes, not ${f.length}`);
    const dv = new DataView(f.buffer, f.byteOffset, f.byteLength);
    this.info = { a: dv.getInt32(0, true), b: dv.getInt32(4, true), time: dv.getUint32(8, true) };
    this.deserialize(f.subarray(32, 32 + BLOCK_SIZE));
  }

  /** The slot records from the player's save files, one per slot (0-based; the
   *  game's files are named 004-00N.bin): a file of the save size is "used" with its
   *  header's a, b and time, a missing one "empty". Signatures are not checked, so
   *  nothing is "corrupt" here. */
  loadSlots(files: readonly (Uint8Array | undefined)[]): void {
    for (let i = 0; i < SLOTS; i++) {
      const f = files[i];
      this.slotFiles[i] = f && f.length === 0x2264 ? f : undefined;
      if (!f) { this.slots[i] = { state: SLOT_EMPTY, a: 0, b: 0, time: 0 }; continue; }
      if (f.length !== 0x2264) { this.slots[i] = { state: SLOT_CORRUPT, a: 0, b: 0, time: 0 }; continue; }
      const dv = new DataView(f.buffer, f.byteOffset, f.byteLength);
      this.slots[i] = { state: SLOT_USED, a: dv.getInt32(0, true), b: dv.getInt32(4, true), time: dv.getUint32(8, true) };
    }
  }

  formatDate(time: number): string {
    const d = new Date(time * 1000);
    const p = (n: number) => String(n).padStart(2, "0");
    const Y = String(d.getFullYear()), m = p(d.getMonth() + 1), dd = p(d.getDate());
    return this.region === 2 ? `${Y}/${m}/${dd}` : this.region === 4 ? `${dd}/${m}/${Y}` : `${m}/${dd}/${Y}`;
  }

  // --- bindings -----------------------------------------------------------------

  bindings(): Record<string, Impl> {
    const name = (a: Value[]) => str(a[0]) ?? "";
    const slot = (a: Value[]) => { const n = num(a[0]); return n === undefined ? -1 : Math.trunc(n) - 1; };
    const valid = (i: number) => i >= 0 && i < SLOTS;
    return {
      "progress.AddKey": (a) => [lbool(this.add("key", name(a), undefined, flagArg(a, 1)))],
      "progress.AddF32": (a) => [lbool(this.add("f32", name(a), num(a[1]) ?? 0, flagArg(a, 2)))],
      "progress.AddS32": (a) => [lbool(this.add("s32", name(a), num(a[1]) ?? 0, flagArg(a, 2)))],
      "progress.AddStr": (a) => [lbool(this.add("str", name(a), str(a[1]) ?? "", flagArg(a, 2)))],
      "progress.FindKey": (a) => [lbool(!!this.find("key", name(a)))],
      "progress.FindF32": (a) => [this.find("f32", name(a))?.value],
      "progress.FindS32": (a) => [this.find("s32", name(a))?.value],
      "progress.FindStr": (a) => [this.find("str", name(a))?.value],
      "progress.RemoveKey": (a) => { this.remove("key", name(a)); return []; },
      "progress.RemoveF32": (a) => { this.remove("f32", name(a)); return []; },
      "progress.RemoveS32": (a) => { this.remove("s32", name(a)); return []; },
      "progress.RemoveStr": (a) => { this.remove("str", name(a)); return []; },
      "progress.Reset": () => { this.clear(); return []; },
      "progress.ValidSlot": (a) => [lbool(valid(slot(a)))],
      "progress.GetSlotState": (a) => { const i = slot(a); return valid(i) ? [SLOT_STATE[this.slots[i].state] ?? "unknown"] : []; },
      "progress.GetUsedSlotCount": () => [this.slots.filter((s) => s.state === SLOT_USED).length],
      "progress.GetSlotInfo": (a) => {
        const i = slot(a);
        if (!valid(i) || this.slots[i].state !== SLOT_USED) return [];
        const s = this.slots[i];
        return [s.a, s.b, this.formatDate(s.time)];
      },
      "progress.GetInfo": () => [this.info.a, this.info.b, this.formatDate(this.info.time)],
      "progress.SetInfo": (a) => {
        this.info.a = Math.max(0, Math.trunc(num(a[0]) ?? 0));
        this.info.b = Math.max(0, Math.trunc(num(a[1]) ?? 0));
        return [];
      },
    };
  }
  // the store outlives Lua states: it is the player's progress, not script state
}
