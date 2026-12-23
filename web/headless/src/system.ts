// What every subsystem sees of the engine.
import type { Value, VM } from "./vm.ts";

/** A binding's implementation: the arguments as Lua passed them, results back. */
export type Impl = (args: Value[]) => Value[];

export interface Host {
  /** the current Lua state (it changes on every group switch) */
  readonly vm: VM;
  readonly frame: number;
  /** seconds of game time since the engine started */
  readonly time: number;
  /** call a Lua function; a Lua error is reported, not thrown (the engine runs on) */
  callLua(f: Value, args: Value[], nresults: number, where: string): Value[] | undefined;
  /** a note for the call log (engine-side events: a thread stopping, a switch) */
  note(what: string): void;
}

export interface System {
  readonly name: string;
  /** implementations by "table.name" */
  bindings(): Record<string, Impl>;
  /** per frame, before the process function: drop what the scripts refill every frame,
   *  so a frame without one reads as nothing rather than as the last frame's value */
  beginFrame?(): void;
  /** per frame, after the process function (dt in seconds) */
  tick?(dt: number): void;
  /** a new Lua state replaced the old one: drop references into it */
  reset?(): void;
}

/** Argument i (1-based, as a script counts) after an optional leading object handle. */
export function argsAfterObject(args: Value[]): Value[] {
  const a = args[0];
  return typeof a === "object" && a !== null && a.kind === "userdata" ? args.slice(1) : args;
}

export function str(v: Value): string | undefined {
  if (typeof v === "string") return v;
  if (typeof v === "number") return String(v); // Lua coerces numbers where a string is read
  return undefined;
}
export function num(v: Value): number | undefined {
  if (typeof v === "number") return v;
  if (typeof v === "string" && v.trim() !== "" && !Number.isNaN(Number(v))) return Math.fround(Number(v));
  return undefined;
}
/** "absent or non-nil gives true, nil gives false": the engine's optional flags */
export function flagArg(args: Value[], i: number): boolean {
  return i >= args.length || (args[i] !== undefined && args[i] !== false);
}
