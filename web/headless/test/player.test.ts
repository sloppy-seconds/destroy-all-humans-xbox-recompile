import { test } from "node:test";
import assert from "node:assert/strict";
import { Player, MoveState } from "../src/systems/player.ts";

// The alien HUD mode takes its focus from the ability the weapon controller holds up
// (0x063000), and `cfgInput.jump` and `cfgInput.fireAbilityCortex` are the same button,
// so which ability is up is what decides whether A jumps or fires.

test("Slot1FirePress raises the selector, Slot1FireRelease puts it down", () => {
  const p = new Player();
  assert.equal(p.raisedAbility, undefined);
  p.weaponEvent("Slot1FirePress", undefined);
  assert.equal(p.raisedAbility, "abilityselector");
  p.weaponEvent("Slot1FireRelease", undefined);
  assert.equal(p.raisedAbility, undefined);
});

test("firePressAbility focuses the ability it names", () => {
  const p = new Player();
  p.weaponEvent("Slot1FirePress", undefined);
  // cfgInput.cortexIndex is 0, and the game's trace shows A under LT focusing `cortex`
  p.weaponEvent("firePressAbility", 0);
  assert.equal(p.raisedAbility, "cortex");
  p.weaponEvent("firePressAbility", 1);
  assert.equal(p.raisedAbility, "brainextractor");
  p.weaponEvent("firePressAbility", 2);
  assert.equal(p.raisedAbility, "hypno");
  p.weaponEvent("firePressAbility", 3);
  assert.equal(p.raisedAbility, "mattermove");
  // an index the scripts never send leaves it where it was
  p.weaponEvent("firePressAbility", 9);
  assert.equal(p.raisedAbility, "mattermove");
});

test("an unrelated weapon event does not touch the focus", () => {
  const p = new Player();
  p.weaponEvent("Slot1FirePress", undefined);
  p.weaponEvent("Activate", undefined);
  assert.equal(p.raisedAbility, "abilityselector");
  p.weaponEvent("MoveX", 0);
  assert.equal(p.raisedAbility, "abilityselector");
});

test("reset clears it with everything else", () => {
  const p = new Player();
  p.weaponEvent("Slot1FirePress", undefined);
  p.reset();
  assert.equal(p.raisedAbility, undefined);
  assert.equal(p.jumpRequests, 0);
  assert.equal(p.moveState, MoveState.UNKNOWN);
});
