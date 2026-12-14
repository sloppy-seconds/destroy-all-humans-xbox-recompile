// Which clip each placed object plays in the game, from a DAH_SCENE_TRACE capture
// (docs/formats/assets.md, "Which clip plays"). Prints counts; writes the result as
// JSON, for the viewer, to <out> (keep it under game_files/: it is game data):
//
//   DAH_SCENE_TRACE=<dir>/scene.txt ... ./build/dah_recomp  (tools/routes/farm_from_title.txt)
//   node tools/clips-from-trace.ts <dir>/scene.txt <group dir> <out.json>
//
// With --skin <name-hex>, also print every (clip, channel) that one skin played, with
// its start flips and the disc table's duration and track count. <out> may then be
// "-" to skip writing the viewer JSON. This is how Crypto's clip table was built
// (issues/007):
//
//   node tools/clips-from-trace.ts <dir>/scene.txt <group> - --skin ADAE0249
//
// A "P" line is a clip started by name through a controller (0x108EA0): its owner is a
// skin instance whose +4 is the skin record's name and +0x20 its position. An
// instance is matched to the placed object (src/objects.ts) whose Lod's top child is
// that skin and whose position equals the instance's (within 0.01) when the clip
// starts. An instance matched to none (it has moved, or was spawned) still counts
// for its skin.
//
// Field order, because getting it wrong looks plausible: `P <flip> <t> <clip> <channel>`
// where <t> is the animation object's POINTER, so w[2] reads as a heap address and is
// not a name. The clip is w[3], the channel w[4], and the skin is +4 inside the `o` dump.

import { createReadStream, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { T } from "../src/types.ts";
import { objects, lodTop } from "../src/objects.ts";
import { clips } from "../src/anim.ts";

const argv = process.argv.slice(2);
const flag = (name: string) => {
  const i = argv.indexOf(name);
  if (i < 0) return undefined;
  const v = argv[i + 1];
  argv.splice(i, 2);
  return v;
};
const wantSkinName = flag("--skin");
const [trace, dir, out] = argv;
if (!trace || !dir || !out) {
  throw new Error("usage: clips-from-trace.ts <scene.txt> <group dir> <out.json|-> [--skin <name-hex>]");
}
const g = openGroup(dir);
const p = new Pointers(g);

const skinByName = new Map<number, number>();
const clipNames = new Map<number, Set<number>>();
const clipInfo = new Map<number, Map<number, { dur: number; tracks: number }>>();
for (const s of g.ofType(T.skin)) {
  skinByName.set(s.name, s.index);
  const cs = clips(g, p, s);
  clipNames.set(s.index, new Set(cs.map((c) => c.name)));
  clipInfo.set(s.index, new Map(cs.map((c) => [c.name, { dur: c.duration, tracks: c.tracks.length }])));
}
const wantSkin = wantSkinName === undefined ? undefined : skinByName.get(parseInt(wantSkinName, 16));
if (wantSkinName !== undefined && wantSkin === undefined) {
  throw new Error(`skin ${wantSkinName} is not in ${dir}`);
}
interface Detail { clip: number; ch: number; inTable: boolean; flips: number[]; dur?: number; tracks?: number }
const detail = new Map<string, Detail>();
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
  const inTable = clipNames.get(skin)!.has(name);
  if (skin === wantSkin) {
    const k = `${name}:${channel}`;
    const d = detail.get(k) ?? {
      clip: name, ch: channel, inTable, flips: [],
      ...(clipInfo.get(skin)!.get(name) ? { dur: clipInfo.get(skin)!.get(name)!.dur,
                                            tracks: clipInfo.get(skin)!.get(name)!.tracks } : {}),
    };
    d.flips.push(Number(w[1]));
    detail.set(k, d);
  }
  if (!inTable) { n.nameNotInTable++; continue; }
  const i: Inst = inst.get(owner) ?? { skin, starts: new Map() };
  if (!i.object) {
    const q = [f32(ow[8]), f32(ow[9]), f32(ow[10])];
    const hit = placed.find((x) => x.top!.index === skin && x.o.position.every((v, k) => Math.abs(v - q[k]) < 0.01));
    if (hit) i.object = `${hit.o.at.block}:${hit.o.at.offset}`;
  }
  const k = `${name}:${channel}`;
  i.starts.set(k, (i.starts.get(k) ?? 0) + 1);
  inst.set(owner, i);
  if (inTable) n.nameInTable++;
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
if (out !== "-") writeFileSync(out, JSON.stringify({ byObject, bySkin }));

const matched = [...inst.values()].filter((i) => i.object).length;
console.log({ ...n, instances: inst.size, matchedToPlacedObject: matched, placedSkinObjects: placed.length, skinsWithAClip: skinStarts.size });

if (wantSkin !== undefined) {
  const hex = (v: number) => v.toString(16).toUpperCase().padStart(8, "0");
  const rows = [...detail.values()].sort((a, b) => a.flips[0] - b.flips[0]);
  console.log(`\nskin ${hex(g.dir.entries[wantSkin].name)}: ${clipInfo.get(wantSkin)!.size} clips in the disc table`
    + `; ${rows.length} (clip,channel) pairs seen, ${rows.filter((r) => !r.inTable).length} not in it`);
  console.log("clip      ch  inTable   n  first  flips                                    dur     tracks");
  for (const r of rows) {
    console.log(`${hex(r.clip)}  ${r.ch}   ${r.inTable ? "yes" : "NO "}     ${String(r.flips.length).padStart(2)}`
      + ` ${String(r.flips[0]).padStart(5)}  ${r.flips.slice(0, 6).join(",")}${r.flips.length > 6 ? ",..." : ""}`
      + `   ${r.dur !== undefined ? `${r.dur.toFixed(2)}s`.padStart(6) : "      -"}`
      + `  ${r.tracks ?? "-"}`);
  }
}
