import { test } from "node:test";
import assert from "node:assert/strict";
import { AlienWeapon, WeaponState } from "../src/weapon.ts";
import { FARM_ZAP } from "./helpers.ts";

const DT = 1 / 30;

/** hold the trigger for `hold` frames from full, then release; frames until power changes stop */
function burst(hold: number) {
  const w = new AlienWeapon(FARM_ZAP);
  w.state = WeaponState.Ready;
  const powers: number[] = [];
  assert.ok(w.startFiring(DT));
  powers.push(w.power);
  for (let f = 0; f < hold; f++) { w.update(DT, true); w.recharge(DT); powers.push(w.power); }
  w.stopFiring();
  for (let f = 0; f < 120; f++) { w.update(DT, false); w.recharge(DT); powers.push(w.power); }
  return { w, powers };
}

test("starting costs five frames of drain: 1 -> 0.9583", () => {
  const { powers } = burst(0);
  assert.ok(Math.abs(powers[0] - 0.958333) < 1e-6);
});

test("a held burst drains to 0 in 115 more frames (measured 116 writes incl. the start), then stops", () => {
  const { powers } = burst(600);
  const zero = powers.indexOf(0);
  assert.ok(zero >= 114 && zero <= 116, `zero at ${zero}`);
  assert.equal(powers[300], 0);
});

test("after release it recharges in steps of 0.02, reaching 0.9999996 at 50 and 1 at 51 frames (as in the game), then is ready", () => {
  const { w, powers } = burst(600);
  const after = powers.slice(601);
  assert.ok(Math.abs(after[0] - 0.02) < 1e-6);
  assert.ok(Math.abs(after[49] - 0.9999996) < 1e-7);
  assert.equal(after.indexOf(1), 50);
  assert.equal(w.state, WeaponState.Ready);
});

test("a burst cannot start until the meter is full", () => {
  const w = new AlienWeapon(FARM_ZAP);
  w.state = WeaponState.Ready;
  w.startFiring(DT);
  w.update(DT, true); w.stopFiring();
  w.recharge(DT);
  assert.equal(w.startFiring(DT), false);
});

test("a damage tick every 0.3 s of firing", () => {
  const w = new AlienWeapon(FARM_ZAP);
  w.state = WeaponState.Ready;
  w.startFiring(DT);
  for (let f = 0; f < 30; f++) w.update(DT, true);
  assert.equal(w.ticks, 3);
});
