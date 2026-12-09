import { test } from "node:test";
import assert from "node:assert/strict";
import { gameRig } from "./helpers.ts";
import { ACTIVE, FALSE, IDLE, TRUE } from "../src/systems/missions.ts";
import type { MockVM } from "../src/vm.ts";
import type { Value } from "../src/vm.ts";

// a synthetic objective type: one of the engine's objective-type names (an XBE string)
const TYPE = "player";

function missionTable(vm: MockVM, trace: string[], objectives: string[]) {
  const m = vm.newTable();
  for (const fn of ["Start", "Stop"]) vm.set(m, fn, vm.script((a) => { trace.push(`mission.${fn}:${a.length}`); }));
  for (const o of objectives) {
    const t = vm.newTable();
    vm.set(t, "type", TYPE);
    for (const fn of ["Init", "Start", "Stop", "StopTrue", "StopFalse"]) {
      vm.set(t, fn, vm.script((a: Value[]) => { trace.push(`${o}.${fn}:${a.length - 1}`); }));
    }
    vm.set(m, o, t);
  }
  const untyped = vm.newTable();
  vm.set(m, "notAnObjective", untyped);
  const wrongType = vm.newTable();
  vm.set(wrongType, "type", "no such objective type");
  vm.set(m, "unknownType", wrongType);
  return m;
}

test("RegisterMission builds objectives from typed entries; Start calls Init then the mission's Start", async () => {
  const r = await gameRig(), vm = r.vm(), e = r.engine, trace: string[] = [];
  vm.invoke("mission.RegisterMission", "m1", missionTable(vm, trace, ["o1", "o2"]));
  assert.deepEqual(e.missions.missions[0].objectives.map((o) => o.name), ["o1", "o2"]);
  assert.deepEqual(vm.invoke("mission.GetActive"), [undefined, undefined]);
  vm.invoke("mission.Start", "M1");
  assert.deepEqual(trace, ["o1.Init:0", "o2.Init:0", "mission.Start:1"]);
  const [name, tbl] = vm.invoke("mission.GetActive");
  assert.equal(name, "m1");
  assert.ok(e.missions.has(tbl));
});

test("objective state machine and handler order", async () => {
  const r = await gameRig(), vm = r.vm(), e = r.engine, trace: string[] = [];
  vm.invoke("mission.RegisterMission", "m", missionTable(vm, trace, ["a", "b"]));
  vm.invoke("mission.StartObjective", "a");       // no active mission: nothing
  assert.equal(trace.length, 0);
  vm.invoke("mission.Start", "m");
  trace.length = 0;
  vm.invoke("mission.StopObjective", "a");        // not active: nothing
  assert.equal(trace.length, 0);
  vm.invoke("mission.StartObjective", "a");
  vm.invoke("mission.StartObjective", "a");       // already active: nothing
  assert.deepEqual(trace, ["a.Start:0"]);
  assert.equal(vm.invoke("mission.GetObjectiveStatus", "a")[0], ACTIVE);
  assert.equal(vm.invoke("mission.GetObjectiveStatus", "b")[0], IDLE);
  assert.equal(vm.invoke("mission.GetObjectiveStatus", "zzz")[0], undefined);
  trace.length = 0;
  vm.invoke("mission.StopObjective", "a");        // ok absent: TRUE
  assert.deepEqual(trace, ["a.Stop:0", "a.StopTrue:0"]);
  assert.equal(vm.invoke("mission.GetObjectiveStatus", "a")[0], TRUE);
  vm.invoke("mission.StartObjective", "b");
  trace.length = 0;
  vm.invoke("mission.StopObjective", "b", undefined); // ok given as nil: FALSE
  assert.deepEqual(trace, ["b.Stop:0", "b.StopFalse:0"]);
  assert.equal(e.missions.objective("b")!.state, FALSE);
});

test("extra arguments are forwarded to the handlers; mission.Stop fails active objectives", async () => {
  const r = await gameRig(), vm = r.vm(), trace: string[] = [];
  vm.invoke("mission.RegisterMission", "m", missionTable(vm, trace, ["a", "b"]));
  vm.invoke("mission.Start", "m");
  trace.length = 0;
  vm.invoke("mission.StartObjective", "a", 5, 6);
  assert.deepEqual(trace, ["a.Start:2"]);
  vm.invoke("mission.StartObjective", "b");
  trace.length = 0;
  vm.invoke("mission.Stop");
  assert.deepEqual(trace, ["a.Stop:0", "a.StopFalse:0", "b.Stop:0", "b.StopFalse:0", "mission.Stop:1"]);
  assert.deepEqual(vm.invoke("mission.GetActive"), [undefined, undefined]);
});

test("mission.Call: the running object first, else (objective, func) of the active mission", async () => {
  const r = await gameRig(), vm = r.vm();
  const m = vm.newTable();
  const o = vm.newTable();
  vm.set(o, "type", TYPE);
  vm.set(o, "Helper", vm.script((a) => [a.length, "helped"]));
  vm.set(o, "Start", vm.script(() => vm.invoke("mission.Call", "Helper", 1)));
  vm.set(m, "obj", o);
  vm.invoke("mission.RegisterMission", "m", m);
  vm.invoke("mission.Start", "m");
  assert.deepEqual(vm.invoke("mission.Call", "obj", "Helper", 1, 2), [3, "helped"]);
  vm.invoke("mission.StartObjective", "obj");
  assert.equal(r.engine.missions.running.length, 0);
});
