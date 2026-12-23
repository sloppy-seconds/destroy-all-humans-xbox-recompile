import { test } from "node:test";
import assert from "node:assert/strict";
import { pkSteer, pkCurve, signOf } from "../src/psychokinesis.ts";

test("the direct axis wins once it is past its tiny dead zone", () => {
  assert.deepEqual(pkSteer(0.5, 0.9, 0.25), [0.5, 0.25]);
  assert.deepEqual(pkSteer(-0.0002, 0.9, 0), [Math.fround(-0.0002), 0]);
});

test("otherwise the curved axis: 0 up to 0.2, then 10 ((|b| - 0.2) 1.25)^3 with b's sign", () => {
  assert.equal(pkCurve(0.2), 0);
  assert.equal(pkCurve(-0.1), 0);
  assert.equal(pkCurve(1), 10);                       // (0.8 x 1.25)^3 x 10
  assert.equal(pkCurve(-1), -10);
  assert.ok(Math.abs(pkCurve(0.6) - 10 * 0.5 ** 3) < 1e-6);
  assert.deepEqual(pkSteer(0, 1, 0.3), [10, Math.fround(0.3)]);
});

test("sign_of: -1 below zero, else 1, NaN included", () => {
  assert.equal(signOf(-3), -1);
  assert.equal(signOf(0), 1);
  assert.equal(signOf(NaN), 1);
});
