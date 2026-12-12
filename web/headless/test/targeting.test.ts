import { test } from "node:test";
import assert from "node:assert/strict";
import { GameRng } from "../src/pick.ts";
import { candidateOk, screenScore, Targeting, ThoughtPicker, FARM_PARAMS, type View, type Candidate, type Vec3 } from "../src/targeting.ts";

/** a view looking along +x from behind the player, level; a simple pinhole projection */
function view(player: Vec3 = [0, 0, 0], forward: Vec3 = [1, 0, 0]): View {
  const W = 640, H = 480, f = 400;
  const cam: Vec3 = [player[0] - 4 * forward[0], player[1] - 4 * forward[1], player[2] + 2];
  const yaw = Math.atan2(forward[1], forward[0]);
  return {
    player, forward, width: W, height: H,
    project: (p) => {
      const d = [p[0] - cam[0], p[1] - cam[1], p[2] - cam[2]];
      const ahead = d[0] * Math.cos(yaw) + d[1] * Math.sin(yaw);
      const side = -d[0] * Math.sin(yaw) + d[1] * Math.cos(yaw);
      if (ahead <= 0.1) return null;
      return [W / 2 - (f * side) / ahead, H / 2 - (f * d[2]) / ahead];
    },
  };
}
const cand = (key: string, pos: Vec3, radius = 2): Candidate => ({ key, pos, radius, typeName: 0x1234 });

test("in range, in front and on screen: targetable; behind, too far or off to the side: not", () => {
  const v = view();
  assert.equal(candidateOk(v, cand("ahead", [8, 0, 0]), FARM_PARAMS), true);
  assert.equal(candidateOk(v, cand("behind", [-6, 0, 0]), FARM_PARAMS), false);
  assert.equal(candidateOk(v, cand("far", [19, 0, 0]), FARM_PARAMS), false);       // 16 + 2 from the eye 2 back
  assert.equal(candidateOk(v, cand("side", [3, 8, 0]), FARM_PARAMS), false);       // 69 degrees off the view
});

test("the score favours the aim point and nearness", () => {
  const v = view();
  const near = screenScore(v, cand("a", [6, 0, 0]), FARM_PARAMS), far = screenScore(v, cand("b", [14, 0, 0]), FARM_PARAMS);
  const off = screenScore(v, cand("c", [6, 2.5, 0]), FARM_PARAMS);
  assert.ok(near > far, "nearer scores higher");
  assert.ok(near > off, "nearer the middle scores higher");
});

test("the lock keeps its target while LT is held and in range, then lets go after the grace time", () => {
  const t = new Targeting();
  const a = cand("a", [6, 0, 0]), b = cand("b", [5, 1, 0]);
  assert.equal(t.update(view(), [a], false, 0).target?.key, "a");
  assert.equal(t.update(view(), [a], true, 0.1).locked, true);
  // a better candidate appears: the lock stays on a
  assert.equal(t.update(view(), [a, b], true, 0.2).target?.key, "a");
  // a walks out of range: kept for the grace time, then dropped
  const gone = cand("a", [40, 0, 0]);
  assert.equal(t.update(view(), [gone, b], true, 1.0).target?.key, "a");
  assert.equal(t.update(view(), [gone, b], true, 1.0 + FARM_PARAMS.grace / 2).locked, true);
  const after = t.update(view(), [gone, b], true, 1.0 + FARM_PARAMS.grace * 2);
  assert.equal(after.target?.key, "b");
  // released: no lock, the best again
  assert.equal(t.update(view(), [a, b], false, 3).locked, false);
});

test("thoughts: each played once before any repeats, and never the same twice running", () => {
  const p = new ThoughtPicker(new Map([[7, ["w", "x", "y", "z"]]]), new GameRng(12345));
  const seen = Array.from({ length: 40 }, () => p.pick(7)!);
  assert.deepEqual(seen.slice(0, 4).sort(), ["w", "x", "y", "z"]);   // later rounds: the other 3
  for (let k = 1; k < seen.length; k++) assert.notEqual(seen[k], seen[k - 1]);
  assert.equal(p.pick(8), undefined);
});
