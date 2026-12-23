// Checks the material rules (src/material.ts) against what the game drew: a scene
// trace from the recompiled game, DAH_SCENE_TRACE=<file> (src/dah_scene_trace.c).
// Prints counts only.
//
//   node tools/verify-scene.ts <scene.txt> [game_files/blocks/sites/farm]
//
// For each mesh drawn (the node's own name), every (material index -> material id)
// the game used must be what Materials.forMesh gives for a mesh of that name; for
// each material, each texture stage's texturedata name must be Materials.stages'.

import { createReadStream } from "node:fs";
import { createInterface } from "node:readline";
import { join } from "node:path";
import { openGroup } from "../src/node.ts";
import { T } from "../src/types.ts";
import { recordName } from "../src/world.ts";
import { Materials } from "../src/material.ts";

const trace = process.argv[2];
const dir = process.argv[3] ?? join(import.meta.dirname, "../../../game_files/blocks/sites/farm");
if (!trace) { console.error("usage: verify-scene.ts <scene.txt> [group dir]"); process.exit(2); }
const g = openGroup(dir);
const mats = new Materials(g);

const lists = new Map<number, Map<number, number>>();          // mesh name -> index -> material id
const stages = new Map<number, (number | null)[]>();           // material id -> texture names per stage
for await (const line of createInterface({ input: createReadStream(trace, "latin1"), crlfDelay: Infinity })) {
  if (!line.startsWith("M ") || !line.includes(" m ")) continue;
  const t = line.split(" ");
  const mesh = parseInt(t[8], 16);
  const l = lists.get(mesh) ?? new Map<number, number>();
  lists.set(mesh, l);
  for (const it of line.split(" m ")[1].trim().split(" ")) {
    const p = it.split(":");
    if (p.length < 9) continue;
    const id = parseInt(p[4], 16);
    l.set(+p[1], id);
    stages.set(id, p.slice(5, 9).map((s) => { const [ti, , d] = s.split("/"); return +ti < 0 ? null : parseInt(d, 16); }));
  }
}

const byName = new Map<number, number[]>();
for (const e of g.ofType(T.mesh)) { const n = recordName(g, e); byName.set(n, [...(byName.get(n) ?? []), e.index]); }
const count: Record<string, number> = {};
const add = (k: string) => (count[k] = (count[k] ?? 0) + 1);

for (const [mesh, used] of lists) {
  const cands = byName.get(mesh) ?? [];
  if (!cands.length) { add("lists: mesh not in this group"); continue; }
  const how = new Set<string>();
  const ok = cands.map((i) => {
    const r = mats.lookup(g.dir.entries[i]);
    how.add(r.how);
    return [...used].every(([k, id]) => { const m = r.list[k]; return m !== undefined && recordName(g, m) === id; });
  });
  add(`lists by ${[...how].join("+")}: ` + (ok.every(Boolean) ? "match" : ok.some(Boolean) ? "some same-name meshes match" : "differ"));
}

const matById = new Map<number, number[]>();
for (const e of g.ofType(T.material)) { const n = recordName(g, e); matById.set(n, [...(matById.get(n) ?? []), e.index]); }
for (const [id, want] of stages) {
  const cands = matById.get(id) ?? [];
  if (!cands.length) { add("materials: not in this group"); continue; }
  const ok = cands.map((i) => {
    const got = mats.stages(g.dir.entries[i]).map((s) => (s ? s.data : null));
    return want.every((w, k) => w === got[k]);
  });
  add(ok.every(Boolean) ? "material stages: match" : ok.some(Boolean) ? "material stages: some copies match" : "material stages: differ");
}
console.log(`${lists.size} meshes and ${stages.size} materials in the trace`);
console.log(count);
