// The `VM` contract between Phase 2 (this package) and Phase 3 (web/headless).
// Kept identical to docs/lua-engine-plan.md, "The VM contract"; change it there first.

export type Value = undefined | boolean | number | string | Table | Func | Userdata; // undefined = nil
export interface Table { readonly kind: "table"; ref: number }
export interface Func { readonly kind: "function"; ref: number }
export interface Userdata { readonly kind: "userdata"; ptr: number; tag: number }
export type HostFn = (args: Value[]) => Value[];          // results returned to Lua
export interface VM {
  doBuffer(chunk: Uint8Array, name: string): void;  // throws LuaError(message, traceback)
  getGlobal(name: string): Value;
  setGlobal(name: string, v: Value): void;
  newTable(): Table;
  get(t: Table, k: Value): Value;
  set(t: Table, k: Value, v: Value): void;
  next(t: Table, k: Value): [Value, Value] | undefined;
  host(fn: HostFn, name?: string): Func;              // a C closure calling into JS
  call(f: Func, args: Value[], nresults?: number): Value[]; // nresults omitted = all
  newUserdata(ptr: number, tag?: number): Userdata;   // engine handles are lightuserdata-like
  unref(v: Table | Func): void;
  gc(): void;
  hooks: { print?(s: string): void; alert?(s: string): void; error?(s: string): void;
           loadFile?(name: string): Uint8Array | undefined };
}

/** A Lua error: `message` is the text given to lua_error, `traceback` the call
 *  stack at that moment (one line per level, innermost first; empty if unknown).
 *  `status` is Lua's code: 1 run, 2 file, 3 syntax (includes undump), 4 memory,
 *  5 error in the error handler; 0 for errors raised by the wrapper itself. */
export class LuaError extends Error {
  readonly traceback: string;
  readonly status: number;
  constructor(message: string, traceback = "", status = 0) {
    super(message);
    this.name = "LuaError";
    this.traceback = traceback;
    this.status = status;
  }
}
