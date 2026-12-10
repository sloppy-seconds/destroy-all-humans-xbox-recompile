// The engine's built-in objective classes (docs/lua-api.md, "Objectives"): what the
// factory 0x06CAC0 builds for a type CRC besides the scripted one. Each class has a
// native handler (vtable slot 0: the names a script can call through mission.Call,
// tried before the script table's own function) and a process method (slot 4: run
// when the objective is ACTIVE and due; 1 = keep running, 2 = stop as TRUE, anything
// else = stop as FALSE, 0x070980). Names a class does not handle go to the base handler
// (0x06DCB0: SetProcessInterval), then to the script.
//
// Only the classes the farm's missions use and whose inputs this engine has are here;
// the others keep running, as an objective whose condition never comes true would.
//   0x5AB44811  timer          0x070610 / 0x0706A0
//   0x8AD88446  tag in region  0x06F870 / 0x06FF20
//   0x57BEC451  tag destroyed  0x06F5E0 / 0x06FE20
//   0x469B47B9  player body    0x06E110 / 0x06E140
import type { Value } from "../vm.ts";
import { stringCrc } from "../crc.ts";

export type Vec3 = readonly [number, number, number];
/** a trigger box: the 4x4 world-to-box matrix of a regions record */
export interface RegionBox { matrix: ArrayLike<number> }

/** What the built-in classes read from the world. */
export interface ObjectiveWorld {
  /** a tag's members, each with its position or null where none is known; undefined
   *  when the registry has no such tag (0x10E3F0 returns 0) */
  tag(crc: number): (Vec3 | null)[] | undefined;
  /** a region by name CRC (0x110570, registry [0x28677C]) */
  region(crc: number): RegionBox | undefined;
  /** the player's focus: 0 the ship, 1 the character (player.ts) */
  focus(): number;
}

export const T_TIMER = 0x5AB44811, T_TAG_IN_REGION = 0x8AD88446, T_TAG_DESTROYED = 0x57BEC451,
  T_PLAYER_BODY = 0x469B47B9;
export const BUILTIN_TYPES: ReadonlySet<number> = new Set([T_TIMER, T_TAG_IN_REGION, T_TAG_DESTROYED, T_PLAYER_BODY]);

/** 0x119470: x' = m0 x + m4 y + m8 z + m12 (0x0D68C0) etc.; inside when all in [-1, 1] */
export function inRegion(r: RegionBox, p: Vec3): boolean {
  const m = r.matrix, f = Math.fround, [x, y, z] = p;
  const lx = f(f(f(m[8] * z) + f(m[4] * y)) + f(f(x * m[0]) + m[12]));
  const ly = f(f(f(m[9] * z) + f(m[1] * x)) + f(f(m[5] * y) + m[13]));
  const lz = f(f(f(m[10] * z) + f(m[2] * x)) + f(f(m[6] * y) + m[14]));
  return lx >= -1 && lx <= 1 && ly >= -1 && ly <= 1 && lz >= -1 && lz <= 1;
}

/** 0x06E240: a comparison's name to its code (0 = none, which never passes) */
const OPS: Record<number, number> = {
  0x5408AB08: 1, 0x37307ED3: 1, 0x049D4D4C: 2, 0xE80D873B: 2,
  0x594B8DD1: 3, 0x45DB2100: 4, 0x50C9B6BF: 5, 0xE529BF0F: 6,
};
/** 0x06E2F0: `n op value` */
export function testPasses(op: number, value: number, n: number): boolean {
  switch (op) {
    case 1: return n === value;
    case 2: return n !== value;
    case 3: return n > value;
    case 4: return n >= value;
    case 5: return n < value;
    case 6: return n <= value;
    default: return false;
  }
}

const N = {
  SetDelay: 0xF5315BF6, SetNotify: 0x4DA20347, SetTest: 0x776AB225, SetRegion: 0x0094C97A,
  SetSequentialRegions: 0xCD1893CB, SetCheck: 0xBDDC88F4, SetTag: 0x6CFE93CC,
  InCharacter: 0x2686A11C, InShip: 0x7FE0AF42, IN: 0x56D725FB, OUT: 0x1B525A45,
};

const crcOf = (v: Value) => typeof v === "string" ? stringCrc(v) >>> 0 : typeof v === "number" ? stringCrc(String(v)) >>> 0 : 0;
const num = (v: Value) => {
  const n = typeof v === "number" ? v : typeof v === "string" && v.trim() !== "" ? Number(v) : 0;
  return Number.isFinite(n) ? n : 0;
};
/** lua_tonumber stored to an int field */
const int = (v: Value) => Math.trunc(num(v)) | 0;

/** Per-objective state of a built-in class. */
export interface BuiltinState {
  delay: number; start: number; notify: boolean;            // timer (+0x60, +0x5C, +0x64)
  tag: number; regions: RegionBox[]; check: number;         // +0x5C, +0x68.. (8), +0x64
  count: number; op: number; value: number;                 // +0x60, +0x90, +0x8C
  inShip: boolean;                                          // player body (+0x5C)
}
export const newState = (): BuiltinState => ({
  delay: 0, start: 0, notify: false, tag: 0, regions: [], check: 0, count: 0, op: 0, value: 0, inShip: false,
});

/** A class's native handler; true = handled (the script function does not run). */
export function builtinNative(type: number, s: BuiltinState, func: number, a: Value[], w: ObjectiveWorld): boolean {
  switch (type) {
    case T_TIMER:
      if (func === N.SetDelay) { s.delay = Math.fround(num(a[0])); return true; }
      // 0x139490 is "is nil": SetNotify(nil) turns the notification on, any value off
      if (func === N.SetNotify) { s.notify = a.length >= 1 && a[0] === undefined; return true; }
      return false;
    case T_TAG_IN_REGION:
      if (func === N.SetTest) { s.op = OPS[crcOf(a[0])] ?? 0; s.value = int(a[1]); return true; }
      if (func === N.SetRegion || func === N.SetSequentialRegions) {
        s.regions = [];
        const base = crcOf(a[0]);
        const r = w.region(base);
        if (!r) return true;
        s.regions.push(r);
        // SetSequentialRegions: then name1 .. name7, the CRC continued with "%d", until one is missing
        if (func === N.SetSequentialRegions) {
          const name = typeof a[0] === "string" ? a[0] : String(a[0] ?? "");
          for (let i = 1; i < 8; i++) {
            const ri = w.region(stringCrc(name + String(i)) >>> 0);
            if (!ri) break;
            s.regions.push(ri);
          }
        }
        return true;
      }
      if (func === N.SetCheck) {
        const c = crcOf(a[0]);
        if (c === N.IN) s.check = 0; else if (c === N.OUT) s.check = 1;
        return true;
      }
      if (func === N.SetTag) { s.tag = crcOf(a[0]); return true; }
      return false;
    case T_TAG_DESTROYED:
      if (func === N.SetTag) { s.tag = crcOf(a[0]); return true; }
      return false;
    case T_PLAYER_BODY:
      if (func === N.InCharacter) { s.inShip = false; return true; }
      if (func === N.InShip) { s.inShip = true; return true; }
      return false;
  }
  return false;
}

/** the objective started (event 0x84EBAEED, vtable slot 1) */
export function builtinStart(type: number, s: BuiltinState, now: number): void {
  if (type === T_TIMER) s.start = now;
}

/** A class's process method: 1 keep running, 2 stop TRUE. `changed` calls the
 *  script's Changed with two numbers (0x06DEA0(obj, "Changed", ...)). */
export function builtinProcess(type: number, s: BuiltinState, now: number, w: ObjectiveWorld,
  changed: (a: number, b: number) => void): number {
  switch (type) {
    case T_TIMER: {
      const elapsed = Math.fround(now - s.start);
      let left = Math.fround(s.delay - elapsed);
      if (left <= 0) left = 0;
      if (s.notify) changed(left, elapsed);
      return left <= 0 ? 2 : 1;
    }
    case T_TAG_IN_REGION: {
      if (!s.regions.length || !s.tag) return 1;
      const members = w.tag(s.tag);
      if (!members) return 1;
      let n = 0;
      for (const p of members) {
        if (!p) continue;                                     // 0x074030: no object
        const inside = s.regions.some((r) => inRegion(r, p)); // 0x06F690
        if (s.check === 0 ? inside : !inside) n++;
      }
      if (n !== s.count) { s.count = n; changed(n, members.length); }
      return testPasses(s.op, s.value, n) ? 2 : 1;
    }
    case T_TAG_DESTROYED: {
      if (!s.tag) return 1;
      const members = w.tag(s.tag);
      if (!members) return 1;
      // nothing is ever destroyed here: no members are counted (0x063E60, state 0x2670AF1)
      const dead = 0;
      if (dead !== s.count) { s.count = dead; changed(dead, members.length); }
      return dead === members.length ? 2 : 1;
    }
    case T_PLAYER_BODY:
      return (s.inShip ? w.focus() === 0 : w.focus() === 1) ? 2 : 1;
  }
  return 1;
}
