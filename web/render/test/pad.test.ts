import { test } from "node:test";
import assert from "node:assert/strict";
import { gamepadState, mergePads } from "../src/pad.ts";

function fakePad(pressed: number[], axes: number[], values: Record<number, number> = {}, mapping = "standard") {
  const buttons = Array.from({ length: 17 }, (_, i) => ({ pressed: pressed.includes(i) || (values[i] ?? 0) > 0.5, value: values[i] ?? (pressed.includes(i) ? 1 : 0) }));
  Object.defineProperty(globalThis, "navigator", { value: { getGamepads: () => [null, { connected: true, mapping, id: "test", buttons, axes }] }, configurable: true });
}

test("a standard pad: A, Menu, d-pad up, LB is Black, a half trigger, sticks with +Y up", () => {
  fakePad([0, 9, 12, 4], [0.5, -1, 0, 1], { 7: 0.5 });
  const p = gamepadState()!;
  assert.equal(p.buttons, 0x10 | 0x01);
  assert.deepEqual(p.analog, [255, 0, 0, 0, 255, 0, 0, 128]);
  assert.deepEqual(p.sticks, [16384, 32767, 0, -32768]);
});

test("a pad the browser has not mapped is not read", () => {
  fakePad([0], [0, 0, 0, 0], {}, "");
  assert.equal(gamepadState(), undefined);
});

test("merge: buttons or'd, the keyboard's stick kept while the pad's rests near centre", () => {
  const k = { buttons: 0x20, analog: [0, 255, 0, 0, 0, 0, 0, 0], sticks: [32767, 0, 0, 0] };
  const g = { buttons: 0x10, analog: [255, 0, 0, 0, 0, 0, 0, 0], sticks: [1200, 20000, 0, 0] };
  assert.deepEqual(mergePads(k, g), { buttons: 0x30, analog: [255, 255, 0, 0, 0, 0, 0, 0], sticks: [32767, 20000, 0, 0] });
});
