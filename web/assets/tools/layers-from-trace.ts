// Which layers the game started, and whether src/layers.ts explains which placed
// objects were live, from a DAH_SCENE_TRACE capture (docs/formats/assets.md,
// "Layers"). Prints counts; writes {"started": [crc, ...]} to <out> for the viewer
// (keep it under game_files/captures/<group>/layers.json):
//
//   DAH_SCENE_TRACE=<dir>/scene.txt ... ./build/dah_recomp  (tools/routes/farm_from_title.txt)
//   node tools/layers-from-trace.ts <dir>/scene.txt <group dir> <out.json>
//
// "O" lines are the objects the per-frame visibility check ran on (live); "Y" lines
// the layers started (name CRC). A placed object's guest address is its block's base
// plus its offset; the base is the one that maps the most O lines onto objects.

import { createReadStream, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { objects } from "../src/objects.ts";
import { layers } from "../src/layers.ts";

const [trace, dir, out] = process.argv.slice(2);
if (!trace || !dir || !out) throw new Error("usage: layers-from-trace.ts <scene.txt> <group dir> <out.json>");
const g = openGroup(dir);
const p = new Pointers(g);
const os = objects(g, p);
const at = (t: { block: number; offset: number }) => `${t.block}:${t.offset}`;
const isObj = new Set(os.map((o) => at(o.at)));
const ls = layers(g, p, (t) => isObj.has(at(t)));

const live: number[] = [];
const started = new Set<number>();
for await (const line of createInterface({ input: createReadStream(trace) })) {
  if (line.startsWith("O ")) live.push(parseInt(line.split(" ")[2], 16));
  else if (line.startsWith("Y ")) started.add(parseInt(line.split(" ")[2], 16));
}
// the base: the one under which the most live addresses are object records (one block)
const blocks = new Set(os.map((o) => o.at.block));
if (blocks.size !== 1) throw new Error(`objects in ${blocks.size} blocks; this tool handles one`);
const offs = new Set(os.map((o) => o.at.offset));
const votes = new Map<number, number>();
for (const a of live) for (const o of os.slice(0, 64)) { const b = a - o.at.offset; votes.set(b, (votes.get(b) ?? 0) + 1); }
const base = [...votes].sort((x, y) => y[1] - x[1])[0][0];
const liveOff = new Set(live.map((a) => a - base).filter((o) => offs.has(o)));

const layerOf = new Map<number, number>();
for (const l of ls) for (const t of l.objects) layerOf.set(t.offset, l.name);
const n = { objects: os.length, live: liveOff.size, inNoLayer: 0, inNoLayerLive: 0, inStarted: 0, inStartedLive: 0, inOther: 0, inOtherLive: 0 };
for (const o of os) {
  const l = layerOf.get(o.at.offset), lv = liveOff.has(o.at.offset);
  if (l === undefined) { n.inNoLayer++; if (lv) n.inNoLayerLive++; }
  else if (started.has(l)) { n.inStarted++; if (lv) n.inStartedLive++; }
  else { n.inOther++; if (lv) n.inOtherLive++; }
}
writeFileSync(out, JSON.stringify({ started: [...started] }));
console.log({ layers: ls.length, layersStarted: started.size, startedDefined: ls.filter((l) => started.has(l.name)).length, ...n });
