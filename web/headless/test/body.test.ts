import { test } from "node:test";
import assert from "node:assert/strict";
import { Body, STEP, THRUST_TIME, CLIMB_SPEED, JET_SPEED, AIR_SPEED, RUN_SPEED } from "../src/body.ts";
import { Player } from "../src/systems/player.ts";
import { Health } from "../src/health.ts";
import { GameRng } from "../src/pick.ts";
import { FARM_PLAYER_CHARACTER } from "./helpers.ts";

const crypto = () => new Health(FARM_PLAYER_CHARACTER, new GameRng(1));

/** frames of A: `held(f)` per 1/30 s step; returns the body after `n` steps */
function fly(held: (f: number) => boolean, n: number, enable = true, wish: (f: number) => [number, number] = () => [0, 0]) {
  const b = new Body(0, 0, 0, crypto());
  const zs: number[] = [], phases: string[] = [], vs: number[] = [], hs: number[] = [];
  for (let f = 0; f < n; f++) {
    // each new press of A is what the alien input object turns into a TAKEOFF request
    const press = held(f) && !(f > 0 && held(f - 1));
    b.update(STEP, () => 0, held(f), enable, wish(f), press);
    zs.push(b.z); phases.push(b.phase); vs.push(b.vz); hs.push(Math.hypot(b.vx, b.vy));
  }
  return { b, zs, phases, vs, hs };
}

test("A held with no request (the press taken by LT's ability selector or a menu) never jumps", () => {
  const b = new Body(0, 0, 0, crypto());
  for (let f = 0; f < 60; f++) b.update(STEP, () => 0, f >= 5, true, [0, 0], false);
  assert.equal(b.phase, "ground");
  assert.equal(b.z, 0);
});

test("one request in a long frame (several steps) is one jump, not a jump and a thrust", () => {
  const b = new Body(0, 0, 0, crypto());
  b.update(STEP * 4, () => 0, true, true, [0, 0], true);
  assert.equal(b.phase, "air");
});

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

test("A again while coasting thrusts again, from the speed it has, without overshoot", () => {
  // press 2..20, coast 20..35, press 35..
  const { phases, vs } = fly((f) => f === 0 || (f >= 2 && f < 20) || f >= 35, 200);
  assert.equal(phases[30], "coast");
  assert.equal(phases[40], "thrust");
  assert.ok(vs[34] > 0 && vs[34] < CLIMB_SPEED);
  assert.ok(Math.max(...vs.slice(36, 90)) <= CLIMB_SPEED + 1e-9);
  assert.ok(Math.abs(vs[60] - CLIMB_SPEED) < 1e-9);
});

test("one thrust supply per flight: separate presses add up to 3.2 s; it refills on landing", () => {
  const held = (f: number) => f === 0 || (f >= 2 && f < 30) || (f >= 40 && f < 70) || (f >= 80 && f < 400);
  const { phases } = fly(held, 400);
  const thrust = phases.filter((p) => p === "thrust").length;
  assert.ok(Math.abs(thrust * STEP - THRUST_TIME) < 3 * STEP);
  const land = phases.indexOf("ground", 80);
  assert.ok(land > 0);
});

test("sideways: run 6 on the ground, up to 10.45 thrusting, 3.0 falling", () => {
  const { hs, phases } = fly((f) => f >= 30 && (f === 30 || f >= 32), 400, true, () => [1, 0]);
  assert.ok(Math.abs(hs[10] - RUN_SPEED) < 1e-9);
  const lastThrust = phases.lastIndexOf("thrust");
  assert.ok(Math.abs(hs[lastThrust] - JET_SPEED) < 0.01);
  const land = phases.indexOf("ground", lastThrust);
  assert.ok(Math.abs(hs[land - 1] - AIR_SPEED) < 0.01);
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

test("health: a landing at 10 or faster costs 20; regeneration 7 s later at half the bar a second", async () => {
  const MAX_HEALTH = 60, FALL_DAMAGE = 20;   // the farm record's +0x70 and +0x2A8
  const { b, phases } = fly((f) => f === 0 || f >= 2, 480);
  const land = phases.indexOf("ground", 10);
  assert.ok(land > 0 && land + 7 / STEP + 20 < 480);
  // the landing took 20; 7 s later it refilled at 1 a frame
  assert.equal(b.health!.value, MAX_HEALTH);
  const h = crypto();
  h.land(-9.99, 0);
  assert.equal(h.value, MAX_HEALTH);          // a jump's landing (about 6 per second) is free
  h.land(-10, 1);
  assert.equal(h.value, MAX_HEALTH - FALL_DAMAGE);
  for (let t = 1 + STEP; t <= 9; t += STEP) h.update(STEP, t);   // 7 s wait, then 1 s of regeneration
  assert.equal(h.value, MAX_HEALTH);
  const g = crypto();
  g.land(-10.5, 0);
  let t = 0; for (; t < 7; t += STEP) g.update(STEP, t);
  assert.equal(g.value, MAX_HEALTH - FALL_DAMAGE);
  g.update(STEP, 7.02);
  assert.ok(Math.abs(g.value - (MAX_HEALTH - FALL_DAMAGE + 1)) < 1e-9);  // 60 x 1/30 x 0.5 = 1 a frame
  g.add(-1000);
  assert.equal(g.value, 0);
  assert.equal(g.frac, 0);
});

test("a jetpack landing (10.5) takes 20 in the body", () => {
  const { b, phases } = fly((f) => f === 0 || f >= 2, 200);
  const land = phases.indexOf("ground", 10);
  assert.ok(land > 0 && land < 200);
  assert.equal(b.health!.value, 40);
});

test("SetHealth takes a fraction: clamped to [0, 1]; lowering is damage, raising is not", async () => {
  const h = crypto();
  h.update(STEP, 10);
  h.setFraction(31);                      // clamped to 1: no change
  assert.equal(h.value, 60);
  assert.equal(h.lastDamage, -Infinity);
  h.setFraction(0.5);                     // 30: a loss, so damage at the current time
  assert.equal(h.value, 30);
  assert.equal(h.lastDamage, 10);
  h.setFraction(0.9);                     // 54: a gain, the damage time stays
  assert.equal(h.value, 54);
  assert.equal(h.lastDamage, 10);
  h.setFraction(NaN);                     // NaN counts as 0
  assert.equal(h.value, 0);
});
