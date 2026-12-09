import { test } from "node:test";
import assert from "node:assert/strict";
import { gameRig } from "./helpers.ts";
import { RUNNING, STOPPED, TIMED } from "../src/systems/threads.ts";
import type { Value } from "../src/vm.ts";

async function setup() {
  const r = await gameRig();
  const vm = r.vm();
  const calls: Value[][] = [];
  const f = vm.script((a) => { calls.push(a); });
  return { r, vm, f, calls, e: r.engine };
}

test("Start with no delay runs at once, then once per frame with the four values", async () => {
  const { vm, f, calls, e } = await setup();
  const h = vm.newUserdata(7);
  vm.invoke("task.Start", f, 0, h, undefined, "a", "b");
  assert.equal(calls.length, 1);
  assert.deepEqual(calls[0], [h, undefined, "a", "b"]);
  await e.runFrames(3);
  assert.equal(calls.length, 4);
  assert.equal(vm.invoke("task.IsRunning", f)[0], 1);
  assert.ok(Math.abs((vm.invoke("task.GetTime", f)[0] as number) - 3 * e.dt) < 1e-6);
});

test("Start's delay: timed until the delay passes", async () => {
  const { vm, f, calls, e } = await setup();
  vm.invoke("task.Start", f, 0.08);
  assert.equal(calls.length, 0);
  assert.equal(e.threads.find(f)!.state, TIMED);
  await e.runFrames(2);                // 0.0667 s
  assert.equal(calls.length, 0);
  await e.runFrames(2);                // 0.1333 s
  assert.equal(calls.length, 2);
  assert.equal(e.threads.find(f)!.state, RUNNING);
});

test("Stop: at once (clock zeroed); with t, after t; a sleeping thread stops when the sleep ends", async () => {
  const { vm, f, calls, e } = await setup();
  vm.invoke("task.Start", f);
  vm.invoke("task.Stop", f);
  assert.equal(e.threads.find(f)!.state, STOPPED);
  assert.equal(vm.invoke("task.GetTime", f)[0], 0);
  assert.equal(vm.invoke("task.IsRunning", f)[0], undefined);
  await e.runFrames(2);
  assert.equal(calls.length, 1);

  vm.invoke("task.Start", f);              // reuses the record
  assert.equal(e.threads.records.length, 1);
  vm.invoke("task.Stop", f, 0.1);
  await e.runFrames(2);
  assert.equal(e.threads.find(f)!.state, RUNNING);
  await e.runFrames(2);
  assert.equal(e.threads.find(f)!.state, STOPPED);

  vm.invoke("task.Start", f);
  vm.invoke("task.Sleep", f, 0.05);
  vm.invoke("task.Stop", f);
  assert.equal(e.threads.find(f)!.state, TIMED);
  await e.runFrames(2);
  assert.equal(e.threads.find(f)!.state, STOPPED);
});

test("Sleep and Wake, with and without rewind", async () => {
  const { vm, f, calls, e } = await setup();
  vm.invoke("task.Start", f);
  await e.runFrames(3);
  vm.invoke("task.Sleep", f, 10);
  const n = calls.length;
  await e.runFrames(3);
  assert.equal(calls.length, n);
  const before = e.threads.find(f)!.sleepStart;
  vm.invoke("task.Wake", f, 1);
  assert.equal(e.threads.find(f)!.clock, before);
  await e.runFrames(1);
  assert.equal(calls.length, n + 1);
  vm.invoke("task.Sleep", f, 10);
  await e.runFrames(1);
  const c = e.threads.find(f)!.clock;
  vm.invoke("task.Wake", f);
  assert.equal(e.threads.find(f)!.clock, c);
});

test("GetTime of an unknown function is 0; a thread's Lua error is recorded, the engine runs on", async () => {
  const { vm, e } = await setup();
  assert.equal(vm.invoke("task.GetTime", vm.script(() => {}))[0], 0);
  const bad = vm.script(() => { throw new Error("bad thread"); });
  vm.invoke("task.Start", bad);
  await e.runFrames(2);
  assert.equal(e.failures.filter((x) => x.where === "task").length, 3);
});

test("a new Lua state drops every thread", async () => {
  const { vm, f, e } = await setup();
  vm.invoke("task.Start", f);
  await e.enter("startup/e");
  assert.equal(e.threads.records.length, 0);
});
