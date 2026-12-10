// Layers: StartLayer bookkeeping, no spawning. docs/lua-api.md, "Layers".
//
// mission.StartLayer(name [, n]) and instance.StartLayer(name [, n]) both reach the
// layer manager at [0x25B164] (0x65630(&crc, n)). A layer already active has n (+4)
// and its slice stamp (+8) refreshed; otherwise a defined layer is appended with n and
// the manager's slice count (+0x20, normally 4). Unknown names do nothing.
// `n` is the inner edge of where new objects appear (n·r < d): 0.75 by default for
// mission.StartLayer (the float at 0x22ADEC), 0 for instance.StartLayer.
import type { Value } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { num, str, type Impl, type System } from "../system.ts";

export const MISSION_DEFAULT_N = 0.75;
/** The layer the engine itself starts when it creates a level's layer manager
 *  (0x65950, from the level set-up 0x5CB60): the CRC 0x8F651465 is a constant in
 *  the code, string_crc("default"), started with n 0.75 if the level has a layer
 *  table. Every level group on the disc (the seven under sites/) has one, and a
 *  layer by that name. */
export const DEFAULT_LAYER = "default";
export const SLICES = 4;

export interface ActiveLayer { crc: number; n: number; stamp: number }

export class Layers implements System {
  readonly name = "layers";
  /** CRCs of the level's layer definitions; null = accept any name (no level data loaded) */
  defined: Set<number> | null = null;
  readonly active: ActiveLayer[] = [];
  /** the time-sliced test's current slice (+0x28) */
  slice = 0;
  /** layers started per frame are tested over 4 slices; counted for the log */
  ticks = 0;

  define(names: string[]): void { this.defined = new Set(names.map((n) => stringCrc(n))); }

  start(name: string, n: number): boolean {
    const crc = stringCrc(name);
    const a = this.active.find((l) => l.crc === crc);
    if (a) { a.n = n; a.stamp = SLICES; return true; }
    if (this.defined && !this.defined.has(crc)) return false;
    this.active.push({ crc, n, stamp: SLICES });
    return true;
  }
  stop(name: string): void {
    const crc = stringCrc(name);
    const i = this.active.findIndex((l) => l.crc === crc);
    if (i >= 0) this.active.splice(i, 1);
  }

  bindings(): Record<string, Impl> {
    const start = (def: number): Impl => (a: Value[]) => { this.start(str(a[0]) ?? "", num(a[1]) ?? def); return []; };
    // RestartLayer's own effect is not traced; it is taken as stop, then start
    const restart = (def: number): Impl => (a: Value[]) => { this.stop(str(a[0]) ?? ""); return start(def)(a); };
    const stop: Impl = (a) => { this.stop(str(a[0]) ?? ""); return []; };
    return {
      "mission.StartLayer": start(MISSION_DEFAULT_N),
      "mission.RestartLayer": restart(MISSION_DEFAULT_N),
      "mission.StopLayer": stop,
      "instance.StartLayer": start(0),
      "instance.RestartLayer": restart(0),
      "instance.StopLayer": stop,
    };
  }

  tick(): void { this.slice = (this.slice + 1) % SLICES; this.ticks++; }

  /** a camera jump: every active layer's n goes back to 0 (the manager's frame, 0x64020) */
  cameraJump(): void { for (const l of this.active) l.n = 0; }

  reset(): void { this.active.length = 0; this.slice = 0; }

  /** what the engine does on creating a level's layer manager, before any script runs */
  levelLoaded(): void { this.start(DEFAULT_LAYER, MISSION_DEFAULT_N); }
}
