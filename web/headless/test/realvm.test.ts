// The engine on the real wasm VM (web/lua4), with Lua written for this test (no game
// content). Skipped while the wasm build is absent: then only MockVM exists.
import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { Engine } from "../src/engine.ts";
import { MapScriptSource } from "../src/scripts.ts";
import type { VM } from "../src/vm.ts";

const WASM = fileURLToPath(new URL("../../../build/lua4wasm/lua4.mjs", import.meta.url));
const skip = !existsSync(WASM) && "build/lua4wasm absent (tools/build_lua4_wasm.sh): MockVM only";

const IGNITION = `
  ticks = 0
  CopyTable({ a = { 1 } })
  driver.SetProcessFunc(function() frames = (frames or 0) + 1 end)
  driver.CreateMode("not the game mode")
  helperLoaded = dofile("helper")
`;
const HELPER = `
  return 1
`;

test("boot, process function, dofile and threads on the real VM", { skip }, async () => {
  const { createVM } = await import("../../lua4/src/index.ts") as { createVM: () => Promise<VM> };
  const enc = (s: string) => new TextEncoder().encode(s);
  const scripts = new MapScriptSource().add("startup/e", "ignition", enc(IGNITION)).add("startup/e", "helper", enc(HELPER));
  const e = new Engine({ createVM, scripts });
  await e.enter("startup/e");
  assert.deepEqual(e.failures, []);
  assert.equal(e.vm.getGlobal("helperLoaded"), 1);
  assert.equal(e.vm.getGlobal("true"), 1);
  assert.equal(e.vm.getGlobal("mission"), undefined);
  e.install("game");
  e.run(enc(`
    function job(a, b, s1, s2) ticks = ticks + 1; last = s1 end
    task.Start(job, 0, nil, nil, "x", "y")
    stopper = 0
    function later() stopper = stopper + 1 end
    task.Start(later, 0.1)
    progress.AddS32("score", 41.7)
    score = progress.FindS32("score")
    hud.radar.AddTag("t", "k")
  `), "=test");
  assert.deepEqual(e.failures, []);
  assert.equal(e.vm.getGlobal("ticks"), 1);
  await e.runFrames(5);
  assert.equal(e.vm.getGlobal("ticks"), 6);
  assert.equal(e.vm.getGlobal("last"), "x");
  assert.equal(e.vm.getGlobal("frames"), 5);
  assert.equal(e.vm.getGlobal("stopper"), 3);  // timed for 0.1 s, then once per frame
  e.run(enc(`task.Stop(job) running = task.IsRunning(job)`), "=stop");
  assert.equal(e.vm.getGlobal("running"), undefined);
  assert.equal(e.vm.getGlobal("score"), 41);
  assert.equal(e.radar.lists.tag.length, 1);
  e.run(enc(`error("deliberate")`), "=err");
  assert.equal(e.failures.length, 1);
});
