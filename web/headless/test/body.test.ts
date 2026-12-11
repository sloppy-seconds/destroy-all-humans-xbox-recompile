import { test } from "node:test";
import assert from "node:assert/strict";
import { Body, STEP, THRUST_TIME } from "../src/body.ts";
import { Player } from "../src/systems/player.ts";

/** frames of A: `held(f)` per 1/30 s step; returns the body after `n` steps */
function fly(held: (f: number) => boolean, n: number, enable = true) {
  const b = new Body(0);
  const zs: number[] = [], phases: string[] = [];
  for (let f = 0; f < n; f++) { b.update(STEP, 0, held(f), enable); zs.push(b.z); phases.push(b.phase); }
  return { b, zs, phases };
}

test("a jump's apex is the measured 1.737", () => {
  const { zs, phases } = fly((f) => f === 0, 60);
  assert.ok(Math.abs(Math.max(...zs) - 1.737) < 0.005);
  assert.equal(phases.at(-1), "ground");
});

test("the jetpack: A again in the air; the thrust stops at 3.2 s though A is held", () => {
  const { zs, phases } = fly((f) => f === 0 || f >= 2, 300);
  const start = phases.indexOf("thrust");
  const end = phases.indexOf("coast");
  assert.ok(start > 0 && start < 4);
  assert.ok(Math.abs((end - start) * STEP - THRUST_TIME) < 2 * STEP);
  const apexF = zs.indexOf(Math.max(...zs));
  assert.ok(Math.abs((apexF - start) * STEP - 4.05) < 0.1);      // measured 4.05
  const land = phases.indexOf("ground", start);
  assert.ok(Math.abs((land - start) * STEP - 6.0) < 0.1);        // measured 6.0
  // still held on the ground: no new jump without a new press
  assert.ok(phases.slice(land).every((p) => p === "ground"));
});

test("releasing A ends the thrust; a disabled jetpack never starts", () => {
  const short = fly((f) => f === 0 || (f >= 2 && f < 20), 60);
  assert.equal(short.phases[25], "coast");
  const off = fly((f) => f === 0 || f >= 2, 60, false);
  assert.ok(!off.phases.includes("thrust"));
});

test("player.SetJetPackEnable: nil disables, anything else enables; with or without the handle", () => {
  const p = new Player();
  const b = p.bindings();
  assert.deepEqual(b["player.GetJetPackEnable"]([]), [1]);
  b["player.SetJetPackEnable"]([undefined]);
  assert.deepEqual(b["player.GetJetPackEnable"]([]), [undefined]);
  b["player.SetJetPackEnable"]([{ kind: "userdata", ptr: 1, tag: 0 }, 1]);
  assert.equal(p.jetPackEnable, true);
  b["player.SetJetPackEnable"]([{ kind: "userdata", ptr: 1, tag: 0 }, undefined]);
  assert.equal(p.jetPackEnable, false);
  p.reset();
  assert.equal(p.jetPackEnable, true);
});
