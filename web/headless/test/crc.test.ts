import { test } from "node:test";
import assert from "node:assert/strict";
import { stringCrc, stringCrcBytes } from "../src/crc.ts";

test("string_crc matches the selectors the XBE compares against", () => {
  // each value is an immediate in the executable's code, next to the engine string it hashes
  assert.equal(stringCrc("Switch"), 0x4bed1273);
  assert.equal(stringCrc("uses"), 0x1d7f02c9);
  assert.equal(stringCrc("driver"), 0x5071f52c);
  assert.equal(stringCrc("debug"), 0x1c329ab7);
  assert.equal(stringCrc("lua"), 0x42ef1fd7);
  assert.equal(stringCrc("CreateMode"), 0xd656a60d);
  assert.equal(stringCrc("ignition"), 0xc4c2ceb4);
});

test("string_crc is case-insensitive for ASCII and seed 0 is the plain CRC", () => {
  assert.equal(stringCrc("IGNITION"), stringCrc("ignition"));
  assert.equal(stringCrc(""), 0);
  assert.notEqual(stringCrc("a", 1), stringCrc("a"));
});

test("bytes >= 0x80 go through the sign-extended lowercase index", () => {
  // they map to bytes of the CRC table, so they differ from each other and from ASCII
  const a = stringCrcBytes(Uint8Array.of(0x80)), b = stringCrcBytes(Uint8Array.of(0x81));
  assert.notEqual(a, b);
  assert.equal(stringCrcBytes(Uint8Array.of(0x41)), stringCrc("a"));
});
