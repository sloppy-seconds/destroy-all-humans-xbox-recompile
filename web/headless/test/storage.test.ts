import { test } from "node:test";
import assert from "node:assert/strict";
import { StorageFlow, KIND_WORKING, KIND_QUESTION, KIND_BOOT, KIND_INDEX, KIND_SAVE, KIND_LOAD, SAVE_DONE } from "../src/systems/storage.ts";

const kinds = (s: StorageFlow, n: number) => Array.from({ length: n }, () => s.status().kind);

test("boot and index are done at the first poll, result 1, no message", () => {
  const s = new StorageFlow();
  s.boot();
  assert.deepEqual([s.status().kind, s.record.result, s.record.message], [KIND_BOOT, 1, undefined]);
  s.index();
  assert.equal(s.status().kind, KIND_INDEX);
});

test("a load: working with an 800 ms delay, then done with the slot's file applied", () => {
  const s = new StorageFlow();
  const file = new Uint8Array(0x2264);
  let applied: Uint8Array | undefined;
  s.slotFile = (n) => (n === 1 ? file : undefined);
  s.onLoad = (f) => { applied = f; };
  s.load(1);
  const r = s.status();
  assert.deepEqual([r.kind, r.delay, applied], [KIND_WORKING, 800, undefined]);
  assert.deepEqual([s.status().kind, s.record.result, applied], [KIND_LOAD, 1, file]);
});

test("a load of an empty slot aborts", () => {
  const s = new StorageFlow();
  s.load(0);
  assert.deepEqual(kinds(s, 2), [KIND_WORKING, KIND_LOAD]);
  assert.equal(s.record.result, 0);
});

test("a save works twice, asks once, and waits for the answer", () => {
  const s = new StorageFlow();
  s.save(0);
  assert.deepEqual(kinds(s, 3), [KIND_WORKING, KIND_WORKING, KIND_QUESTION]);
  assert.equal(s.record.message, SAVE_DONE);
  assert.equal(s.status().kind, KIND_QUESTION);       // no answer yet: the same record
  s.answer(0);
  assert.deepEqual([s.status().kind, s.record.result], [KIND_SAVE, 1]);
});
