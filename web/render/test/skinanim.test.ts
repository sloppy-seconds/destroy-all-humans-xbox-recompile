import test from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { PairAnim, figureBones, CHANNELS } from "../src/skinanim.ts";
import type { Clip } from "../../assets/src/anim.ts";

/** A bone named the way `skinned()` names them: `n` plus the node number in hex. */
const bone = (node: number) => {
  const b = new THREE.Bone();
  b.name = `n${node.toString(16)}`;
  return b;
};

const root = (...nodes: number[]) => {
  const g = new THREE.Group();
  const bones = new Map<number, THREE.Bone>();
  for (const n of nodes) {
    const b = bone(n);
    g.add(b);
    bones.set(n, b);
  }
  return { g, bones };
};

/** A clip that slides one bone from `from` to `to` over `dur` seconds. */
const slide = (name: number, node: number, dur: number, from: number[], to: number[]): Clip => ({
  name,
  duration: dur,
  loops: false,
  tracks: [{
    node,
    pos: [
      { frame: 0, p: from, tin: [0, 0, 0], tout: [0, 0, 0] },
      { frame: dur * 60, p: to, tin: [0, 0, 0], tout: [0, 0, 0] },
    ],
    rot: [],
  }],
});

test("figureBones takes the disc's bones by node number and ignores the rest", () => {
  const { g } = root(0x1a, 0x2b);
  g.add(new THREE.Mesh());                       // not a bone
  const odd = new THREE.Bone();
  odd.name = "root";                             // a bone, but not a numbered one
  g.add(odd);
  const found = figureBones(g);
  assert.equal(found.size, 2);
  assert.ok(found.has(0x1a) && found.has(0x2b));
});

test("play reports whether the skin's table had either member", () => {
  const { bones } = root(1, 2);
  const anim = new PairAnim(bones, new Map([[0xaa, slide(0xaa, 1, 0.5, [0, 0, 0], [1, 0, 0])]]));
  assert.equal(anim.play([0xdead, 0xbeef]), false, "neither in the table");
  assert.equal(anim.play([0xaa, 0xbeef]), true, "one of two is enough to move");
});

test("the two channels drive their own bones, independently", () => {
  const { bones } = root(1, 2);
  const anim = new PairAnim(bones, new Map([
    [0xc0, slide(0xc0, 1, 1.0, [0, 0, 0], [10, 0, 0])],
    [0xc1, slide(0xc1, 2, 1.0, [0, 0, 0], [0, 20, 0])],
  ]), { lagKeys: 0 });
  assert.ok(anim.play([0xc0, 0xc1]));
  anim.update(0.5);
  assert.ok(Math.abs(bones.get(1)!.position.x - 5) < 1e-4, "ch0 at half way");
  assert.ok(Math.abs(bones.get(2)!.position.y - 10) < 1e-4, "ch1 at half way");
  // A pair on one channel must not disturb the other's bone.
  anim.play([0xc0, 0xc1]);
  anim.update(0.25);
  assert.ok(bones.get(1)!.position.x < 5, "replayed from the top");
});

test("a finished channel stops writing and holds its last pose", () => {
  const { bones } = root(1);
  const anim = new PairAnim(bones, new Map([[0xc0, slide(0xc0, 1, 0.5, [0, 0, 0], [10, 0, 0])]]));
  anim.play([0xc0, 0xc0]);
  anim.update(0.4);
  const held = bones.get(1)!.position.x;
  assert.ok(held > 7 && held < 10, `mid-clip, got ${held}`);
  anim.update(0.5);                              // past the end
  assert.equal(bones.get(1)!.position.x, held, "nothing written after the clip ends");
  assert.equal(anim.last[0], 0xc0);
});

test("a loop channel wraps at its end instead of stopping", () => {
  const { bones } = root(1);
  const anim = new PairAnim(bones, new Map([[0xc0, slide(0xc0, 1, 0.5, [0, 0, 0], [10, 0, 0])]]));
  anim.play([0xc0, 0xc0], 0, true);
  anim.update(0.75);                              // past the end, wrapped to 0.25
  const x = bones.get(1)!.position.x;
  assert.ok(x > 3 && x < 7, `wrapped to a quarter of the slide, got ${x}`);
  assert.ok(anim.busy, "a looping channel keeps the pair alive");
});

test("play restarts the channel time, as the game's clip_start does on re-assertion", () => {
  const clip = slide(0xc0, 1, 1.0, [0, 0, 0], [10, 0, 0]);
  const { bones } = root(1);
  const anim = new PairAnim(bones, new Map([[0xc0, clip]]));
  anim.play([0xc0, 0xc0]);
  anim.update(0.5);                                   // halfway: x = 5
  const mid = bones.get(1)!.position.x;
  anim.play([0xc0, 0xc0]);                            // re-assert: restart
  anim.update(0.5);                                   // halfway again
  assert.ok(Math.abs(bones.get(1)!.position.x - mid) < 1e-4,
    `same pose after restart, got ${bones.get(1)!.position.x} vs ${mid}`);
});

test("every channel is independent of the others' clip lengths", () => {
  const { bones } = root(1, 2);
  const anim = new PairAnim(bones, new Map([
    [0xa, slide(0xa, 1, 0.1, [0, 0, 0], [1, 0, 0])],
    [0xb, slide(0xb, 2, 2.0, [0, 0, 0], [0, 1, 0])],
  ]));
  anim.play([0xa, 0xb]);
  anim.update(0.5);
  assert.equal(anim.last.length, CHANNELS);
  assert.ok(bones.get(2)!.position.y > 0, "the long clip is still running");
});

test("startPose: a one-key track writes at its start only, so a later channel's hold does not pin a moving bone", () => {
  const { bones } = root(7);
  const one = (pos: number[]) => [{ frame: 198, p: pos, tin: [0, 0, 0], tout: [0, 0, 0] }];
  const hold: Clip = { name: 0xb, duration: 3.3, loops: false, tracks: [{ node: 7, pos: one([5, 0, 0]), rot: [] }] };
  const fold = slide(0xa, 7, 1, [0, 0, 0], [1, 0, 0]);
  const anim = new PairAnim(bones, new Map([[0xa, fold], [0xb, hold]]), { lagKeys: 0, channels: 4, startPose: true });
  anim.assert(3, 0xb, 0, true);              // the band clip: poses the bone once
  assert.equal(bones.get(7)!.position.x, 5);
  anim.assert(0, 0xa, 0, true);              // the fold, on a lower channel, later
  anim.update(0.5);
  assert.ok(Math.abs(bones.get(7)!.position.x - samplePosAt(fold, 0.5)) < 1e-6, String(bones.get(7)!.position.x));
  // without startPose the one-key hold wins every frame (the old behaviour)
  const { bones: b2 } = root(7);
  const old = new PairAnim(b2, new Map([[0xa, fold], [0xb, hold]]), { lagKeys: 0, channels: 4 });
  old.assert(3, 0xb, 0, true); old.assert(0, 0xa, 0, true); old.update(0.5);
  assert.equal(b2.get(7)!.position.x, 5);
});

import { samplePos } from "../../assets/src/anim.ts";
const samplePosAt = (c: Clip, t: number) => samplePos(c.tracks[0].pos, t * 60)[0];
