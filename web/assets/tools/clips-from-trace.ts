// Which clip each placed object plays in the game, from a DAH_SCENE_TRACE capture
// (docs/formats/assets.md, "Which clip plays"). Prints counts; writes the result as
// JSON, for the viewer, to <out> (keep it under game_files/: it is game data):
//
//   DAH_SCENE_TRACE=<dir>/scene.txt ... ./build/dah_recomp  (tools/routes/farm_from_title.txt)
//   node tools/clips-from-trace.ts <dir>/scene.txt <group dir> <out.json>
//
// A "P" line is a clip started by name through a controller (0x108EA0): its owner is a
// skin instance whose +4 is the skin record's name and +0x20 its position. An
// instance is matched to the placed object (src/objects.ts) whose Lod's top child is
// that skin and whose position equals the instance's (within 0.01) when the clip
// starts. An instance matched to none (it has moved, or was spawned) still counts
// for its skin.

import { createReadStream, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { T } from "../src/types.ts";
import { objects, lodTop } from "../src/objects.ts";
import { clips } from "../src/anim.ts";

const [trace, dir, out] = process.argv.slice(2);
if (!trace || !dir || !out) throw new Error("usage: clips-from-trace.ts <scene.txt> <group dir> <out.json>");
const g = openGroup(dir);
const p = new Pointers(g);

const skinByName = new Map<number, number>();
const clipNames = new Map<number, Set<number>>();
for (const s of g.ofType(T.skin)) {
  skinByName.set(s.name, s.index);
  clipNames.set(s.index, new Set(clips(g, p, s).map((c) => c.name)));
}
const placed = objects(g, p).map((o) => ({ o, top: o.lod && lodTop(g, p, o.lod) })).filter((x) => x.top?.type === T.skin);

const f32 = (h: string) => { const b = Buffer.from(h, "hex"); return b.readFloatBE(0); };
interface Inst { skin?: number; object?: string; starts: Map<string, number> }
const inst = new Map<string, Inst>();
const n = { starts: 0, notFarmSkin: 0, nameInTable: 0, nameNotInTable: 0, zeroName: 0 };

for await (const line of createInterface({ input: createReadStream(trace) })) {
  if (!line.startsWith("P ")) continue;
  const w = line.split(" ");
  const name = parseInt(w[3], 16), channel = parseInt(w[4], 16);
  const ow = w.slice(w.indexOf("o") + 1);
  const owner = w[w.indexOf("o") - 8];
  n.starts++;
  const skin = skinByName.get(parseInt(ow[1], 16));
  if (skin === undefined) { n.notFarmSkin++; continue; }
  if (!name) { n.zeroName++; continue; }
  if (clipNames.get(skin)!.has(name)) n.nameInTable++; else { n.nameNotInTable++; continue; }
  const i: Inst = inst.get(owner) ?? { skin, starts: new Map() };
  if (!i.object) {
    const q = [f32(ow[8]), f32(ow[9]), f32(ow[10])];
    const hit = placed.find((x) => x.top!.index === skin && x.o.position.every((v, k) => Math.abs(v - q[k]) < 0.01));
    if (hit) i.object = `${hit.o.at.block}:${hit.o.at.offset}`;
  }
  const k = `${name}:${channel}`;
  i.starts.set(k, (i.starts.get(k) ?? 0) + 1);
  inst.set(owner, i);
}

// per object: its instance's most started clip; per skin: the same over all its instances
const most = (m: Map<string, number>) => [...m].sort((a, b) => b[1] - a[1])[0][0].split(":").map(Number);
const byObject: Record<string, { clip: number; channel: number }> = {};
const skinStarts = new Map<number, Map<string, number>>();
for (const i of inst.values()) {
  const [clip, channel] = most(i.starts);
  if (i.object) byObject[i.object] = { clip, channel };
  const s = skinStarts.get(i.skin!) ?? new Map();
  for (const [k, c] of i.starts) s.set(k, (s.get(k) ?? 0) + c);
  skinStarts.set(i.skin!, s);
}
const bySkin: Record<string, { clip: number; channel: number }> = {};
for (const [skin, s] of skinStarts) { const [clip, channel] = most(s); bySkin[String(g.dir.entries[skin].name)] = { clip, channel }; }
writeFileSync(out, JSON.stringify({ byObject, bySkin }));

const matched = [...inst.values()].filter((i) => i.object).length;
console.log({ ...n, instances: inst.size, matchedToPlacedObject: matched, placedSkinObjects: placed.length, skinsWithAClip: skinStarts.size });
