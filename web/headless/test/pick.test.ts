import { test } from "node:test";
import assert from "node:assert/strict";
import { GameRng, pickUnplayed, cuePick, MODE_IN_ORDER, MODE_NO_REPEAT } from "../src/pick.ts";

test("the generator: the game's step (x * 0x922BED + 0x25, halves swapped), modulo the count", () => {
  const r = new GameRng(1);
  r.below(0);
  assert.equal(r.state, 0x2c120092);       // 1 * 0x922BED + 0x25 = 0x00922C12, swapped
  const r2 = new GameRng(1);
  assert.equal(r2.below(7), 0x2c120092 % 7);
  assert.equal(new GameRng(5).below(0), 0);
});

test("no repeats: every entry once per round, and a new round never starts with the last", () => {
  const rng = new GameRng(99), st = { played: 0, last: 0 };
  const got = Array.from({ length: 30 }, () => pickUnplayed(st, 5, rng));
  assert.deepEqual(got.slice(0, 5).sort(), [0, 1, 2, 3, 4]);
  for (let k = 1; k < got.length; k++) assert.notEqual(got[k], got[k - 1]);
});

test("a cue's modes: in order wraps; one sound is always the first", () => {
  const rng = new GameRng(3), st = { played: 0, last: 0 };
  assert.deepEqual([0, 1, 2, 3].map(() => cuePick(st, 3, MODE_IN_ORDER, rng)), [0, 1, 2, 0]);
  assert.equal(cuePick({ played: 0, last: 0 }, 1, MODE_NO_REPEAT, rng), 0);
  assert.equal(cuePick({ played: 0, last: 0 }, 4, 3, rng), 0);
});
