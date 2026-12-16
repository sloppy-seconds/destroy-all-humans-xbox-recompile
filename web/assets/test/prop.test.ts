import test from "node:test";
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { resolve } from "node:path";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { T } from "../src/types.ts";
import { propLods, propModel, propMessages, lodClips } from "../src/prop.ts";

const DISC = resolve(import.meta.dirname, "../../../game_files/blocks/sites/farm");
const skip = existsSync(DISC) ? false : "no game_files/blocks/sites/farm";

// the jetpack: the character constructor 0x000520F0 fetches type (0x1D9D48EC, 0x22A0C6A1)
const JETPACK_TYPE = 0x22a0c6a1;

test("the jetpack prop: one Lod, a model on a 9-node skeleton, the state clips", { skip }, () => {
  const g = openGroup(DISC);
  const p = new Pointers(g);
  const type = g.find(T.type, JETPACK_TYPE)!;
  const lods = propLods(g, p, type);
  assert.deepEqual(lods.map((l) => l.name >>> 0), [0x5dc7746c]);
  const m = propModel(g, p, lods[0])!;
  assert.equal(m.model.name >>> 0, 0x5dc7746c, "the top detail is named like its Lod");
  assert.equal(m.nodes.length, 9);
  for (const x of m.parts) assert.ok(x.node < m.nodes.length);
  // the model's own table (+0xCC) and the Lod's (+0xE4) name the same clips
  assert.deepEqual(m.clips.map((c) => c.name >>> 0).sort(), lodClips(g, p, lods[0]).map((c) => c.name >>> 0).sort());
  for (const x of m.parts) assert.ok(x.node < m.nodes.length);
  // every clip the jetpack state handlers and 0x0004F5C0 start is in the table
  const names = new Set(m.clips.map((c) => c.name >>> 0));
  for (const c of [0xd02e3793, 0x65e86346, 0xd08c8e0b, 0x267d4d75, 0x1797e7e6, 0x86cda2da, 0x57341ae9, 0x023642aa])
    assert.ok(names.has(c), c.toString(16));
  // the skeleton found by name is the one the clips animate: every track names a node
  const nodeNames = new Set(m.nodes.map((n) => n.name >>> 0));
  for (const c of m.clips) for (const t of c.tracks) assert.ok(nodeNames.has(t.node >>> 0), t.node.toString(16));
});

test("the jetpack's message table: Active Enter starts C8A438CC at both arm tips", { skip }, () => {
  const g = openGroup(DISC);
  const p = new Pointers(g);
  const msgs = propMessages(g, p, g.find(T.type, JETPACK_TYPE)!);
  assert.equal(msgs.size, 12);
  assert.deepEqual(msgs.get(0x1674e2f1)!.slice(0, 2).map((i) => [i.kind, i.crc >>> 0, i.node >>> 0]),
    [[0x11, 0xc8a438cc, 0x24e498d1], [0x11, 0xc8a438cc, 0x06d7febf]]);
});
