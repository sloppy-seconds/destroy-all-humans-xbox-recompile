// Unit tests of the VM contract (docs/lua-engine-plan.md) on the wasm build.
import { test } from "node:test";
import assert from "node:assert/strict";
import { createVM, LuaError, LuaVM } from "../src/index.ts";
import type { Func, Table, Value } from "../src/index.ts";

const enc = (s: string) => new TextEncoder().encode(s);
async function vmWithOutput(): Promise<{ vm: LuaVM; out: string[]; alerts: string[] }> {
  const vm = await createVM();
  const out: string[] = [], alerts: string[] = [];
  vm.hooks.print = (s) => out.push(s);
  vm.hooks.alert = (s) => alerts.push(s);
  return { vm, out, alerts };
}

test("values round-trip through globals", async () => {
  const vm = await createVM();
  const cases: [Value, Value][] = [
    [undefined, undefined], [0, 0], [-2.5, -2.5], [1e30, Math.fround(1e30)],
    [0.1, Math.fround(0.1)],                    // numbers are float
    [Infinity, Infinity], ["", ""], ["héllo\0wörld\xff", "héllo\0wörld\xff"],
    [true, 1], [false, undefined],              // Lua 4.0 has no booleans
  ];
  for (const [v, want] of cases) {
    vm.setGlobal("x", v);
    assert.deepEqual(vm.getGlobal("x"), want, `round-trip ${String(v)}`);
  }
  vm.setGlobal("x", 0 / 0);
  assert.ok(Number.isNaN(vm.getGlobal("x")));
  // non-Latin-1 text goes in as UTF-8 bytes
  vm.setGlobal("x", "€");
  vm.doBuffer(enc("n = strlen(x)"), "=t");
  assert.equal(vm.getGlobal("n"), 3);
  assert.equal(vm.getGlobal("x"), "\xe2\x82\xac");
});

test("numbers read from Lua are float", async () => {
  const vm = await createVM();
  vm.doBuffer(enc("a = 1/3; b = 16777217; c = 2^128; d = 2^-149; e = 2^-150"), "=t");
  assert.equal(vm.getGlobal("a"), Math.fround(1 / 3));
  assert.equal(vm.getGlobal("b"), 16777216);
  assert.equal(vm.getGlobal("c"), Infinity);
  assert.equal(vm.getGlobal("d"), 2 ** -149);
  assert.equal(vm.getGlobal("e"), 0);
});

test("game configuration: libraries and globals", async () => {
  const { vm, out } = await vmWithOutput();
  vm.doBuffer(enc(`print(_VERSION, type(random), type(randomseed), type(sin), type(strfind),
    type(read), type(write), type(getinfo), type(dofile), PI)`), "=t");
  assert.deepEqual(out, ["Lua 4.0\tnil\tnil\tfunction\tfunction\tnil\tnil\tnil\tfunction\t3.141592741012573"]);
});

test("tables: newTable, get, set, next", async () => {
  const vm = await createVM();
  const t = vm.newTable();
  assert.equal(t.kind, "table");
  vm.set(t, "a", 1);
  vm.set(t, 1, "one");
  vm.set(t, 2.5, t);
  assert.equal(vm.get(t, "a"), 1);
  assert.equal(vm.get(t, 1), "one");
  assert.equal(vm.get(t, 2.5), t, "same Lua table gives the same JS object");
  assert.equal(vm.get(t, "missing"), undefined);
  const seen = new Map<Value, Value>();
  for (let e = vm.next(t, undefined); e; e = vm.next(t, e[0])) seen.set(e[0], e[1]);
  assert.equal(seen.size, 3);
  assert.equal(seen.get("a"), 1);
  assert.equal(seen.get(1), "one");
  vm.setGlobal("T", t);
  vm.doBuffer(enc("n = getn(T); s = T.a + 1"), "=t");
  assert.equal(vm.getGlobal("s"), 2);
  assert.equal(vm.getGlobal("T"), t);
  // set with a nil key raises a Lua error, it does not abort the VM
  assert.throws(() => vm.set(t, undefined, 1), (e: unknown) =>
    e instanceof LuaError && e.message === "table index is nil");
  assert.throws(() => vm.next(t, "nokey"), LuaError);
  assert.equal(vm.get(t, "a"), 1, "VM still usable");
});

test("tag methods run through get/set/getGlobal", async () => {
  const vm = await createVM();
  vm.doBuffer(enc(`
    tg = newtag()
    t = {}; settag(t, tg)
    settagmethod(tg, "index", function(t, k) return k .. "!" end)
    settagmethod(tg, "settable", function(t, k, v) rawset(t, k, v * 2) end)
    settagmethod(tag(nil), "getglobal", function(name) return "global " .. name end)`), "=t");
  const t = vm.getGlobal("t") as Table;
  assert.equal(vm.get(t, "x"), "x!");
  vm.set(t, "y", 21);
  assert.equal(vm.get(t, "y"), 42);
  assert.equal(vm.getGlobal("undefinedThing"), "global undefinedThing");
});

test("host functions: args, results, errors, reentrancy", async () => {
  const vm = await createVM();
  const calls: Value[][] = [];
  const add = vm.host((args) => { calls.push(args); return [(args[0] as number) + (args[1] as number), "x"]; }, "add");
  vm.setGlobal("add", add);
  vm.doBuffer(enc("a, b, c = add(2, 3)"), "=t");
  assert.deepEqual([vm.getGlobal("a"), vm.getGlobal("b"), vm.getGlobal("c")], [5, "x", undefined]);
  assert.deepEqual(calls, [[2, 3]], "the closure's upvalue is not visible as an argument");
  // all value kinds go both ways
  const echo = vm.host((args) => args, "echo");
  const t = vm.newTable();
  const u = vm.newUserdata(0x1234, 0);
  const r = vm.call(echo, [1, "s", t, u, undefined, add]);
  assert.deepEqual(r, [1, "s", t, u, undefined, add]);
  assert.equal(r[2], t);
  // no results
  const none = vm.host(() => [], "none");
  assert.deepEqual(vm.call(none, []), []);
  // a JS exception becomes a Lua error, catchable from Lua with call(..., "x")
  const boom = vm.host(() => { throw new Error("boom"); }, "boom");
  vm.setGlobal("boom", boom);
  vm.doBuffer(enc(`ok = call(boom, {}, "x", function() end)`), "=t");
  assert.equal(vm.getGlobal("ok"), undefined);
  assert.throws(() => vm.doBuffer(enc("boom()"), "=t"), (e: unknown) =>
    e instanceof LuaError && e.message === "boom" && e.status === 1);
  // reentrancy: a host function that calls back into Lua
  vm.doBuffer(enc("function twice(x) return x * 2 end"), "=t");
  const viaHost = vm.host((args) => vm.call(vm.getGlobal("twice") as Func, args), "viaHost");
  vm.setGlobal("viaHost", viaHost);
  vm.doBuffer(enc("z = viaHost(21) + 1"), "=t");
  assert.equal(vm.getGlobal("z"), 43);
  // a Lua error inside a nested call propagates out through the host function
  vm.doBuffer(enc("function bad() error('inner') end"), "=t");
  const relay = vm.host(() => vm.call(vm.getGlobal("bad") as Func, []), "relay");
  assert.throws(() => vm.call(relay, []), (e: unknown) => e instanceof LuaError && e.message === "inner");
});

test("call: nresults and errors", async () => {
  const vm = await createVM();
  vm.doBuffer(enc("function f(...) return arg.n, arg[1], arg[2] end"), "=t");
  const f = vm.getGlobal("f") as Func;
  assert.equal(f.kind, "function");
  assert.deepEqual(vm.call(f, ["a", "b"]), [2, "a", "b"]);
  assert.deepEqual(vm.call(f, [], 1), [0]);
  assert.deepEqual(vm.call(f, [], 5), [0, undefined, undefined, undefined, undefined]);
  vm.doBuffer(enc("function g() local t = nil; return t.x end"), "@g.lua");
  assert.throws(() => vm.call(vm.getGlobal("g") as Func, []), (e: unknown) => {
    assert.ok(e instanceof LuaError);
    assert.equal(e.message, "attempt to index local `t' (a nil value)");
    assert.match(e.traceback, /g\.lua': line 1/);
    return true;
  });
  assert.throws(() => vm.call(vm.newTable() as unknown as Func, []), LuaError);
});

test("doBuffer errors: syntax and runtime, with alert text", async () => {
  const { vm, alerts } = await vmWithOutput();
  assert.throws(() => vm.doBuffer(enc("x = = 1"), "@s.lua"), (e: unknown) =>
    e instanceof LuaError && e.status === 3 && /expected/.test(e.message));
  assert.throws(() => vm.doBuffer(enc("error('mine')"), "@r.lua"), (e: unknown) =>
    e instanceof LuaError && e.status === 1 && e.message === "mine");
  // stock _ERRORMESSAGE formats the message and hands it to _ALERT
  assert.equal(alerts.at(-1), "error: mine\n");  // level 1 is `error' itself (C): no line
  assert.throws(() => vm.doBuffer(enc("\nlocal x = nil + 1"), "@r.lua"));
  assert.equal(alerts.at(-1), "error: attempt to perform arithmetic on a nil value\n  <file `r.lua': line 2>\n");
  // a damaged precompiled chunk fails in undump
  const bad = new Uint8Array([0x1b, 0x4c, 0x75, 0x61, 0x40, 1, 4, 4, 4, 32, 6, 9, 8]);
  assert.throws(() => vm.load(bad, "=bad"), (e: unknown) => e instanceof LuaError && e.status === 3);
});

test("load: parse without running", async () => {
  const vm = await createVM();
  const f = vm.load(enc("ran = 1; return 7"), "=t");
  assert.equal(vm.getGlobal("ran"), undefined);
  assert.deepEqual(vm.call(f, []), [7]);
  assert.equal(vm.getGlobal("ran"), 1);
});

test("hooks: print, alert, loadFile (dofile), error", async () => {
  const { vm, out, alerts } = await vmWithOutput();
  const files: Record<string, string> = { "lib.lua": "libval = 5; return 1, 2" };
  vm.hooks.loadFile = (name) => (name in files ? enc(files[name]) : undefined);
  vm.doBuffer(enc(`print("a", 1, nil) _ALERT("warn\\n") r1, r2 = dofile("lib.lua") r3 = dofile("nope.lua")`), "=t");
  assert.deepEqual(out, ["a\t1\tnil"]);
  assert.deepEqual(alerts, ["warn\n"]);
  assert.equal(vm.getGlobal("libval"), 5);
  assert.deepEqual([vm.getGlobal("r1"), vm.getGlobal("r2"), vm.getGlobal("r3")], [1, 2, undefined]);
  // lstate.c's errormessage is replaced by the base library's; the host's error
  // hook is reached only when _ERRORMESSAGE is that original function
  const errs: string[] = [];
  vm.hooks.error = (s) => errs.push(s);
  assert.throws(() => vm.doBuffer(enc("error('x')"), "=t"));
  assert.deepEqual(errs, []);
  // a throwing hook does not break the VM
  vm.hooks.print = () => { throw new Error("hook"); };
  vm.doBuffer(enc("print(1)"), "=t");
  assert.equal(vm.hookErrors.length, 1);
});

test("userdata: pointer and tag, compared by value", async () => {
  const vm = await createVM();
  vm.doBuffer(enc("ut = newtag()"), "=t");
  const tag = vm.getGlobal("ut") as number;
  const u = vm.newUserdata(0xdeadbeef, tag);
  vm.setGlobal("u", u);
  vm.setGlobal("u2", vm.newUserdata(0xdeadbeef, tag));
  vm.doBuffer(enc("same = (u == u2) and 1; t = tag(u); ty = type(u)"), "=t");
  assert.deepEqual([vm.getGlobal("same"), vm.getGlobal("t"), vm.getGlobal("ty")], [1, tag, "userdata"]);
  assert.deepEqual(vm.getGlobal("u"), { kind: "userdata", ptr: 0xdeadbeef, tag });
  assert.throws(() => vm.setGlobal("v", vm.newUserdata(1, 999)), LuaError);
});

test("refs: unref releases, gc collects", async () => {
  const vm = await createVM();
  let t: Table | undefined = vm.newTable();
  vm.set(t, 1, "x".repeat(100000));
  const before = vm.gcInfo().count;
  vm.unref(t);
  assert.throws(() => vm.get(t!, 1), LuaError, "a released ref cannot be used");
  t = undefined;
  vm.gc();
  const after = vm.gcInfo().count;
  assert.ok(after < before - 50, `gc freed the table (${before}K -> ${after}K)`);
  // a referenced table survives gc
  const keep = vm.newTable();
  vm.set(keep, "k", "v");
  vm.gc();
  assert.equal(vm.get(keep, "k"), "v");
  // refs of the same Lua object are shared until unref
  vm.setGlobal("G", keep);
  assert.equal(vm.getGlobal("G"), keep);
  vm.unref(keep);
  const again = vm.getGlobal("G") as Table;
  assert.notEqual(again, keep);
  assert.equal(vm.get(again, "k"), "v");
});

