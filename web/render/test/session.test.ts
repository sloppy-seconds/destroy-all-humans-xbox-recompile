import test from "node:test";
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { resolve } from "node:path";
import * as THREE from "three";
import { SessionClock, type SessionTimeline } from "../src/session.ts";
import { PairAnim, figureBones } from "../src/skinanim.ts";
import { openGroup } from "../../assets/src/node.ts";
import { Pointers } from "../../assets/src/reloc.ts";
import { T } from "../../assets/src/types.ts";
import { hierarchy } from "../../assets/src/objects.ts";
import { clips } from "../../assets/src/anim.ts";

const tl: SessionTimeline = {
  fps: 30, seconds: 10, events: [
    { t: 1, flip: 30, caller: "A", pair: ["AA", "BB"] },
    { t: 2, flip: 60, caller: "B", pair: ["CC", "DD"] },
    { t: 5, flip: 150, caller: "C", pair: ["EE", "FF"] },
  ],
};

test("SessionClock.at answers the last event at or before t", () => {
  const c = new SessionClock(tl);
  assert.equal(c.at(0.5), null, "before the first event");
  assert.equal(c.at(1), tl.events[0], "exactly on one");
  assert.equal(c.at(4.9), tl.events[1], "between two");
  assert.equal(c.at(99), tl.events[2], "past the last");
});

// the farm disc, when it is here: the pairs the live session proved, on the real
// skeleton, through the real PairAnim
const DISC = resolve(import.meta.dirname, "../../../game_files/blocks/sites/farm");
const skip = existsSync(DISC) ? false : "no game_files/blocks/sites/farm";

test("the real pairs pose the real skeleton; the root bone is never animated", { skip }, () => {
  const g = openGroup(DISC);
  const p = new Pointers(g);
  const skin = g.ofType(T.skin).find((s) => s.name === 0xadae0249);
  assert.ok(skin, "farm skin ADAE0249");
  const nodes = hierarchy(g, p, skin);
  const names = new Set(nodes.map((n) => n.name));
  const roots = nodes.filter((n) => !n.parent || !names.has(n.parent));
  assert.equal(roots.length, 1, "one root");
  const rootName = roots[0].name;

  const holder = new THREE.Group();
  for (const n of nodes) {
    const b = new THREE.Bone();
    b.name = "n" + n.name.toString(16);
    // same construction skinned() uses: n.local is row-major for Matrix4.set
    new THREE.Matrix4().set(...(n.local as unknown as [
      number, number, number, number, number, number, number, number,
      number, number, number, number, number, number, number, number]))
      .decompose(b.position, b.quaternion, b.scale);
    holder.add(b);
  }
  const byName = new Map(clips(g, p, skin).map((c) => [c.name, c]));
  const anim = new PairAnim(figureBones(holder), byName);

  // the pairs the 2026-12-15 live session proved (docs/recording-a-session.md)
  const pairs: [number, number][] = [
    [0xf4d96406, 0x689806d6], // idle
    [0xd04c2ffa, 0x4c0d4d2a], // jump
    [0xc5351961, 0xda80672e], // zap gun fire
    [0x5aa229d5, 0xc6e34b05], // PK hold
    [0x26c57b6a, 0xba8419ba], // mind read
  ];
  const rootBone = figureBones(holder).get(rootName)!;
  const rootRest = rootBone.position.clone();
  for (const pair of pairs) {
    assert.ok(anim.play(pair), `pair ${pair.map((x) => x.toString(16)).join("+")} in the skin's table`);
    let moved = 0;
    const before = new Map<number, { p: THREE.Vector3; q: THREE.Quaternion }>();
    for (const [node, b] of figureBones(holder)) before.set(node, { p: b.position.clone(), q: b.quaternion.clone() });
    anim.update(0.3);
    for (const [node, b] of figureBones(holder)) {
      const o = before.get(node)!;
      if (!b.position.equals(o.p) || !b.quaternion.equals(o.q)) moved++;
    }
    assert.ok(moved > 5, `pair ${pair[0].toString(16)} moved ${moved} bones`);
    assert.ok(rootBone.position.equals(rootRest), "root untouched by clips: root motion is code, not clip");
  }
});
