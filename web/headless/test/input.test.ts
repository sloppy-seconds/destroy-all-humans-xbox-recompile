import { test } from "node:test";
import assert from "node:assert/strict";
import {
  axisValue, Device, EVENT_PRESS, EVENT_RELEASE, EVENT_REPEAT, NEUTRAL, parseRoute, type PadEvent, type RawPad,
} from "../src/systems/input.ts";

const pad = (p: Partial<RawPad>): RawPad => ({ ...NEUTRAL, analog: [...NEUTRAL.analog], sticks: [...NEUTRAL.sticks], ...p });

test("input: axes read 0 inside the dead zone and rescale outside it (0x0FF520)", () => {
  assert.equal(axisValue(0), 0);
  assert.equal(axisValue(8000), 0);                       // 0.244
  assert.equal(axisValue(32767), 1);
  assert.equal(axisValue(-32768), -1);
  assert.ok(Math.abs(axisValue(16384) - (0.5 - 0.25) * 4 / 3) < 1e-4);
  assert.ok(Math.abs(axisValue(-16384) + (0.5 - 0.25) * 4 / 3) < 1e-4);
});

test("input: analog buttons press above 255/threshold; values are byte/255", () => {
  const d = new Device(0);
  d.update(pad({ analog: [31, 0, 0, 0, 0, 0, 127, 0] }), 1 / 30, 0);
  assert.equal(d.buttons[0].pressed, false);              // A: needs > 31
  assert.equal(d.buttons[14].pressed, false);             // LT: needs > 127
  d.update(pad({ analog: [32, 0, 0, 0, 0, 0, 128, 0] }), 1 / 30, 33);
  assert.equal(d.buttons[0].pressed, true);
  assert.ok(Math.abs(d.buttons[0].value - 32 / 255) < 1e-6);
  assert.equal(d.buttons[14].pressed, true);
});

test("input: press, repeat after 500 ms then every 100 ms, release; d-pad posts 5..8 too", () => {
  const d = new Device(0), held = pad({ buttons: 0x10 });   // START = button 4
  d.update(held, 1 / 30, 0);
  assert.deepEqual(d.events, [{ port: 0, type: EVENT_PRESS, button: 4 }]);
  d.update(held, 1 / 30, 400);
  assert.deepEqual(d.events, []);
  d.update(held, 1 / 30, 501);
  assert.deepEqual((d.events as PadEvent[]).map((e) => e.type), [EVENT_REPEAT]);
  d.update(held, 1 / 30, 560);
  assert.deepEqual(d.events, []);
  d.update(held, 1 / 30, 601);
  assert.deepEqual((d.events as PadEvent[]).map((e) => e.type), [EVENT_REPEAT]);
  d.update(NEUTRAL, 1 / 30, 650);
  assert.deepEqual(d.events, [{ port: 0, type: EVENT_RELEASE, button: 4 }]);
  d.update(pad({ buttons: 0x04 }), 1 / 30, 700);            // d-pad left = button 10
  assert.deepEqual((d.events as PadEvent[]).map((e) => [e.type, e.button]), [[EVENT_PRESS, 10], [7, 10]]);
});

test("input: a button's event-disable time holds back its press", () => {
  const d = new Device(0);
  d.buttons[0].disable = 0.05;
  d.update(pad({ analog: [255, 0, 0, 0, 0, 0, 0, 0] }), 1 / 30, 0);
  assert.deepEqual(d.events, []);
});

test("input: a route plays its steps by loop, neutral after the last", () => {
  const at = parseRoute("# c\n10 -\n5 START\n3 A+UP 0 32767 0 0\n");
  assert.equal(at(9).buttons, 0);
  assert.equal(at(10).buttons, 0x10);
  assert.equal(at(14).buttons, 0x10);
  const p = at(15);
  assert.equal(p.buttons, 0x01);
  assert.equal(p.analog[0], 255);
  assert.equal(p.sticks[1], 32767);
  assert.equal(at(18), NEUTRAL);
});
