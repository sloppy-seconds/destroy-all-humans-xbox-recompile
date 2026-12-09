import { test } from "node:test";
import assert from "node:assert/strict";
import { gameRig } from "./helpers.ts";
import { BLOCK_SIZE, CAPACITY, Progress } from "../src/systems/progress.ts";
import { stringCrc } from "../src/crc.ts";

test("Add/Find/Remove per kind; the flag defaults to saved; Reset clears all", async () => {
  const r = await gameRig(), vm = r.vm(), p = r.engine.progress;
  assert.equal(vm.invoke("progress.AddKey", "k1")[0], 1);
  assert.equal(vm.invoke("progress.FindKey", "K1")[0], 1);
  assert.equal(vm.invoke("progress.FindKey", "k2")[0], undefined);
  vm.invoke("progress.AddF32", "f", 0.1);
  assert.equal(vm.invoke("progress.FindF32", "f")[0], Math.fround(0.1));
  vm.invoke("progress.AddS32", "s", 7.9, undefined);
  assert.equal(vm.invoke("progress.FindS32", "s")[0], 7);
  assert.equal(p.find("s32", "s")!.flag, false);
  vm.invoke("progress.AddStr", "t", "x".repeat(100));
  assert.equal((vm.invoke("progress.FindStr", "t")[0] as string).length, 63);
  vm.invoke("progress.RemoveF32", "f");
  assert.equal(vm.invoke("progress.FindF32", "f")[0], undefined);
  vm.invoke("progress.Reset");
  assert.equal(p.arrays.key.length + p.arrays.s32.length + p.arrays.str.length, 0);
});

test("arrays stay sorted by CRC and refuse past their capacity", () => {
  const p = new Progress();
  for (let i = 0; i < CAPACITY.str; i++) assert.ok(p.add("str", `s${i}`, "v", true));
  assert.equal(p.add("str", "one more", "v", true), false);
  assert.ok(p.add("str", "s0", "updated", true)); // an existing key still updates
  for (let i = 0; i < 50; i++) p.add("key", `key${i}`, undefined, true);
  const crcs = p.arrays.key.map((e) => e.crc);
  assert.deepEqual(crcs, [...crcs].sort((a, b) => a - b));
});

test("the saved form: four sections, flagged entries only, the documented byte layout", () => {
  const p = new Progress();
  p.add("key", "a", undefined, true);
  p.add("key", "unsaved", undefined, false);
  p.add("f32", "f", 1.5, true);
  p.add("s32", "s", -2, true);
  p.add("str", "t", "hi", true);
  const b = p.serialize();
  const dv = new DataView(b.buffer);
  assert.equal(b.length, 4 + 4 + 4 + 8 + 4 + 8 + 4 + 4 + 1 + 2);
  assert.equal(dv.getUint32(0, true), 1);
  assert.equal(dv.getUint32(4, true), stringCrc("a"));
  assert.equal(dv.getUint32(8, true), 1);
  assert.equal(dv.getFloat32(16, true), 1.5);
  assert.equal(dv.getInt32(28, true), -2);
  assert.equal(dv.getUint8(40), 2);
  const q = new Progress();
  q.deserialize(b);
  assert.equal(q.find("str", "t")!.value, "hi");
  assert.equal(q.find("key", "unsaved"), undefined);
  assert.ok(q.arrays.key.every((e) => e.flag));
  const empty = new Progress().serialize();
  assert.equal(empty.length, 16);
});

test("save file layout, block bound, slots, info and dates", async () => {
  const p = new Progress();
  p.info = { a: 3, b: 4, time: 0 };
  const f = p.saveFile();
  assert.equal(f.length, 8804);
  const q = new Progress();
  q.loadSaveFile(f);
  assert.deepEqual(q.info, { a: 3, b: 4, time: 0 });
  for (let i = 0; i < CAPACITY.key; i++) p.add("key", `k${i}`, undefined, true);
  for (let i = 0; i < CAPACITY.f32; i++) p.add("f32", `f${i}`, 1, true);
  for (let i = 0; i < CAPACITY.s32; i++) p.add("s32", `s${i}`, 1, true);
  assert.ok(p.serialize().length <= BLOCK_SIZE);
  for (let i = 0; i < CAPACITY.str; i++) p.add("str", `t${i}`, "y".repeat(63), true);
  // every array full with 63-character strings fills the block exactly:
  // 4 + 1024*4 + 4 + 384*8 + 4 + 128*8 + 4 + 8*68 = 8,752 = 0x2230
  assert.equal(p.serialize().length, BLOCK_SIZE);

  const r = await gameRig(), vm = r.vm();
  assert.equal(vm.invoke("progress.ValidSlot", 1)[0], 1);
  assert.equal(vm.invoke("progress.ValidSlot", 4)[0], undefined);
  assert.deepEqual(vm.invoke("progress.GetSlotState", 2), ["empty"]);
  assert.deepEqual(vm.invoke("progress.GetSlotState", 0), []);
  assert.deepEqual(vm.invoke("progress.GetSlotInfo", 1), []);
  assert.equal(vm.invoke("progress.GetUsedSlotCount")[0], 0);
  vm.invoke("progress.SetInfo", -5, 9);
  const t = Date.UTC(2005, 4, 4, 12) / 1000;
  r.engine.progress.info.time = t;
  const [a, b, date] = vm.invoke("progress.GetInfo");
  assert.deepEqual([a, b], [0, 9]);
  assert.match(date as string, /^05\/0[34]\/2005$/);
  r.engine.progress.region = 4;
  assert.match(r.engine.progress.formatDate(t), /^0[34]\/05\/2005$/);
});
