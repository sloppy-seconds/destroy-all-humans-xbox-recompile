// The targeting port's behaviour on a made-up config and a simple camera. Its exactness
// against the game is checked by tools/lockon-replay.ts on a trace of the game.
import { test } from "node:test";
import assert from "node:assert/strict";
import { GameRng } from "../src/pick.ts";
import { fastAcos, fastCos, fastSin, vec2Angle, f } from "../src/fastmath.ts";
import {
  Targeting, ThoughtPicker, project, queryKeeps, sortEntries,
  type Frame, type TargetConfig, type TargetSet, type TObject, type Viewport, type Vec3, type Entry,
} from "../src/targeting.ts";

test("the table trig stays near the true values", () => {
  for (let a = -7; a <= 7; a += 0.013) {
    assert.ok(Math.abs(fastCos(a) - Math.cos(a)) < 2e-3, `cos ${a}`);
    assert.ok(Math.abs(fastSin(a) - Math.sin(a)) < 2e-3, `sin ${a}`);
  }
  for (let x = -1; x <= 1; x += 0.007) assert.ok(Math.abs(fastAcos(x) - Math.acos(x)) < 5e-3, `acos ${x}`);   // the game's own error: up to 0.0044
  for (let a = -3.1; a <= 3.1; a += 0.05) assert.ok(Math.abs(vec2Angle(Math.cos(a), Math.sin(a)) - a) < 5e-3, `angle ${a}`);
  assert.equal(fastCos(0.3), f(fastCos(0.3)), "single precision");
});

// a made-up config: a band of +-30 degrees, a range of 10
const D = Math.PI / 180;
const setA: TargetSet = { enabled: false, pitchLo: f(-20 * D), pitchHi: f(40 * D), yawLo: f(-30 * D), yawHi: f(30 * D), range: 10, eyeBack: 1 };
const cfg: TargetConfig = {
  enabled: true, lockAsks1: true, lockAsks2: false, mode3: true, mode4: false, preferCurrent: false,
  flickOn: false, flickAlways: false, flickWait: 0.1, flickPush: 0.5, flickRearm: 0.1,
  setA, setB: { ...setA, enabled: false }, keepExtra: 0, wFacingAngle: f(0.5), wFacingDist: f(0.5),
  clearFlagIf: 0, grace: 0.5, pitchOffset: 0,
};

// a camera 4 behind the origin and 2 up, looking along +x: view x left (+y), y up (+z), z ahead (+x)
const vp: Viewport = { m: [0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -2, 4, 1], sx: 0.6, sy: 0.45, near: 0.1, w: 640, h: 480 };
const ob = (id: number, pos: Vec3): TObject => ({ id, pos, radius: 1, refRadius: 1, flags: 0, accept: true, kindOk: true });

function frame(objs: TObject[], now: number, locking = false, over: Partial<Frame> = {}): Frame {
  const byId = new Map(objs.map((o) => [o.id, o] as const));
  return {
    now: f(now), canTarget: true, mayLock: true, samePose: false, moveState: 0, char: [0, 0, 0], facing: [0, 0],
    owner: { locking, config: cfg }, camera: { flags: 0, back: [-1, 0, 0], pos: [-4, 0, 2] }, viewport: vp,
    found: objs, resolve: (id) => byId.get(id), lineOfSight: () => true, ...over,
  };
}

test("a point ahead lands mid-screen, one to the left lands left", () => {
  assert.deepEqual(project(vp, [6, 0, 2]), [320, 240]);
  const left = project(vp, [6, 2, 2])!;
  assert.ok(left[0] < 320 && left[1] === 240);
  assert.equal(project(vp, [-6, 0, 2]), null, "behind the camera");
});

test("the query keeps what is within range, less its radius", () => {
  assert.equal(queryKeeps(ob(1, [10.5, 0, 0.5]), true, [0, 0, 0.5], 10), true);
  assert.equal(queryKeeps(ob(1, [11.5, 0, 0.5]), true, [0, 0, 0.5], 10), false);
  assert.equal(queryKeeps(ob(1, [1, 0, 0.5]), false, [0, 0, 0.5], 10), false);
});

test("the sort: highest first, the first of equals first", () => {
  const e = (score: number, id: number): Entry => ({ score, a: 0, b: 0, obj: ob(id, [0, 0, 0]) });
  const l = [e(0.2, 1), e(0.5, 2), e(0.5, 3), e(0.9, 4), e(NaN, 5)];
  sortEntries(l);
  assert.deepEqual(l.map((x) => x.obj.id), [4, 2, 3, 1, 5]);
});

test("the best on screen is selected; behind, too far or off to the side is not a candidate", () => {
  const t = new Targeting();
  const near = ob(1, [5, 0, 0]), far = ob(2, [8, 0.5, 0]), behind = ob(3, [-5, 0, 0]), side = ob(4, [2, 6, 0]), gone = ob(5, [30, 0, 0]);
  t.update(frame([far, near, behind, side, gone], 1));
  assert.deepEqual(t.lists[0].map((e) => e.obj.id), [1, 2]);
  assert.equal(t.sel.id, 1);
  assert.equal(t.cur.id, 1);
  assert.equal(t.mode, 0);
});

test("the owner locking locks (mode 3); the lock holds against a better one, then lets go after the grace", () => {
  const t = new Targeting();
  const a = ob(1, [6, 0.6, 0]), b = ob(2, [4, 0, 0]);
  t.update(frame([a], 1, true));
  assert.equal(t.sel.id, 1);
  assert.equal(t.mode, 3);
  t.update(frame([a, b], 1.1, true));
  assert.equal(t.sel.id, 1, "kept");
  // a walks out of reach: kept for the grace, then dropped and b selected
  const away = ob(1, [40, 0, 0]);
  t.update(frame([b, away], 2, true));
  assert.equal(t.sel.id, 1);
  assert.equal(t.lostTime, f(2));
  t.update(frame([b, away], 2.4, true));
  assert.equal(t.sel.id, 1);
  t.update(frame([b, away], 2.6, true));
  assert.equal(t.sel.id, 2, "dropped after the grace, the best selected and locked again");
  assert.equal(t.mode, 3);
});

test("with no candidates the selection clears (id -1) and the lock goes", () => {
  const t = new Targeting();
  t.update(frame([ob(1, [5, 0, 0])], 1, true));
  assert.equal(t.mode, 3);
  t.update(frame([], 1.1, false, { resolve: () => undefined }));
  assert.equal(t.mode, 0);
  assert.equal(t.sel.id, -1);
  assert.equal(t.cur.id, -1);
});

test("in the facing movement states the facing list's best is selected", () => {
  const t = new Targeting();
  const ahead = ob(1, [6, 0.4, 0]), turned = ob(2, [3, 2.2, 0]);
  t.update(frame([ahead, turned], 1, false, { facing: [f(35 * D), 0], moveState: 0x1e }));
  assert.equal(t.lists[1][0].obj.id, 2);
  assert.equal(t.sel.id, 2);
  assert.equal(t.cur.id, t.lists[0][0].obj.id, "the current target is the screen list's best");
});

test("thoughts: each played once before any repeats, and never the same twice running", () => {
  const p = new ThoughtPicker(new Map([[7, ["w", "x", "y", "z"]]]), new GameRng(12345));
  const seen = Array.from({ length: 40 }, () => p.pick(7)!);
  assert.deepEqual(seen.slice(0, 4).sort(), ["w", "x", "y", "z"]);   // later rounds: the other 3
  for (let k = 1; k < seen.length; k++) assert.notEqual(seen[k], seen[k - 1]);
  assert.equal(p.pick(8), undefined);
});
