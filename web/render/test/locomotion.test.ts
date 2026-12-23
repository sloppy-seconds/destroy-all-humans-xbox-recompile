import test from "node:test";
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { resolve } from "node:path";
import * as THREE from "three";
import { PairAnim } from "../src/skinanim.ts";
import { openGroup } from "../../assets/src/node.ts";
import { Pointers } from "../../assets/src/reloc.ts";
import { T } from "../../assets/src/types.ts";
import { clips } from "../../assets/src/anim.ts";
import { Locomotion, readLocomotionType, speedBandSelect, BAND_NONE, type SpeedBandTable } from "../../headless/src/locomotion.ts";

// speed_band_select (0x000883A0) on a table shaped like the farm's, numbers made up
const table: SpeedBandTable = {
  margin: 0.5, count: 3,
  bands: [
    { clips: [1, 2], naturalSpeed: 1, lowerSpeed: 1 },
    { clips: [3, 4], naturalSpeed: 3, lowerSpeed: 2 },
    { clips: [5, 6], naturalSpeed: 6, lowerSpeed: 4 },
  ],
};

test("speedBandSelect: hysteresis above, none below band 0, NaN keeps", () => {
  assert.equal(speedBandSelect(table, 0, 0.5), -1, "below band 0");
  assert.equal(speedBandSelect(table, 0, 1.5), 0);
  assert.equal(speedBandSelect(table, 0, 2.3), 0, "inside the margin above band 1's lower");
  assert.equal(speedBandSelect(table, 0, 2.6), 1, "past it");
  assert.equal(speedBandSelect(table, 1, 2.0), 1, "at a band's own lower it rescans, and lands on it again");
  assert.equal(speedBandSelect(table, 1, 1.9), 0, "below it, it drops");
  assert.equal(speedBandSelect(table, 2, 99), 2, "the top band has no top");
  assert.equal(speedBandSelect(table, 1, NaN), 1);
});

const DISC = resolve(import.meta.dirname, "../../../game_files/blocks/sites/farm");
const skip = existsSync(DISC) ? false : "no game_files/blocks/sites/farm";

test("the farm character's band table names looping pairs in its own skin", { skip }, () => {
  const g = openGroup(DISC);
  const p = new Pointers(g);
  const rec = g.find(T.type, 0xadae0249);
  const skin = g.find(T.skin, 0xadae0249);
  assert.ok(rec && skin);
  const b = g.block(rec.block);
  const type = readLocomotionType(new DataView(b.buffer, b.byteOffset, b.byteLength), rec.offset);
  assert.equal(type.bands.count, 4);
  const byName = new Map(clips(g, p, skin).map((c) => [c.name, c]));
  let lastLower = -Infinity;
  for (const band of type.bands.bands) {
    const [a, c] = band.clips.map((n) => byName.get(n));
    assert.ok(a && c, `pair ${band.clips.map((n) => n.toString(16))} in the skin's table`);
    assert.equal(a.duration, c.duration, "a pair's halves have one duration");
    assert.ok(a.loops && c.loops, "locomotion clips wrap");
    assert.ok(band.lowerSpeed > lastLower, "bands ascend");
    lastLower = band.lowerSpeed;
  }
  // the four pairs the walking capture started from 0x57061 / 0x570C2
  assert.deepEqual(type.bands.bands.map((x) => x.clips[0]), [0x6d385600, 0x1ba0a70d, 0xe05c78d3, 0x95fc5302]);
});

test("Locomotion drives the real skeleton through the bands and back to standing", { skip }, () => {
  const g = openGroup(DISC);
  const p = new Pointers(g);
  const rec = g.find(T.type, 0xadae0249)!;
  const skin = g.find(T.skin, 0xadae0249)!;
  const b = g.block(rec.block);
  const loco = new Locomotion(readLocomotionType(new DataView(b.buffer, b.byteOffset, b.byteLength), rec.offset));
  const cs = clips(g, p, skin);
  const bones = new Map<number, THREE.Bone>();
  for (const c of cs) for (const t of c.tracks) if (!bones.has(t.node)) bones.set(t.node, new THREE.Bone());
  const anim = new PairAnim(bones, new Map(cs.map((c) => [c.name, c])));
  const dt = 1 / 30;
  const run = (speed: number, seconds: number) => {
    for (let i = 0; i < seconds / dt; i++) { loco.update(dt, speed); loco.drive(anim); anim.update(dt); }
  };
  const bands = loco.type.bands.bands;

  run(0, 1);
  assert.equal(loco.moving, false, "standing still is not locomotion");
  for (const [speed, want] of [[0.6, 0], [1.6, 1], [3.0, 2], [6.0, 3]] as const) {
    run(speed, 2);
    assert.equal(loco.moving, true);
    assert.equal(loco.state.band, want, `speed ${speed}`);
    assert.deepEqual(anim.last, [...bands[want].clips], "the band's pair is on channels 0 and 1");
    assert.ok(Math.abs(loco.speed - speed) < 1e-3, "the smoothed speed has settled");
    // channel 0 at speed / natural: over 0.5 s its phase advances by that rate
    const p0 = anim.phase(0);
    run(speed, 0.5);
    const clip = cs.find((c) => c.name === bands[want].clips[0])!;
    const advanced = ((anim.phase(0) - p0 + 1) % 1) * clip.duration;
    assert.ok(Math.abs(advanced - 0.5 * (speed / bands[want].naturalSpeed) % clip.duration) < 0.02,
      `rate ${speed / bands[want].naturalSpeed}`);
  }
  run(0, 1);
  assert.equal(loco.moving, false, "back to standing");
  assert.equal(loco.drive(anim), false);
  // entering again starts from the top: owner+0x1BC is reset on enter
  run(1.6, 0.1);
  assert.notEqual(loco.state.band, BAND_NONE);
});

test("the figure's toes point along the facing once FIGURE_YAW is applied", { skip }, async () => {
  const { skinned, TextureCache } = await import("../src/build.ts");
  const { Materials } = await import("../../assets/src/material.ts");
  const { figureBones } = await import("../src/skinanim.ts");
  const { StandInPlayer } = await import("../src/player.ts");
  const g = openGroup(DISC);
  const mats = new Materials(g);
  const fig = skinned(g, g.find(T.skin, 0xadae0249)!, mats, new TextureCache(g))!.obj;
  fig.rotation.set(0, 0, StandInPlayer.FIGURE_YAW);   // facing 0: the game's +x
  fig.updateMatrixWorld(true);
  const pos = (b: THREE.Bone) => new THREE.Vector3().setFromMatrixPosition(b.matrixWorld);
  // each foot ends ankle -> ball -> toe, ball and toe on the ground: of the four lowest
  // bones, the toes are the two whose parent is also among them
  const bones = [...figureBones(fig).values()].filter((b) => b.parent instanceof THREE.Bone);
  const low = bones.sort((a, b) => pos(a).z - pos(b).z).slice(0, 4);
  const toes = low.filter((b) => low.includes(b.parent as THREE.Bone));
  assert.equal(toes.length, 2);
  assert.ok(Math.abs(pos(toes[0]).x + pos(toes[1]).x) < 0.2, "the two toes are left and right of the facing");
  for (const toe of toes) {
    const ankle = toe.parent!.parent as THREE.Bone;
    const d = pos(toe).sub(pos(ankle));
    assert.ok(d.x > 0.1 && Math.abs(d.y) < 0.02, `toe ahead of its ankle along +x: ${d.toArray()}`);
  }
});
