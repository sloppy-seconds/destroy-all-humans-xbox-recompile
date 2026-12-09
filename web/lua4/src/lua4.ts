// LuaVM: the `VM` contract on Lua 4.0 compiled to wasm and patched to match the game
// (build/lua4wasm, tools/build_lua4_wasm.sh).
//
// Conventions (Lua 4.0 has no booleans and byte strings):
// - Values read from Lua are never booleans: true goes in as 1, false as nil.
// - Strings are byte strings: byte b <-> UTF-16 code unit b (Latin-1), so any Lua
//   string round-trips exactly. A JS string with a code unit above 0xFF is sent as
//   its UTF-8 bytes instead.
// - A table or function read from Lua becomes a locked Lua ref. The same Lua
//   object gives the same JS object while that object is alive; refs are released
//   by unref() or, failing that, when the JS object is garbage-collected.
// - Userdata are Lua 4.0 userdata (lua_pushusertag): a pointer and a tag, compared
//   by value. Tag 0 is plain userdata; any other tag must come from newtag().
// - One module instance (one wasm memory) per VM.

import { LuaError } from "./vm.ts";
import type { Func, HostFn, Table, Userdata, Value, VM } from "./vm.ts";

/* Lua 4.0 type codes (lua.h) */
const T_NONE = -1, T_USERDATA = 0, T_NIL = 1, T_NUMBER = 2, T_STRING = 3, T_TABLE = 4, T_FUNCTION = 5;
const MULTRET = -1;
const STATUS_TEXT: Record<number, string> = {
  1: "runtime error", 2: "cannot read file", 3: "syntax error",
  4: "memory allocation error", 5: "error in error handling",
};

// The emscripten module's surface used here (see EXPORTS in tools/build_lua4_wasm.sh).
interface Lua4Module {
  HEAPU8: Uint8Array;
  HEAP32: Int32Array;
  lua4host: unknown;
  _malloc(n: number): number;
  _free(p: number): void;
  _lua4_open(stacksize: number): number;
  _lua_close(L: number): void;
  _lua_gettop(L: number): number;
  _lua_settop(L: number, i: number): void;
  _lua_pushvalue(L: number, i: number): void;
  _lua_stackspace(L: number): number;
  _lua_type(L: number, i: number): number;
  _lua_tonumber(L: number, i: number): number;
  _lua_tostring(L: number, i: number): number;
  _lua_strlen(L: number, i: number): number;
  _lua_touserdata(L: number, i: number): number;
  _lua_tag(L: number, i: number): number;
  _lua_topointer(L: number, i: number): number;
  _lua_pushnil(L: number): void;
  _lua_pushnumber(L: number, n: number): void;
  _lua_pushlstring(L: number, p: number, n: number): void;
  _lua_newtable(L: number): void;
  _lua_ref(L: number, lock: number): number;
  _lua_getref(L: number, ref: number): number;
  _lua_unref(L: number, ref: number): void;
  _lua4_pushhost(L: number, id: number): void;
  _lua4_pushusertag(L: number, p: number, tag: number): number;
  _lua4_call(L: number, nargs: number, nresults: number): number;
  _lua4_gettable(L: number): number;
  _lua4_settable(L: number): number;
  _lua4_next(L: number): number;
  _lua4_getglobal(L: number): number;
  _lua4_setglobal(L: number): number;
  _lua4_gc(L: number): number;
  _lua4_dobuffer(L: number, p: number, n: number, name: number): number;
  _lua4_load(L: number, p: number, n: number, name: number): number;
  _lua4_clearerror(): void;
  _lua4_errmsg(): number;
  _lua4_errtrace(): number;
  _lua_getgccount(L: number): number;
  _lua_getgcthreshold(L: number): number;
}
type ModuleFactory = (opts?: object) => Promise<Lua4Module>;

export interface CreateOptions {
  /** lua_open's stacksize argument; 0 (default) = Lua's DEFAULT_STACK_SIZE (1024). */
  stackSize?: number;
  /** Path or URL of the emscripten module (lua4.mjs). Default: $LUA4_WASM, else
   *  build/lua4wasm/lua4.mjs at the repository root. */
  modulePath?: string | URL;
}

let factoryCache: { key: string; factory: ModuleFactory } | undefined;
function toURL(p: string | URL): URL {
  if (p instanceof URL) return p;
  if (/^[a-z][a-z0-9+.-]*:\/\//i.test(p)) return new URL(p);
  const proc = (globalThis as { process?: { cwd(): string } }).process;
  return new URL(p.startsWith("/") ? `file://${p}` : `file://${proc ? proc.cwd() : ""}/${p}`);
}
async function loadFactory(path?: string | URL): Promise<ModuleFactory> {
  const env = (globalThis as { process?: { env?: Record<string, string | undefined> } }).process?.env;
  const url = path !== undefined ? toURL(path)
    : env?.LUA4_WASM ? toURL(env.LUA4_WASM)
    : new URL("../../../build/lua4wasm/lua4.mjs", import.meta.url);
  const key = url.href;
  if (factoryCache?.key !== key) {
    const mod = await import(key) as { default: ModuleFactory };
    factoryCache = { key, factory: mod.default };
  }
  return factoryCache.factory;
}

/** Create a Lua 4.0 state configured as the game's (base, string, math without random). */
export async function createVM(opts: CreateOptions = {}): Promise<LuaVM> {
  const factory = await loadFactory(opts.modulePath);
  const m = await factory();
  return new LuaVM(m, opts.stackSize ?? 0);
}

type Ref = (Table | Func) & { dead?: boolean };

export class LuaVM implements VM {
  hooks: VM["hooks"] = {};
  /** Exceptions thrown by hooks (they cannot unwind through C, so they are kept here). */
  readonly hookErrors: unknown[] = [];

  private readonly m: Lua4Module;
  private readonly L: number;
  private scratch = 0;
  private scratchSize = 0;
  private readonly hostFns: ({ fn: HostFn; name: string } | undefined)[] = [undefined];
  private readonly byPointer = new Map<number, WeakRef<Ref>>();
  private readonly ptrOf = new WeakMap<Ref, number>();
  private readonly finalizer = new FinalizationRegistry<{ ref: number; ptr: number }>(
    ({ ref, ptr }) => this.release(ref, ptr));
  private closed = false;

  constructor(m: Lua4Module, stackSize: number) {
    this.m = m;
    m.lua4host = {
      call: (L: number, id: number, nargs: number) => this.hostCall(L, id, nargs),
      print: (p: number, n: number) => this.runHook(() => this.hooks.print?.(this.str(p, n))),
      alert: (p: number, n: number) => this.runHook(() => this.hooks.alert?.(this.str(p, n))),
      error: (p: number, n: number) => this.runHook(() => this.hooks.error?.(this.str(p, n))),
      loadFile: (name: number, bufPP: number, sizeP: number) => this.loadFileHook(name, bufPP, sizeP),
    };
    this.L = m._lua4_open(stackSize);
    if (!this.L) throw new LuaError("lua_open failed", "", 4);
  }

  // ----------------------------------------------------------------- contract

  doBuffer(chunk: Uint8Array, name: string): void {
    this.withBuffer(chunk, name, (p, n, np) => this.check(this.m._lua4_dobuffer(this.L, p, n, np)));
  }

  /** Parse (text) or undump (bytecode) without running. Not in the contract. */
  load(chunk: Uint8Array, name: string): Func {
    const base = this.m._lua_gettop(this.L);
    this.withBuffer(chunk, name, (p, n, np) => this.check(this.m._lua4_load(this.L, p, n, np)));
    const f = this.read(base + 1) as Func;
    this.m._lua_settop(this.L, base);
    return f;
  }

  getGlobal(name: string): Value {
    const base = this.enter(1);
    this.pushString(name);
    return this.op1(base, this.m._lua4_getglobal(this.L));
  }

  setGlobal(name: string, v: Value): void {
    const base = this.enter(2);
    this.pushString(name);
    this.push(v, base);
    this.op0(base, this.m._lua4_setglobal(this.L));
  }

  newTable(): Table {
    this.enter(1);
    this.m._lua_newtable(this.L);
    return this.refTop("table") as Table;
  }

  get(t: Table, k: Value): Value {
    const base = this.enter(2);
    this.push(t, base);
    this.push(k, base);
    return this.op1(base, this.m._lua4_gettable(this.L));
  }

  set(t: Table, k: Value, v: Value): void {
    const base = this.enter(3);
    this.push(t, base);
    this.push(k, base);
    this.push(v, base);
    this.op0(base, this.m._lua4_settable(this.L));
  }

  next(t: Table, k: Value): [Value, Value] | undefined {
    const base = this.enter(2);
    this.push(t, base);
    this.push(k, base);
    const status = this.m._lua4_next(this.L);
    if (status !== 0) this.fail(status, base);
    const key = this.read(base + 1);
    const val = key === undefined ? undefined : this.read(base + 2);
    this.m._lua_settop(this.L, base);
    return key === undefined ? undefined : [key, val];
  }

  host(fn: HostFn, name = "?"): Func {
    this.enter(1);
    const id = this.hostFns.length;
    if (id >= 1 << 24) throw new LuaError("too many host functions"); // ids travel as float
    this.hostFns.push({ fn, name });
    this.m._lua4_pushhost(this.L, id);
    return this.refTop("function") as Func;
  }

  call(f: Func, args: Value[], nresults?: number): Value[] {
    const base = this.enter(args.length + 1);
    this.push(f, base);
    for (const a of args) this.push(a, base);
    const status = this.m._lua4_call(this.L, args.length, nresults ?? MULTRET);
    if (status !== 0) this.fail(status, base);
    const top = this.m._lua_gettop(this.L);
    const out: Value[] = [];
    for (let i = base + 1; i <= top; i++) out.push(this.read(i));
    this.m._lua_settop(this.L, base);
    return out;
  }

  newUserdata(ptr: number, tag = 0): Userdata {
    return { kind: "userdata", ptr: ptr >>> 0, tag };
  }

  unref(v: Table | Func): void {
    const r = v as Ref;
    if (r.dead) return;
    r.dead = true;
    this.finalizer.unregister(r);
    const ptr = this.ptrOf.get(r);
    if (ptr !== undefined && this.byPointer.get(ptr)?.deref() === r) this.byPointer.delete(ptr);
    if (!this.closed) this.m._lua_unref(this.L, r.ref);
  }

  gc(): void {
    const base = this.enter(1);
    this.op0(base, this.m._lua4_gc(this.L));
  }

  // ------------------------------------------------------------------ extras

  /** lua_getgccount / lua_getgcthreshold, in Kbytes as Lua 4.0 reports them. */
  gcInfo(): { count: number; threshold: number } {
    return { count: this.m._lua_getgccount(this.L), threshold: this.m._lua_getgcthreshold(this.L) };
  }

  close(): void {
    if (this.closed) return;
    this.closed = true;
    this.m._lua_close(this.L);
  }

  // ---------------------------------------------------------------- internals

  private enter(n: number): number {
    if (this.closed) throw new LuaError("VM is closed");
    if (this.m._lua_stackspace(this.L) < n + 2) throw new LuaError("stack overflow (host API)");
    return this.m._lua_gettop(this.L);
  }

  private op0(base: number, status: number): void {
    if (status !== 0) this.fail(status, base);
    this.m._lua_settop(this.L, base);
  }

  private op1(base: number, status: number): Value {
    if (status !== 0) this.fail(status, base);
    const v = this.read(base + 1);
    this.m._lua_settop(this.L, base);
    return v;
  }

  private check(status: number): void {
    if (status !== 0) this.fail(status, this.m._lua_gettop(this.L));
  }

  private fail(status: number, base: number): never {
    this.m._lua_settop(this.L, base);
    const mp = this.m._lua4_errmsg();
    const tp = this.m._lua4_errtrace();
    const msg = mp ? this.cstr(mp) : (STATUS_TEXT[status] ?? `status ${status}`);
    const tb = tp ? this.cstr(tp) : "";
    throw new LuaError(msg, tb, status);
  }

  private withBuffer(chunk: Uint8Array, name: string, f: (p: number, n: number, np: number) => void): void {
    if (this.closed) throw new LuaError("VM is closed");
    const nb = encode(name);
    const p = this.m._malloc(chunk.length || 1);
    const np = this.m._malloc(nb.length + 1);
    try {
      this.m.HEAPU8.set(chunk, p);
      this.m.HEAPU8.set(nb, np);
      this.m.HEAPU8[np + nb.length] = 0;
      f(p, chunk.length, np);
    } finally {
      this.m._free(np);
      this.m._free(p);
    }
  }

  private str(p: number, n: number): string {
    const h = this.m.HEAPU8;
    let s = "";
    for (let i = 0; i < n; i += 8192)
      s += String.fromCharCode.apply(null, h.subarray(p + i, p + Math.min(n, i + 8192)) as unknown as number[]);
    return s;
  }

  private cstr(p: number): string {
    const h = this.m.HEAPU8;
    let e = p;
    while (h[e] !== 0) e++;
    return this.str(p, e - p);
  }

  private pushString(s: string): void {
    const b = encode(s);
    if (b.length > this.scratchSize) {
      if (this.scratch) this.m._free(this.scratch);
      this.scratchSize = Math.max(256, b.length * 2);
      this.scratch = this.m._malloc(this.scratchSize);
    }
    this.m.HEAPU8.set(b, this.scratch);
    this.m._lua_pushlstring(this.L, this.scratch, b.length);
  }

  /** push v; on failure restore the stack to base and throw */
  private push(v: Value, base: number): void {
    const L = this.L;
    switch (typeof v) {
      case "undefined": this.m._lua_pushnil(L); return;
      case "boolean": if (v) this.m._lua_pushnumber(L, 1); else this.m._lua_pushnil(L); return;
      case "number": this.m._lua_pushnumber(L, v); return;
      case "string": this.pushString(v); return;
      case "object": {
        if (v === null) { this.m._lua_pushnil(L); return; }
        if (v.kind === "userdata") {
          if (!this.m._lua4_pushusertag(L, v.ptr >>> 0, v.tag)) {
            this.m._lua_settop(L, base);
            throw new LuaError(`invalid tag for a userdata (${v.tag})`);
          }
          return;
        }
        if (v.kind === "table" || v.kind === "function") {
          if ((v as Ref).dead || !this.m._lua_getref(L, v.ref)) {
            this.m._lua_settop(L, base);
            throw new LuaError(`${v.kind} ref ${v.ref} was released`);
          }
          return;
        }
      }
    }
    this.m._lua_settop(L, base);
    throw new LuaError(`cannot pass ${typeof v} to Lua`);
  }

  private read(i: number): Value {
    const m = this.m, L = this.L;
    switch (m._lua_type(L, i)) {
      case T_NONE: case T_NIL: return undefined;
      case T_NUMBER: return m._lua_tonumber(L, i);
      case T_STRING: return this.str(m._lua_tostring(L, i) >>> 0, m._lua_strlen(L, i) >>> 0);
      case T_USERDATA: return { kind: "userdata", ptr: m._lua_touserdata(L, i) >>> 0, tag: m._lua_tag(L, i) };
      case T_TABLE: return this.refAt(i, "table");
      case T_FUNCTION: return this.refAt(i, "function");
    }
    throw new LuaError(`unknown Lua type at stack index ${i}`);
  }

  private refAt(i: number, kind: "table" | "function"): Ref {
    const ptr = this.m._lua_topointer(this.L, i) >>> 0;
    const known = this.byPointer.get(ptr)?.deref();
    if (known && !known.dead) return known;
    this.m._lua_pushvalue(this.L, i);
    return this.refTop(kind, ptr);
  }

  /** lock-ref the value on top (popping it) */
  private refTop(kind: "table" | "function", ptr?: number): Ref {
    ptr ??= this.m._lua_topointer(this.L, -1) >>> 0;
    const ref = this.m._lua_ref(this.L, 1);
    const r: Ref = { kind, ref } as Ref;
    this.byPointer.set(ptr, new WeakRef(r));
    this.ptrOf.set(r, ptr);
    this.finalizer.register(r, { ref, ptr }, r);
    return r;
  }

  private release(ref: number, ptr: number): void {
    const w = this.byPointer.get(ptr);
    if (w && w.deref() === undefined) this.byPointer.delete(ptr);
    if (!this.closed) this.m._lua_unref(this.L, ref);
  }

  private runHook(f: () => void): void {
    try { f(); } catch (e) { this.hookErrors.push(e); }
  }

  private loadFileHook(namePtr: number, bufPP: number, sizeP: number): number {
    try {
      const bytes = this.hooks.loadFile?.(this.cstr(namePtr));
      if (!bytes) return 0;
      const p = this.m._malloc(bytes.length || 1);
      this.m.HEAPU8.set(bytes, p);
      this.m.HEAP32[bufPP >> 2] = p;
      this.m.HEAP32[sizeP >> 2] = bytes.length;
      return 1;
    } catch (e) {
      this.hookErrors.push(e);
      return 0;
    }
  }

  /** the JS end of host_tramp: args at 1..nargs; returns the result count, or -1
   *  with the error message on top of the stack */
  private hostCall(L: number, id: number, nargs: number): number {
    const m = this.m;
    try {
      const h = this.hostFns[id];
      if (!h) throw new Error(`unknown host function id ${id}`);
      const args: Value[] = [];
      for (let i = 1; i <= nargs; i++) args.push(this.read(i));
      m._lua_settop(L, 0);
      const res = h.fn(args) ?? [];
      if (m._lua_stackspace(L) < res.length + 2) throw new Error(`${h.name}: too many results`);
      for (const v of res) this.push(v, 0);
      return res.length;
    } catch (e) {
      const ctor = (e as { constructor?: { name?: string } } | null)?.constructor?.name;
      if (ctor === "EmscriptenSjLj" || ctor === "ExitStatus" || e instanceof WebAssembly.Exception) throw e;
      m._lua_settop(L, 0);
      this.pushString(e instanceof Error ? e.message : String(e));
      return -1;
    }
  }
}

/** Latin-1 when every code unit fits a byte, else UTF-8 */
function encode(s: string): Uint8Array {
  const b = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) {
    const c = s.charCodeAt(i);
    if (c > 0xff) return new TextEncoder().encode(s);
    b[i] = c;
  }
  return b;
}
