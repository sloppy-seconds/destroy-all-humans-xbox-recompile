/**
 * Pin the bone palette's register offset with no knowledge of the pose.
 *
 * A skinned character is drawn as several batches, each with its own palette, and the
 * same bone appears in more than one of them. Whatever the pose is, at one frame the
 * entry for a shared bone has to be the same matrix in every batch that binds it - but
 * only if the palette is read from the right register and indexed by the batch's own
 * bone order. So scan the offset and score how well shared bones agree: the true offset
 * makes them identical, every other one makes them differ by whole rotations.
 *
 * This is the test that says whether "the run of orthonormal 3x4 matrices is the bone
 * palette, indexed by the batch's bone list" is a fact or an assumption.
 *
 * Usage: npx tsx tools/palette-align.ts <INPUT_LOG> <group dir> <skin hex> <frame>
 */
import { readFileSync } from "node:fs";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { skinSections } from "../src/skin.ts";

const [logPath, groupDir, skinHex, frameArg] = process.argv.slice(2);
const wantFrame = Number(frameArg);
const g = openGroup(groupDir);
const p = new Pointers(g);
const skin = g.dir.entries.find((e) => e.type === 0x7c6ff505 && e.name === parseInt(skinHex, 16))!;
const secs = skinSections(g, p, skin)!;

function hexfloat(s: string): number {
  const m = /^(-?)0x([01])\.([0-9a-f]+)p([+-]?\d+)$/.exec(s);
  if (!m) return NaN;
  const frac = parseInt(m[3], 16) / Math.pow(16, m[3].length);
  return (m[1] === "-" ? -1 : 1) * (+m[2] + frac) * Math.pow(2, +m[4]);
}

/** This skin's batches: bone nodes, and the rest position of the first vertex. */
interface Spec { tag: string; nodes: number[]; v0: number[] }
const specs: Spec[] = [];
secs.forEach((s, si) => s.batches.forEach((b, bi) => {
  const v = b.vertexStart;
  specs.push({
    tag: `s${si}b${bi}`, nodes: b.bones.map(([n]) => n),
    v0: [0, 1, 2].map((k) => s.position[3 * v + k]),
  });
}));

/** Every batch drawn on the wanted frame whose first vertex is one of ours. */
interface Drawn extends Spec { regs: number[][] }
const drawn: Drawn[] = [];
{
  let cur: { c?: number[][] } | null = null;
  for (const line of readFileSync(logPath, "latin1").split("\n")) {
    if (line.startsWith("B ")) {
      const m = line.match(/inputs=(\d+) indices=\d+ frame=(\d+)/);
      cur = m && +m[2] === wantFrame ? {} : null;
    } else if (cur) {
      if (line.startsWith("C ")) cur.c = line.slice(2).trim().split(" ").map((r) => r.split(",").map(Number));
      else if (line.startsWith("V 0 ") && cur.c) {
        const f = line.slice(4).trim().split(" ")[0].split(",").map(hexfloat);
        for (const sp of specs)
          if ([0, 1, 2].every((k) => Math.abs(f[k] - sp.v0[k]) < 1e-5)) {
            drawn.push({ ...sp, regs: cur.c! });
            break;
          }
        cur = null;
      }
    }
  }
}
console.log(`frame ${wantFrame}: ${drawn.length} of this skin's ${specs.length} batches drawn (${drawn.map((d) => `${d.tag}/${d.nodes.length}b`).join(" ")})`);
if (drawn.length < 2) { console.log("need at least two batches to cross-check"); process.exit(0); }

/** Shared bones between each pair, with the slot each batch puts them in. */
const pairs: { a: number; b: number; shared: [number, number, number][] }[] = [];
for (let a = 0; a < drawn.length; a++)
  for (let b = a + 1; b < drawn.length; b++) {
    const shared: [number, number, number][] = [];
    drawn[a].nodes.forEach((n, i) => {
      const j = drawn[b].nodes.indexOf(n);
      if (j >= 0) shared.push([n, i, j]);
    });
    if (shared.length) pairs.push({ a, b, shared });
  }
console.log(`${pairs.length} batch pairs share bones`);

const mat = (regs: number[][], start: number, slot: number) =>
  [0, 1, 2].flatMap((r) => regs[start + 3 * slot + r].slice(0, 4));
const gap = (x: number[], y: number[]) => {
  let w = 0;
  for (let i = 0; i < 12; i++) w = Math.max(w, Math.abs(x[i] - y[i]));
  return w;
};

const rows: { start: number; worst: number; shared: number }[] = [];
for (let start = 64; start <= 130; start++) {
  let worst = 0, shared = 0;
  for (const pr of pairs) {
    for (const [, i, j] of pr.shared) {
      if (start + 3 * i + 2 >= 192 || start + 3 * j + 2 >= 192) continue;
      worst = Math.max(worst, gap(mat(drawn[pr.a].regs, start, i), mat(drawn[pr.b].regs, start, j)));
      shared++;
    }
  }
  rows.push({ start, worst, shared });
}
rows.sort((x, y) => x.worst - y.worst);
console.log(`comparisons per offset: ${rows[0].shared}`);
console.log(`offsets by worst disagreement between batches on a shared bone:`);
for (const r of rows.slice(0, 6)) console.log(`  c[${r.start}]  worst ${r.worst.toExponential(3)}`);
const exact = rows.filter((r) => r.worst < 1e-4);
console.log(exact.length
  ? `EXACT: ${exact.map((r) => `c[${r.start}]`).join(" ")} - shared bones are identical there`
  : `no offset makes shared bones agree: the palette is not per-batch in bone order.`);
