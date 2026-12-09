import { test } from "node:test";
import assert from "node:assert/strict";
import { MockVM, LuaError, luaEquals, truthy, lbool } from "../src/vm.ts";

test("MockVM tables, globals, next order and float keys", () => {
  const vm = new MockVM();
  const t = vm.newTable();
  vm.set(t, "a", 1); vm.set(t, 2, "b"); vm.set(t, 0.1, "c");
  assert.equal(vm.get(t, "a"), 1);
  assert.equal(vm.get(t, Math.fround(0.1)), "c");
  const keys: unknown[] = [];
  for (let e = vm.next(t, undefined); e; e = vm.next(t, e[0])) keys.push(e[0]);
  assert.deepEqual(keys, ["a", 2, Math.fround(0.1)]);
  vm.set(t, "a", undefined);
  assert.equal(vm.get(t, "a"), undefined);
  vm.setGlobal("g", t);
  assert.ok(luaEquals(vm.getGlobal("g"), t));
  assert.throws(() => vm.set(t, undefined, 1), LuaError);
});

test("MockVM host functions, calls, result adjustment and chunks", () => {
  const vm = new MockVM();
  const f = vm.host((a) => [a.length, "x", "y"], "f");
  assert.deepEqual(vm.call(f, [1, 2]), [2, "x", "y"]);
  assert.deepEqual(vm.call(f, [], 1), [0]);
  assert.deepEqual(vm.call(f, [], 4), [0, "x", "y", undefined]);
  assert.throws(() => vm.doBuffer(new Uint8Array(1), "none"), LuaError);
  let ran = 0;
  vm.chunks.set("c", () => { ran++; });
  vm.doBuffer(new Uint8Array(1), "c");
  assert.equal(ran, 1);
  const thrower = vm.host(() => { throw new Error("boom"); });
  assert.throws(() => vm.call(thrower, []), LuaError);
});

test("Lua 4.0 truth and the engine's booleans", () => {
  assert.equal(truthy(0), true);
  assert.equal(truthy(undefined), false);
  assert.equal(lbool(true), 1);
  assert.equal(lbool(false), undefined);
});
