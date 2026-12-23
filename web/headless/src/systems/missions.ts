// Missions and objectives (`mission` table). docs/lua-api.md, "Objectives", plus the
// registration path read for this engine (docs/lua-boot-order.md, "Missions"):
//
// * RegisterMission(name, tbl, ...) (0x06C350 -> 0x070A40) keeps a reference to the
//   script table `tbl` and makes one objective per entry `key = {type = "...", ...}`
//   whose `type` hashes to one of the engine's objective classes (0x06CAC0), in
//   lua_next order. The objective's script table is that entry.
// * Start(name) (0x06BEC0) stops the active mission, then (0x070880) calls every
//   objective's `Init` and the mission table's `Start`. Stop() (0x06BC20) stops every
//   ACTIVE objective as FALSE, then calls the mission's `Stop`.
// * StartObjective / StopObjective (0x06BF60 / 0x06BFD0 -> 0x06DF10 / 0x06DF50):
//   state ACTIVE, `Start`; state TRUE/FALSE, `Stop` then `StopTrue`/`StopFalse`.
//   What the handlers receive besides their table: the call's remaining arguments,
//   from stack index 2 (StartObjective, StopObjective without `ok`) or 3 (with `ok`).
//   Scripts usually pass none, so the handlers get just their table.
// * An object's function runs native-handler-first (0x06DD60); this engine has no
//   native objective classes, so the script function always runs. While it runs the
//   object is on the current-object stack (0x24888C) that mission.Call uses. The one
//   native handler every script object has (0x06DCB0, vtable slot 0) takes the name
//   CRC 0xEF56903C and sets the object's process interval to its first argument.
// * Each frame (0x06C550 -> 0x070980) the active mission's objectives that are ACTIVE
//   and due run their class's process method. The one class that has a script one
//   is type 0x05FB83BE (vtable 0x22B8EC, slot 4 = 0x06E0A0): it calls the table's
//   `Process` (no arguments, one result) and a non-nil result stops the objective as
//   TRUE. "Due" (0x06DC80): game time - last >= interval (default 1 s, last 0 at
//   creation); when due, last = game time.
import type { Table, Value } from "../vm.ts";
import { isFunc, isTable, luaEquals } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { flagArg, str, type Host, type Impl, type System } from "../system.ts";
import { BUILTIN_TYPES, builtinNative, builtinProcess, builtinStart, newState, type BuiltinState, type ObjectiveWorld } from "./objectives.ts";

export const IDLE = 0, ACTIVE = 1, TRUE = 2, FALSE = 3; // mission.OBJECIVE_* (engine spelling)

/** string_crc of the objective types 0x06CAC0 can build (its compare tree). */
export const OBJECTIVE_TYPES: ReadonlySet<number> = new Set([
  0x05FB83BE, 0x0861F4CF, 0x0866C3A1, 0x1482B7B2, 0x397104F0, 0x3E9BC883, 0x469B47B9,
  0x57BEC451, 0x5AA63C73, 0x5AB44811, 0x5CA6D442, 0x5CB4C145, 0x6A49FAA8, 0x769A103E,
  0x8428094B, 0x8AD88446, 0xBBC28189, 0xC7CB717F, 0xD29FD037, 0xD2A8BCCD, 0xD456B554,
]);

export interface ScriptObject { name: string; crc: number; table: Table }
export interface Objective extends ScriptObject {
  state: number; type: number;
  /** process interval and the game time it last ran (object +0x54, +0x58) */
  interval: number; last: number;
  /** a built-in class's own fields (objectives.ts) */
  builtin?: BuiltinState;
}

/** the objective type whose process method calls the script's Process (0x06CAC0) */
export const SCRIPTED_PROCESS_TYPE = 0x05FB83BE;
/** the name CRC of the native "set process interval" function (0x06DCB0) */
const SET_PROCESS_INTERVAL = 0xEF56903C;
/** 0x139160: a CRC as the engine pushes it back to Lua, "%08x" */
export const crcText = (crc: number) => (crc >>> 0).toString(16).padStart(8, "0");

export interface Mission extends ScriptObject { objectives: Objective[]; started: boolean }

export class Missions implements System {
  readonly name = "missions";
  readonly types = new Set<number>();
  readonly missions: Mission[] = [];
  active: Mission | undefined;
  /** the current-object stack (0x24888C): top = the object whose code runs now */
  readonly running: ScriptObject[] = [];
  /** what the built-in objective classes read (the engine sets it) */
  world: ObjectiveWorld = { tag: () => undefined, region: () => undefined, focus: () => 0 };
  private readonly host: Host;
  /** the last mind read's type: the target type's name CRC, kept by the scan (0x0A1AF0)
   *  at its +0x108 when it played a type thought; 0 = none. The page sets it on a scan
   *  (web/render/src/lock.ts); the headless runs read no minds, so it stays 0 there. */
  lastThought = 0;
  constructor(host: Host) { this.host = host; }

  bindings(): Record<string, Impl> {
    return {
      "mission.RegisterType": (a) => { const n = str(a[0]); if (n !== undefined) this.types.add(stringCrc(n)); return []; },
      "mission.RegisterMission": (a) => { this.register(str(a[0]) ?? "", a[1]); return []; },
      "mission.UnregisterMission": (a) => { this.unregister(str(a[0]) ?? ""); return []; },
      "mission.Start": (a) => { this.start(str(a[0]) ?? ""); return []; },
      "mission.Stop": () => { this.stopActive(); return []; },
      "mission.GetActive": () => this.active ? [this.active.name, this.active.table] : [undefined, undefined],
      // 0x073990 / 0x0739E0: the last thought, pushed by 0x139160 as "%08x" of its
      // CRC (0x235C6C); game.CrcStr (0x114C60, CRC 0x036E864E) pushes a name's CRC the
      // same way, so the scripts compare the two strings
      "mission.GetLastTypeThought": () => [crcText(this.lastThought)],
      "mission.ClearLastTypeThought": () => { this.lastThought = 0; return []; },
      "game.CrcStr": (a) => [crcText(stringCrc(str(a[0]) ?? ""))],
      "mission.StartObjective": (a) => { this.startObjective(str(a[0]) ?? "", a.slice(1)); return []; },
      "mission.StopObjective": (a) => {
        // the absent/nil distinction is the engine's (0x1394B0 "absent", then 0x139490 "nil")
        const given = a.length >= 2;
        this.stopObjective(str(a[0]) ?? "", flagArg(a, 1), a.slice(given ? 2 : 1));
        return [];
      },
      "mission.GetObjectiveStatus": (a) => {
        const o = this.objective(str(a[0]) ?? "");
        return [o ? o.state : undefined];
      },
      "mission.Call": (a) => this.call(a),
    };
  }

  register(name: string, tbl: Value): Mission | undefined {
    if (!isTable(tbl)) return undefined;
    const vm = this.host.vm;
    const m: Mission = { name, crc: stringCrc(name), table: tbl, objectives: [], started: false };
    for (let e = vm.next(tbl, undefined); e; e = vm.next(tbl, e[0])) {
      const [k, v] = e;
      if (typeof k !== "string" || !isTable(v)) continue;
      const type = vm.get(v, "type");
      if (typeof type !== "string" || !OBJECTIVE_TYPES.has(stringCrc(type))) continue;
      const t = stringCrc(type) >>> 0;
      m.objectives.push({ name: k, crc: stringCrc(k), table: v, state: IDLE, type: t, interval: 1, last: 0,
        builtin: BUILTIN_TYPES.has(t) ? newState() : undefined });
    }
    this.missions.push(m);
    return m;
  }

  unregister(name: string): void {
    const crc = stringCrc(name);
    const i = this.missions.findIndex((m) => m.crc === crc);
    if (i < 0) return;
    if (this.active === this.missions[i]) this.stopActive();
    this.missions.splice(i, 1);
  }

  objective(name: string): Objective | undefined {
    if (!this.active) return undefined;
    const crc = stringCrc(name.slice(0, 63)); // copied into a 64-byte buffer first (0xD52A0)
    return this.active.objectives.find((o) => o.crc === crc);
  }

  start(name: string): void {
    this.stopActive();
    const crc = stringCrc(name.slice(0, 63));
    const m = this.missions.find((x) => x.crc === crc);
    if (!m) return;
    this.active = m;
    m.started = true;
    for (const o of m.objectives) this.runFunction(o, "Init", []);
    this.missionFunction(m, "Start");
  }

  stopActive(): void {
    const m = this.active;
    if (!m) return;
    for (const o of m.objectives) if (o.state === ACTIVE) this.stopObj(o, false, []);
    this.missionFunction(m, "Stop");
    m.started = false;
    this.active = undefined;
  }

  startObjective(name: string, forward: Value[]): void {
    const o = this.objective(name);
    if (!o || o.state === ACTIVE) return;
    o.state = ACTIVE;
    this.runFunction(o, "Start", forward);
    if (o.builtin) builtinStart(o.type, o.builtin, Math.fround(this.host.time));
    this.host.note("objective event 0x84EBAEED");
  }

  stopObjective(name: string, ok: boolean, forward: Value[]): void {
    const o = this.objective(name);
    if (!o || o.state !== ACTIVE) return;
    this.stopObj(o, ok, forward);
  }

  private stopObj(o: Objective, ok: boolean, forward: Value[]): void {
    o.state = ok ? TRUE : FALSE;
    this.runFunction(o, "Stop", forward);
    this.runFunction(o, ok ? "StopTrue" : "StopFalse", forward);
    this.host.note("objective event 0xCC947FB7");
  }

  /** mission.Call: on the running object (func, ...), else on the active mission's
   *  objective (objective, func, ...) (0x06C180 -> 0x06C100). */
  call(a: Value[]): Value[] {
    const top = this.running[this.running.length - 1];
    if (top) return this.runFunction(top, str(a[0]) ?? "", a.slice(1));
    const o = this.objective(str(a[0]) ?? "");
    return o ? this.runFunction(o, str(a[1]) ?? "", a.slice(2)) : [];
  }

  /** 0x06DD60: tbl[func](tbl, forwarded...), all results, with the object on the stack. */
  runFunction(o: ScriptObject, func: string, forward: Value[]): Value[] {
    const b = (o as Partial<Objective>).builtin;
    if (b && builtinNative((o as Objective).type, b, stringCrc(func) >>> 0, forward, this.world)) return [];
    if ((stringCrc(func) >>> 0) === SET_PROCESS_INTERVAL) {
      const n = forward[0];
      const v = typeof n === "number" ? n : typeof n === "string" && n.trim() !== "" ? Number(n) : 0;
      (o as Partial<Objective>).interval = Number.isFinite(v) ? Math.fround(v) : 0;
      return [];
    }
    const f = this.host.vm.get(o.table, func);
    if (!isFunc(f)) return [];
    this.running.push(o);
    try {
      return this.host.callLua(f, [o.table, ...forward], -1, `${func}`) ?? [];
    } finally {
      this.running.pop();
    }
  }

  /** 0x070980, once a frame: process the active mission's due ACTIVE objectives. */
  tick(): void {
    const m = this.active;
    if (!m) return;
    const now = Math.fround(this.host.time);
    for (const o of m.objectives) {
      if (o.state !== ACTIVE || (o.type !== SCRIPTED_PROCESS_TYPE && !o.builtin)) continue;
      if (now - o.last < o.interval) continue;
      o.last = now;
      if (o.builtin) {
        const r = builtinProcess(o.type, o.builtin, now, this.world, (x, y) => { this.runFunction(o, "Changed", [x, y]); });
        if (r !== 1 && o.state === ACTIVE) this.stopObj(o, r === 2, []);
        continue;
      }
      const f = this.host.vm.get(o.table, "Process");
      let r: Value[] | undefined = [];
      if (isFunc(f)) {
        this.running.push(o);
        try { r = this.host.callLua(f, [o.table], 1, "Process"); } finally { this.running.pop(); }
      }
      if (r && r[0] !== undefined) this.stopObj(o, true, []);   // 0x06DF50, unconditionally
    }
  }

  /** 0x070750: the mission table's own Start/Stop, called with the table, no results. */
  private missionFunction(m: Mission, func: string): void {
    const f = this.host.vm.get(m.table, func);
    if (isFunc(f)) this.host.callLua(f, [m.table], 0, func);
  }

  reset(): void {
    this.lastThought = 0;
    this.missions.length = 0; this.types.clear(); this.active = undefined; this.running.length = 0;
  }

  /** for tests: is `t` the table of a registered mission */
  has(t: Value): boolean { return this.missions.some((m) => luaEquals(m.table, t)); }
}
