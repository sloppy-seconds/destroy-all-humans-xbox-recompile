// The `VM` contract between Phase 2 (web/lua4) and Phase 3 (this package), kept
// identical to docs/lua-engine-plan.md, "The VM contract"; change it there first.
// The engine only ever sees this interface: the real wasm VM and MockVM are both
// injected (EngineOptions.createVM), so swapping one for the other touches no engine code.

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

/** Same shape as web/lua4's LuaError, so either VM's errors read alike. */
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

// ------------------------------------------------------------------ helpers

export function isTable(v: Value): v is Table { return typeof v === "object" && v !== null && v.kind === "table"; }
export function isFunc(v: Value): v is Func { return typeof v === "object" && v !== null && v.kind === "function"; }
export function isUserdata(v: Value): v is Userdata { return typeof v === "object" && v !== null && v.kind === "userdata"; }

/** Lua 4.0 truth: only nil is false (there is no boolean type; `false` maps to nil). */
export function truthy(v: Value): boolean { return v !== undefined && v !== false; }

/** How the engine pushes a boolean (0x1390D0): 1 for true, nil for false. */
export function lbool(b: boolean): Value { return b ? 1 : undefined; }

/** lua_equal: by value for numbers and strings, by identity for the rest. */
export function luaEquals(a: Value, b: Value): boolean {
  if (a === b) return true;
  if (typeof a !== "object" || typeof b !== "object" || a === null || b === null) return false;
  if (a.kind !== b.kind) return false;
  if (a.kind === "userdata") return a.ptr === (b as Userdata).ptr;
  return a.ref === (b as Table | Func).ref;
}

/** An argument's type as the engine's `lua_type` tests see it. */
export function luaType(v: Value): string {
  if (v === undefined || v === false) return "nil";
  if (v === true || typeof v === "number") return "number";
  if (typeof v === "string") return "string";
  return v.kind;
}

// ------------------------------------------------------------------ MockVM

type Slot = [Value, Value];
interface MockFunc { name: string; run: (args: Value[]) => Value[] }

/** A stand-in VM for tests. It cannot run Lua: doBuffer runs a JS handler registered
 *  in `chunks` under the chunk's name, or throws. Tables, globals, host functions and
 *  calls behave like the contract says; `script()` makes a Func that stands for a Lua
 *  function, so tests can hand the engine "script" callbacks. */
export class MockVM implements VM {
  hooks: VM["hooks"] = {};
  /** chunk name -> what "running" it does */
  readonly chunks = new Map<string, (vm: MockVM) => void>();
  /** every doBuffer call, in order */
  readonly ran: string[] = [];
  private nextRef = 1;
  private readonly tables = new Map<number, Map<string, Slot>>();
  private readonly funcs = new Map<number, MockFunc>();
  private readonly globals: Table;

  constructor() { this.globals = this.newTable(); }

  private static key(k: Value): string {
    if (k === undefined || k === false) throw new LuaError("table index is nil");
    if (k === true) return "n:1";
    if (typeof k === "number") return `n:${Math.fround(k)}`;
    if (typeof k === "string") return `s:${k}`;
    if (k.kind === "userdata") return `u:${k.ptr}`;
    return `r:${k.ref}`;
  }
  private slots(t: Table): Map<string, Slot> {
    const s = this.tables.get(t.ref);
    if (!s) throw new LuaError("attempt to index a dead table");
    return s;
  }
  private static norm(v: Value): Value {
    if (v === false) return undefined;
    if (v === true) return 1;
    if (typeof v === "number") return Math.fround(v);
    return v;
  }

  doBuffer(chunk: Uint8Array, name: string): void {
    this.ran.push(name);
    const h = this.chunks.get(name);
    if (!h) throw new LuaError(`MockVM cannot run Lua (chunk "${name}", ${chunk.length} bytes)`, "", 0);
    h(this);
  }
  getGlobal(name: string): Value { return this.get(this.globals, name); }
  setGlobal(name: string, v: Value): void { this.set(this.globals, name, v); }
  newTable(): Table {
    const t: Table = { kind: "table", ref: this.nextRef++ };
    this.tables.set(t.ref, new Map());
    return t;
  }
  get(t: Table, k: Value): Value {
    if (k === undefined || k === false) return undefined;
    return this.slots(t).get(MockVM.key(k))?.[1];
  }
  set(t: Table, k: Value, v: Value): void {
    const s = this.slots(t), key = MockVM.key(k);
    v = MockVM.norm(v);
    if (v === undefined) s.delete(key);
    else s.set(key, [MockVM.norm(k), v]);
  }
  next(t: Table, k: Value): [Value, Value] | undefined {
    const entries = [...this.slots(t).values()];
    let i = 0;
    if (k !== undefined) {
      const key = MockVM.key(k);
      i = [...this.slots(t).keys()].indexOf(key) + 1;
      if (i === 0) throw new LuaError("invalid key for `next'");
    }
    return entries[i] ? [entries[i][0], entries[i][1]] : undefined;
  }
  host(fn: HostFn, name = "?"): Func {
    const f: Func = { kind: "function", ref: this.nextRef++ };
    this.funcs.set(f.ref, { name, run: fn });
    return f;
  }
  /** A Func standing for a Lua function (test helper, not in the contract). */
  script(run: (args: Value[]) => Value[] | void, name = "script"): Func {
    return this.host((a) => run(a) ?? [], name);
  }
  call(f: Func, args: Value[], nresults?: number): Value[] {
    const m = this.funcs.get(f.ref);
    if (!m) throw new LuaError("attempt to call a non-function value");
    let res: Value[];
    try {
      res = (m.run(args.map(MockVM.norm)) ?? []).map(MockVM.norm);
    } catch (e) {
      if (e instanceof LuaError) throw e;
      throw new LuaError(e instanceof Error ? e.message : String(e));
    }
    if (nresults === undefined || nresults < 0) return res;
    const out = res.slice(0, nresults);
    while (out.length < nresults) out.push(undefined);
    return out;
  }
  newUserdata(ptr: number, tag = 0): Userdata { return { kind: "userdata", ptr, tag }; }
  unref(v: Table | Func): void {
    // Lua keeps referenced objects alive until unref; the mock has no collector, so
    // only functions that the engine created as host closures are tracked
    void v;
  }
  gc(): void { /* nothing to collect */ }

  // test helpers ---------------------------------------------------------
  /** the value at a dotted global path (`gui.display.Call`) */
  path(p: string): Value {
    let v: Value = this.globals;
    for (const part of p.split(".")) {
      if (!isTable(v)) return undefined;
      v = this.get(v, part);
    }
    return v;
  }
  /** call the value at a dotted path */
  invoke(p: string, ...args: Value[]): Value[] {
    const f = this.path(p);
    if (!isFunc(f)) throw new Error(`MockVM.invoke: ${p} is not a function`);
    return this.call(f, args);
  }
}
