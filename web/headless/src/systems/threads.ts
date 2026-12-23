// Script threads: the `task` table (group registered by 0x11C6E0 into "task",
// dispatched by 0x11C4B0). docs/lua-api.md, "Script threads".
//
// A thread is a Lua function the engine keeps a record for and calls once per frame
// with the four values given to Start, until it is stopped. Records are named by
// their function (0x11C2A0 compares with lua_equal). Timing comes only from frame steps.
import type { Func, Value } from "../vm.ts";
import { isFunc, lbool, luaEquals } from "../vm.ts";
import { num, type Host, type Impl, type System } from "../system.ts";

export const RUNNING = 0, TIMED = 1, STOPPED = 2;

export interface ThreadRecord {
  fn: Func;
  state: number;          // +0x10
  clock: number;          // +0x18, GetTime
  sleepStart: number;     // +0x1C
  sleepLen: number;       // +0x20
  stopFlag: boolean;      // +0x24: stop when the sleep ends
  stopAt: number | undefined; // Stop(f, t > 0): runs on, stops once the clock reaches this
  args: [Value, Value, Value, Value]; // h1, h2, s1, s2
}

export class Threads implements System {
  readonly name = "threads";
  readonly records: ThreadRecord[] = [];
  private readonly host: Host;
  constructor(host: Host) { this.host = host; }

  find(f: Value): ThreadRecord | undefined {
    return this.records.find((r) => luaEquals(r.fn, f));
  }

  bindings(): Record<string, Impl> {
    return {
      "task.Start": (a) => { this.start(a); return []; },
      "task.Stop": (a) => { this.stop(a[0], num(a[1])); return []; },
      "task.Sleep": (a) => { this.sleep(a[0], num(a[1]) ?? 0); return []; },
      "task.Wake": (a) => { this.wake(a[0], a.length > 1 && a[1] !== undefined); return []; },
      "task.GetTime": (a) => [this.find(a[0])?.clock ?? 0],
      "task.IsRunning": (a) => { const r = this.find(a[0]); return [lbool(!!r && r.state !== STOPPED)]; },
    };
  }

  start(a: Value[]): void {
    const f = a[0];
    if (!isFunc(f)) throw new Error("bad argument #1 to `Start' (function expected)");
    const n = num(a[1]) ?? 0;
    let r = this.find(f) ?? this.records.find((x) => x.state === STOPPED);
    if (!r) {
      r = { fn: f, state: STOPPED, clock: 0, sleepStart: 0, sleepLen: 0, stopFlag: false, stopAt: undefined,
            args: [undefined, undefined, undefined, undefined] };
      this.records.push(r);
    }
    r.fn = f;
    r.clock = 0;
    r.stopFlag = false;
    r.stopAt = undefined;
    // h1, h2 are handles; s1, s2 are kept as CRCs and pushed back as their strings (0x139160)
    r.args = [a[2], a[3], a[4], a[5]];
    if (n > 0) { r.state = TIMED; r.sleepStart = 0; r.sleepLen = n; }
    else r.state = RUNNING;
    this.step(r, 0); // a tick with step 0 at once: with no delay, f runs now
  }

  stop(f: Value, t: number | undefined): void {
    const r = this.find(f);
    if (!r) return;
    if (t !== undefined && t > 0) { r.stopAt = r.clock + t; return; }
    if (r.state === RUNNING) { r.state = STOPPED; r.clock = 0; }
    else if (r.state === TIMED) r.stopFlag = true;
  }

  sleep(f: Value, t: number): void {
    const r = this.find(f);
    if (!r || !(t > 0) || r.state === STOPPED) return;
    r.state = TIMED; r.sleepStart = r.clock; r.sleepLen = t;
  }

  wake(f: Value, rewind: boolean): void {
    const r = this.find(f);
    if (!r || r.state !== TIMED) return;
    r.state = RUNNING;
    if (rewind) r.clock = r.sleepStart;
  }

  /** The record's handler for the frame message (0x11C180). */
  private step(r: ThreadRecord, dt: number): void {
    if (r.state === STOPPED) return;
    r.clock = Math.fround(r.clock + dt); // a float field (+0x18)
    if (r.state === TIMED) {
      if (r.clock < r.sleepStart + r.sleepLen) return;
      if (r.stopFlag) { r.state = STOPPED; r.stopFlag = false; this.host.note("task stopped after sleep"); return; }
      r.state = RUNNING;
    }
    if (r.stopAt !== undefined && r.clock >= r.stopAt) {
      r.state = STOPPED; r.stopAt = undefined; this.host.note("task stopped after its delay"); return;
    }
    this.host.callLua(r.fn, r.args, 0, "task");
  }

  tick(dt: number): void {
    for (const r of [...this.records]) this.step(r, dt);
  }

  reset(): void { this.records.length = 0; }
}
