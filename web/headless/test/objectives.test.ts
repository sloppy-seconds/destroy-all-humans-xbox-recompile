import { test } from "node:test";
import assert from "node:assert/strict";
import { builtinNative, builtinProcess, builtinStart, inRegion, newState, testPasses,
  T_PLAYER_BODY, T_TAG_IN_REGION, T_TIMER, type ObjectiveWorld, type RegionBox } from "../src/systems/objectives.ts";

// a 10 x 10 x 2 box centred on (100, 50, 0): world to box space scales by 1/5, 1/5, 1
const box: RegionBox = { matrix: [0.2, 0, 0, 0, 0, 0.2, 0, 0, 0, 0, 1, 0, -20, -10, 0, 1] };
const world = (pos: [number, number, number] | null, focus = 1): ObjectiveWorld => ({
  tag: (crc) => (crc ? [pos] : undefined),
  region: () => box,
  focus: () => focus,
});

test("inRegion: box space in [-1, 1] on all three axes", () => {
  assert.equal(inRegion(box, [100, 50, 0]), true);
  assert.equal(inRegion(box, [105, 55, 1]), true);
  assert.equal(inRegion(box, [105.5, 50, 0]), false);
  assert.equal(inRegion(box, [100, 50, 1.5]), false);
});

test("testPasses: the six comparisons, 0 never passes", () => {
  assert.deepEqual([1, 2, 3, 4, 5, 6, 0].map((op) => testPasses(op, 1, 1)), [true, false, false, true, false, true, false]);
  assert.deepEqual([3, 5].map((op) => testPasses(op, 0, 1)), [true, false]);
});

test("timer: SetDelay, then stops TRUE once the delay has passed", () => {
  const s = newState(), w = world(null);
  assert.equal(builtinNative(T_TIMER, s, 0xF5315BF6, [2], w), true);
  builtinStart(T_TIMER, s, 10);
  const changed: number[][] = [];
  assert.equal(builtinProcess(T_TIMER, s, 11, w, (a, b) => changed.push([a, b])), 1);
  assert.equal(builtinProcess(T_TIMER, s, 12, w, (a, b) => changed.push([a, b])), 2);
  assert.equal(changed.length, 0, "Changed only with SetNotify");
});

test("tag in region: IN, count > 0, Changed when the count moves", () => {
  const s = newState();
  let pos: [number, number, number] = [0, 0, 0];
  const w: ObjectiveWorld = { ...world(null), tag: () => [pos] };
  builtinNative(T_TAG_IN_REGION, s, 0x0094C97A, ["r"], w);           // SetRegion
  builtinNative(T_TAG_IN_REGION, s, 0xBDDC88F4, ["IN"], w);          // SetCheck
  builtinNative(T_TAG_IN_REGION, s, 0x776AB225, [">", 0], w);        // SetTest
  builtinNative(T_TAG_IN_REGION, s, 0x6CFE93CC, ["t"], w);           // SetTag
  const changed: number[][] = [];
  assert.equal(builtinProcess(T_TAG_IN_REGION, s, 0, w, (a, b) => changed.push([a, b])), 1);
  pos = [101, 49, 0];
  assert.equal(builtinProcess(T_TAG_IN_REGION, s, 1, w, (a, b) => changed.push([a, b])), 2);
  assert.deepEqual(changed, [[1, 1]]);
  builtinNative(T_TAG_IN_REGION, s, 0xBDDC88F4, ["OUT"], w);
  assert.equal(builtinProcess(T_TAG_IN_REGION, s, 2, w, () => {}), 1);
});

test("player body: InShip waits for the ship focus", () => {
  const s = newState();
  builtinNative(T_PLAYER_BODY, s, 0x7FE0AF42, [], world(null));
  assert.equal(builtinProcess(T_PLAYER_BODY, s, 0, world(null, 1), () => {}), 1);
  assert.equal(builtinProcess(T_PLAYER_BODY, s, 0, world(null, 0), () => {}), 2);
});

test("a thought compares as the engine pushes CRCs: none read never matches a name", async () => {
  const { crcText } = await import("../src/systems/missions.ts");
  const { stringCrc } = await import("../src/crc.ts");
  assert.equal(crcText(0), "00000000");
  assert.equal(crcText(0x036e864e), "036e864e");
  assert.notEqual(crcText(0), crcText(stringCrc("anything")));
});
