import { test } from "node:test";
import assert from "node:assert/strict";
import { StorageFlow, LOAD_MS, KIND_WORKING, KIND_BOOT, KIND_INDEX, KIND_LOAD } from "../src/systems/storage.ts";

test("boot and index finish at the next poll, result 1, no message", () => {
  const s = new StorageFlow();
  s.boot(100);
  assert.deepEqual([s.status(100).kind, s.record.result, s.record.message], [KIND_BOOT, 1, undefined]);
  s.index(120);
  assert.equal(s.status(120).kind, KIND_INDEX);
});

test("a load works for LOAD_MS with an 800 ms delay, then applies the slot's file", () => {
  const s = new StorageFlow();
  const file = new Uint8Array(0x2264);
  let applied: Uint8Array | undefined;
  s.slotFile = (n) => (n === 1 ? file : undefined);
  s.onLoad = (f) => { applied = f; };
  s.load(1, 1000);
  const r = s.status(1000);
  assert.deepEqual([r.kind, r.delay], [KIND_WORKING, 800]);
  assert.equal(applied, undefined);
  const done = s.status(1000 + LOAD_MS);
  assert.deepEqual([done.kind, done.result], [KIND_LOAD, 1]);
  assert.equal(applied, file);
});

test("a load of an empty slot aborts", () => {
  const s = new StorageFlow();
  s.load(0, 0);
  assert.deepEqual([s.status(LOAD_MS).kind, s.record.result], [KIND_LOAD, 0]);
});
