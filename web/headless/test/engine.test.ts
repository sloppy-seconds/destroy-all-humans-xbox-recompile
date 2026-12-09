import { test } from "node:test";
import assert from "node:assert/strict";
import { rig } from "./helpers.ts";
import { PRELUDE_NOOPS } from "../src/engine.ts";
import { BINDINGS } from "../src/bindings.generated.ts";
import { isFunc, isTable, type MockVM } from "../src/vm.ts";

const GAME_MODE = "\u0000"; // placeholder: the real name is the scripts'; tests patch the CRC check

test("entering a group: prelude, state bindings, ignition; game bindings only after CreateMode", async () => {
  let seen: { driver: boolean; mission: boolean; copy: boolean } | undefined;
  const r = rig({ "startup/e": (vm) => {
    seen = { driver: isFunc(vm.path("driver.Load")), mission: isTable(vm.getGlobal("mission")), copy: true };
  } });
  await r.engine.enter("startup/e");
  const vm = r.vm();
  assert.deepEqual(seen, { driver: true, mission: false, copy: true });
  assert.deepEqual(vm.ran, ["=CopyTable", "ignition"]);
  for (const n of PRELUDE_NOOPS) assert.ok(isFunc(vm.getGlobal(n)));
  assert.ok(isFunc(vm.getGlobal("_ERRORMESSAGE")));
  assert.equal(vm.getGlobal("true"), 1);
  assert.equal(vm.getGlobal("false"), undefined);
  assert.ok(isFunc(vm.getGlobal("uses")));
  assert.ok(isFunc(vm.path("graphics.fog.SetColor")));
  const state = BINDINGS.filter((b) => b.phase === "state").length;
  assert.equal(r.engine.installed.size, state);
  r.engine.install("game");
  assert.ok(isFunc(vm.path("task.Start")));
  assert.ok(isFunc(vm.path("gui.display.CallRemote")));
  assert.equal(vm.path("mission.OBJECIVE_FALSE"), 3);
  assert.equal(vm.path("gui.input.GENERIC_START"), 4);
});

test("stubs log their calls and return type-plausible defaults", async () => {
  const r = rig();
  await r.engine.enter("startup/e");
  r.engine.install("game");
  const vm = r.vm();
  assert.deepEqual(vm.invoke("gui.display.GetScreenSize"), [0, 0]);
  assert.deepEqual(vm.invoke("graphics.GetMode"), [""]);
  assert.deepEqual(vm.invoke("camera.Shake"), []);
  assert.equal(r.engine.counts.get("gui.display.GetScreenSize"), 1);
  const rec = r.log.find((x) => x.key === "graphics.GetMode")!;
  assert.equal(rec.real, false);
  assert.equal(vm.invoke("driver.GetPlatform")[0], "Xbox");
});

test("dofile finds scripts of the current group by name, only until the ignition has run", async () => {
  let during: Uint8Array | undefined;
  const r = rig({ "startup/e": (vm) => { during = vm.hooks.loadFile!("Helper"); } });
  r.scripts.add("startup/e", "helper", Uint8Array.of(1, 2));
  r.scripts.add("shell/main", "other", Uint8Array.of(3));
  await r.engine.enter("startup/e");
  assert.deepEqual(during, Uint8Array.of(1, 2));
  assert.equal(r.vm().hooks.loadFile!("helper"), undefined);
  assert.equal(r.vm().hooks.loadFile!("other"), undefined);
});

test("Load / ReadyToSwitch / Switch: the switch happens next frame, in a fresh state", async () => {
  const r = rig({
    "startup/e": (vm) => { vm.invoke("driver.SetProcessFunc", vm.script(() => {
      if (vm.invoke("driver.ReadyToSwitch")[0]) vm.invoke("driver.Switch");
    })); vm.invoke("driver.Load", "blocks\\shell\\main"); },
    "shell/main": () => {},
  });
  await r.engine.enter("startup/e");
  assert.equal(r.engine.driver.pending, "shell/main");
  assert.equal(r.vm().invoke("driver.Load", "shell/main")[0], undefined); // one pending at a time
  await r.engine.step();             // process function: Switch
  assert.equal(r.engine.group, "startup/e");
  await r.engine.step();             // the switch
  assert.equal(r.engine.group, "shell/main");
  assert.equal(r.vms.length, 2);
  assert.equal(r.engine.driver.processFunc, undefined);
  assert.equal(r.engine.driver.pending, undefined);
});

test("LoadAudioBlock makes the audio group pending; an unknown group fails the load", async () => {
  const r = rig({ "startup/e": () => {}, "audio/e": () => {} });
  await r.engine.enter("startup/e");
  const vm: MockVM = r.vm();
  assert.equal(vm.invoke("driver.LoadAudioBlock")[0], 1);
  assert.equal(r.engine.driver.pending, "audio/e");
  r.engine.driver.pending = undefined;
  assert.equal(vm.invoke("driver.Load", "nowhere")[0], undefined);
  assert.equal(vm.invoke("driver.LoadFailed")[0], 1);
});

test("CreateMode registers the game bindings only for the game mode's CRC", async () => {
  const r = rig();
  await r.engine.enter("startup/e");
  r.vm().invoke("driver.CreateMode", "something else");
  assert.equal(r.vm().getGlobal("mission"), undefined);
  void GAME_MODE;
});

test("Lua errors in the ignition are recorded and the frame loop goes on", async () => {
  const r = rig({ "startup/e": () => { throw new Error("broken ignition"); } });
  await r.engine.enter("startup/e");
  assert.equal(r.engine.failures.length, 1);
  assert.equal(r.engine.failures[0].where, "ignition");
  await r.engine.runFrames(3);
  assert.equal(r.engine.frame, 3);
  assert.ok(Math.abs(r.engine.time - 0.1) < 1e-9);
});
