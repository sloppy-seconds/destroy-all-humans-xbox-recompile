// Types for the binding catalogue (tools/lua_api_scan.py --json, turned into
// bindings.generated.ts by tools/gen-bindings.ts). Engine data only: names, C
// functions and selectors from the XBE.

/** When the engine registers a binding (docs/lua-boot-order.md):
 *  "state": into every new Lua state, before the group's ignition script runs;
 *  "game": when driver.CreateMode constructs the game object. */
export type Phase = "state" | "game";

/** The kind of default a stub returns for one result. */
export type ResultKind = "nil" | "number" | "integer" | "string" | "boolean" | "userdata" | "table";

export interface BindingSpec {
  /** "table.name" as scripts write it; for a group registered into several tables, the first */
  readonly key: string;
  /** global table paths it is installed into ([] = a global function) */
  readonly tables: readonly string[];
  readonly name: string;
  /** the C function it is registered with */
  readonly func: number;
  /** the closure's selector upvalue (string_crc of the name or of table.name), or null */
  readonly crc: number | null;
  /** the per-object group's registering routine, or null for named tables */
  readonly group: number | null;
  readonly phase: Phase;
  /** highest argument index the engine reads, as a script counts them */
  readonly arity: number;
  /** reads past `arity` computed at run time (a loop over the remaining arguments) */
  readonly variadic: boolean;
  /** accepts an object handle as an optional first argument */
  readonly takesObject: boolean;
  /** "ok", "empty" (the C function does nothing) or "no_handler" (its selector reaches no case) */
  readonly kind: "ok" | "empty" | "no_handler";
  /** what a stub returns: one kind per result */
  readonly results: readonly ResultKind[];
}

export interface ConstantSpec {
  readonly table: string;
  readonly name: string;
  /** null: computed at run time, value unknown */
  readonly value: number | null;
  /** computed at run time; `value` is then what its getter reads from a static table */
  readonly computed: boolean;
  readonly phase: Phase;
}
