/**
 * For every skinned batch drawn on one frame: how far is its palette from the identity,
 * and how many of its bones does any clip animate?
 *
 * A skin no clip animates is at its rest pose in every frame, so if the palette is
 * pose * inverse(rest) its palette must read as the identity - no phase, no channel
 * model, nothing to fit. Many such skins exist on farm. If their palettes are not the
 * identity, the matrices printed are the real bind, and that is the answer rather than
 * a failure.
 *
 * Usage: npx tsx tools/palette-statics.ts <INPUT_LOG> <group dir> <frame> [palette start]
 */
import { readFileSync } from "node:fs";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { skinSections } from "../src/skin.ts";
import { hierarchy } from "../src/objects.ts";
import { clips } from "../src/anim.ts";

const [logPath, groupDir, frameArg, startArg] = process.argv.slice(2);
const wantFrame = frameArg === "any" ? null : Number(frameArg);
const P0 = startArg === undefined ? 86 : Number(startArg);
const g = openGroup(groupDir);
const p = new Pointers(g);

function hexfloat(s: string): number {
  const m = /^(-?)0x([01])\.([0-9a-f]+)p([+-]?\d+)$/.exec(s);
  if (!m) return NaN;
  const frac = parseInt(m[3], 16) / Math.pow(16, m[3].length);
  return (m[1] === "-" ? -1 : 1) * (+m[2] + frac) * Math.pow(2, +m[4]);
}
interface Spec { skin: string; tag: string; nodes: number[]; statics: number; v0: number[] }
const specs: Spec[] = [];
for (const e of g.dir.entries) {
  if (e.type !== 0x7c6ff505) continue;
  const nd = hierarchy(g, p, e);
  if (!nd.length) continue;
  const anim = new Set<number>();
  for (const c of clips(g, p, e)) for (const t of c.tracks) anim.add(t.node);
  const secs = skinSections(g, p, e);
  if (!secs) continue;
  secs.forEach((s, si) => s.batches.forEach((b, bi) => {
    const v = b.vertexStart;
    const ns = b.bones.map(([n]) => n);
    specs.push({
      skin: e.name.toString(16), tag: `s${si}b${bi}`, nodes: ns,
      statics: ns.filter((n) => !anim.has(nd[n]?.name ?? -1)).length,
      v0: [0, 1, 2].map((k) => s.position[3 * v + k]),
    });
  }));
}

const I = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]];
interface Cur { c?: number[][]; frame?: number }
let cur: Cur | null = null;
const seen = new Set<string>();
const out: string[] = [];
for (const line of readFileSync(logPath, "latin1").split("\n")) {
  if (line.startsWith("B ")) {
    const m = line.match(/inputs=(\d+) indices=\d+ frame=(\d+)/);
    cur = m && (wantFrame === null || +m[2] === wantFrame) ? { frame: +m[2] } : null;
  } else if (cur) {
    if (line.startsWith("C ")) cur.c = line.slice(2).trim().split(" ").map((r) => r.split(",").map(Number));
    else if (line.startsWith("V 0 ") && cur.c) {
      const f = line.slice(4).trim().split(" ")[0].split(",").map(hexfloat);
      const sp = specs.find((s) => [0, 1, 2].every((k) => Math.abs(f[k] - s.v0[k]) < 1e-5));
      if (sp && !seen.has(sp.skin + sp.tag)) {
        seen.add(sp.skin + sp.tag);
        let worstI = 0, worstStatic = 0, worstAnim = 0;
        sp.nodes.forEach((n, i) => {
          for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) {
            const d = Math.abs(cur!.c![P0 + 3 * i + r][c] - I[r][c]);
            worstI = Math.max(worstI, d);
            if (sp.statics === sp.nodes.length) worstStatic = Math.max(worstStatic, d);
          }
        });
        out.push(`${sp.skin} ${sp.tag} @frame ${cur.frame} bones=${sp.nodes.length} static=${sp.statics} worst|P-I|=${worstI.toExponential(2)}${sp.statics === sp.nodes.length ? `  [FULLY STATIC: ${worstStatic.toExponential(2)}]` : ""}`);
      }
      cur = null;
    }
  }
}
out.sort((a, b) => (a.includes("FULLY") ? -1 : 1) - (b.includes("FULLY") ? -1 : 1));
console.log(`${wantFrame === null ? "any frame" : `frame ${wantFrame}`}, palette at c[${P0}]: ${out.length} skinned batches drawn`);
out.forEach((o) => console.log("  " + o));
