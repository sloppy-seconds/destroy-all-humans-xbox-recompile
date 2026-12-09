// Synthetic data only: the codec, the directory reader, swizzling and DXT.
import { test } from "node:test";
import assert from "node:assert/strict";
import { unpack } from "../src/unpack.ts";
import { parseDir, DIR_MAGIC } from "../src/dir.ts";
import { swizzleIndex, decodeLevel, pixelFormat, chainSize } from "../src/texture.ts";
import { stripToList } from "../src/geometry.ts";
import { stringCrc } from "../src/crc.ts";

test("unpack: literals and an overlapping back-reference", () => {
  // control: token 0 literal 'a', token 1 back-ref (n = 0: len = (v >> 14) + 3, dist = (v & 0x3fff) + 1)
  // literal 'a', then copy 5 from distance 1 -> "aaaaaa"
  const v = ((5 - 3) << 14) | 0; // len 5, dist 1
  const ctl = (1 << 30) >>> 0;     // bit 31 = 0 (literal), bit 30 = 1 (ref)
  const stream = [ctl >>> 24, (ctl >>> 16) & 255, (ctl >>> 8) & 255, ctl & 255, 0x61, v >> 8, v & 255];
  const hdr = new Uint8Array(8); const dv = new DataView(hdr.buffer);
  dv.setUint32(0, 6, true); dv.setUint32(4, stream.length, true);
  const out = unpack(Uint8Array.from([...hdr, ...stream]));
  assert.equal(new TextDecoder().decode(out), "aaaaaa");
});

test("parseDir: header, names, blocks, entries", () => {
  const b = new Uint8Array(0x400); const dv = new DataView(b.buffer);
  const sec = [0x3c, 0x200, 0x300];
  [DIR_MAGIC, 2, 1, 1, 1, 0, ...sec, 0, 0, 0, 0, 0, 0].forEach((v, i) => dv.setUint32(4 * i, v, true));
  dv.setUint32(0x3c, 1, true); b.set(new TextEncoder().encode("resident"), 0x40);
  dv.setUint32(0x200, 1, true); dv.setUint32(0x204, (100 << 3) | 0, true); dv.setUint32(0x208, 0x800, true);
  dv.setUint32(0x20c, 200, true);
  dv.setUint32(0x300, 1, true); [0x11, 0x22, 0, 0x40, 0x10, 0].forEach((v, i) => dv.setUint32(0x304 + 4 * i, v, true));
  const d = parseDir(b);
  assert.deepEqual(d.packages, ["resident"]);
  assert.equal(d.blocks[0].packed, 100); assert.equal(d.blocks[0].size, 200); assert.equal(d.blocks[0].offset, 0x800);
  assert.equal(d.entries[0].type, 0x11); assert.equal(d.entries[0].offset, 0x40);
});

test("swizzle: x and y bits interleaved, x first", () => {
  const s = swizzleIndex(4, 4);
  assert.equal(s(1, 0), 1); assert.equal(s(0, 1), 2); assert.equal(s(2, 0), 4); assert.equal(s(3, 3), 15);
  const r = swizzleIndex(8, 2); // y runs out after one bit
  assert.equal(r(0, 1), 2); assert.equal(r(2, 0), 4); assert.equal(r(4, 0), 8);
});

test("DXT1: a solid block, and the mip chain size", () => {
  const f = pixelFormat(8)!;
  assert.equal(f.name, "DXT1");
  const blk = Uint8Array.from([0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0]); // both colours pure red
  const img = decodeLevel(f, blk, 4, 4);
  assert.deepEqual([...img.rgba.subarray(0, 4)], [255, 0, 0, 255]);
  assert.equal(chainSize(f, 64, 64, 5), 2728);
});

test("A8R8G8B8 swizzled: byte order and placement", () => {
  const f = pixelFormat(0)!;
  const src = new Uint8Array(2 * 2 * 4);
  src.set([1, 2, 3, 4], 4 * 2); // swizzled index 2 is (0, 1)
  const img = decodeLevel(f, src, 2, 2);
  assert.deepEqual([...img.rgba.subarray(8, 12)], [3, 2, 1, 4]);
});

test("strip to list: degenerates dropped, winding alternated", () => {
  assert.deepEqual([...stripToList([0, 1, 2, 3, 3, 4, 4, 5, 6])], [0, 1, 2, 2, 1, 3, 4, 5, 6]);
});

test("crc: type names", () => {
  assert.equal(stringCrc("mesh"), 0x9805a0a6);
  assert.equal(stringCrc("texturedata"), 0x3be99284);
});
