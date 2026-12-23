import test from "node:test";
import assert from "node:assert/strict";
import * as THREE from "three";
import { thrustBand, ThrustBand, THRUST_BAND_CLIPS, attachFollow, mat3ToQuat } from "../../headless/src/jetpack.ts";

test("thrustBand: 0x0004F5C0's edges and NaN", () => {
  assert.deepEqual([0, 0.2499, 0.25, 0.5, 0.5001, 0.75, 0.7501, 1].map(thrustBand), [0, 0, 1, 1, 2, 2, 3, 3]);
  assert.equal(thrustBand(NaN), 0);
});

test("ThrustBand starts a clip on change, and every call in band 3", () => {
  const t = new ThrustBand();
  assert.equal(t.update(0.1), null, "band 0 is where the constructor leaves it");
  assert.equal(t.update(0.4), THRUST_BAND_CLIPS[1]);
  assert.equal(t.update(0.45), null);
  assert.equal(t.update(0.9), THRUST_BAND_CLIPS[3]);
  assert.equal(t.update(0.95), THRUST_BAND_CLIPS[3], "band 3 restarts");
});

// a game matrix (rows, translation in row 4, p * M) from three.js parts
const gameMatrix = (pos: THREE.Vector3, q: THREE.Quaternion, s: number) =>
  new THREE.Matrix4().compose(pos, q, new THREE.Vector3(s, s, s)).toArray(); // column-major of R = rows of the game's R^T

test("mat3ToQuat recovers a rotation (sign-free)", () => {
  for (const e of [[0, 0, 0], [0.3, -1.2, 2.5], [Math.PI, 0, 0], [0, Math.PI, 0.1]]) {
    const q = new THREE.Quaternion().setFromEuler(new THREE.Euler(...(e as [number, number, number])));
    const got = new THREE.Quaternion(...mat3ToQuat(gameMatrix(new THREE.Vector3(), q, 1)));
    assert.ok(Math.abs(Math.abs(got.dot(q)) - 1) < 1e-5, `${e}`);
  }
});

test("attachFollow: the node in the world, its scale and rotation", () => {
  const qn = new THREE.Quaternion().setFromEuler(new THREE.Euler(0.4, 0.1, -0.7));
  const qr = new THREE.Quaternion().setFromEuler(new THREE.Euler(0, 0, 1.1));
  const node = gameMatrix(new THREE.Vector3(0.1, 0.2, 0.85), qn, 1);
  const root = gameMatrix(new THREE.Vector3(10, -4, 2), qr, 2);
  const t = attachFollow(node, root);
  // three.js: world = root * node (column vectors) - the same as p * node * root in rows
  const world = new THREE.Matrix4().compose(new THREE.Vector3(10, -4, 2), qr, new THREE.Vector3(2, 2, 2))
    .multiply(new THREE.Matrix4().compose(new THREE.Vector3(0.1, 0.2, 0.85), qn, new THREE.Vector3(1, 1, 1)));
  const p = new THREE.Vector3(), q = new THREE.Quaternion(), s = new THREE.Vector3();
  world.decompose(p, q, s);
  assert.ok(p.distanceTo(new THREE.Vector3(...t.position)) < 1e-4);
  assert.ok(Math.abs(t.scale - 2) < 1e-5);
  // mat3_to_quat does not divide a scale out, so the rotation is checked with the
  // root at scale 1 (Crypto's is)
  const unit = attachFollow(node, gameMatrix(new THREE.Vector3(10, -4, 2), qr, 1));
  const want = qr.clone().multiply(qn);
  assert.ok(Math.abs(Math.abs(new THREE.Quaternion(...unit.quat).dot(want)) - 1) < 1e-4);
  // the root itself: no composition
  assert.deepEqual(attachFollow(root, root).position, [root[12], root[13], root[14]]);
});
