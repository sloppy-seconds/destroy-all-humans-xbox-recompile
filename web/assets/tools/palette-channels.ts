/**
 * Fit the game's bone palette from the two channels the trace shows playing.
 *
 * The trace shows this skin's controller starting clips on channels 0 and 1 in pairs,
 * so a single clip cannot reproduce the pose - which is what the single-clip search
 * found. But a bone only one of the two channels animates is posed by that channel
 * alone, whatever the blend rule between channels is. So fit each channel's phase on
 * the bones exclusive to it: no invented blending, and a match there confirms the bind
 * convention, the palette offset, the clip decode and the sampler together.
 *
 * Usage: npx tsx tools/palette-channels.ts <INPUT_LOG> <group dir> <skin hex> <verts> <ch0 clip hex> <ch1 clip hex> [palette start] [frame]
 */
import { readFileSync } from "node:fs";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { skinSections } from "../src/skin.ts";
import { hierarchy, poses, trs, type Mat4 } from "../src/objects.ts";
import { clips, samplePos, sampleRot, type Clip } from "../src/anim.ts";

const [logPath, groupDir, skinHex, wantArg, ch0hex, ch1hex, startArg, frameArg] = process.argv.slice(2);
const wantFrame = frameArg === undefined ? null : Number(frameArg);
const want = Number(wantArg);
const g = openGroup(groupDir);
const p = new Pointers(g);
const skin = g.dir.entries.find((e) => e.type === 0x7c6ff505 && e.name === parseInt(skinHex, 16))!;
const secs = skinSections(g, p, skin)!;
const nodes = hierarchy(g, p, skin)!;
const rest = poses(nodes);
const allClips = clips(g, p, skin);

function hexfloat(s: string): number {
  const m = /^(-?)0x([01])\.([0-9a-f]+)p([+-]?\d+)$/.exec(s);
  if (!m) return NaN;
  const frac = parseInt(m[3], 16) / Math.pow(16, m[3].length);
  return (m[1] === "-" ? -1 : 1) * (+m[2] + frac) * Math.pow(2, +m[4]);
}
let v0: number[] = [], boneNodes: number[] = [];
secs.forEach((s, si) => s.batches.forEach((b, bi) => {
  if (b.vertexCount !== want) return;
  const v = b.vertexStart;
  v0 = [0, 1, 2].map((k) => s.position[3 * v + k]);
  boneNodes = b.bones.map(([n]) => n);
}));

let regs: number[][] | null = null;
{
  let cur: { c?: number[][] } | null = null;
  for (const line of readFileSync(logPath, "latin1").split("\n")) {
    if (line.startsWith("B ")) {
      const m = line.match(/inputs=(\d+).*frame=(\d+)/);
      cur = m && +m[1] === want && (wantFrame === null || +m[2] === wantFrame) ? {} : null;
    } else if (cur) {
      if (line.startsWith("C ")) cur.c = line.slice(2).trim().split(" ").map((r) => r.split(",").map(Number));
      else if (line.startsWith("V 0 ") && cur.c) {
        const f = line.slice(4).trim().split(" ")[0].split(",").map(hexfloat);
        if ([0, 1, 2].every((k) => Math.abs(f[k] - v0[k]) < 1e-5)) { regs = cur.c; break; }
        cur = null;
      }
    }
  }
}
if (!regs) throw new Error(`batch not found by first vertex${wantFrame ? ` at frame ${wantFrame}` : ""}`);

const mul = (a: Mat4, b: Mat4): Mat4 => {
  const o = new Array<number>(16).fill(0);
  for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) for (let k = 0; k < 4; k++) o[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
  return o;
};
const inverseRigid = (m: Mat4): Mat4 => {
  /* A uniform-scale rigid transform: A = sR, so A^-1 = A^T / |row0|^2. Ignoring s
   * leaves a residual of a few thousandths on a hierarchy that scales its bones, and
   * that is enough to make every palette comparison meaningless. */
  const s2 = m[0] * m[0] + m[1] * m[1] + m[2] * m[2] || 1;
  const t = [m[3], m[7], m[11]], o = new Array<number>(16).fill(0);
  for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) o[r * 4 + c] = m[c * 4 + r] / s2;
  o[3] = -(o[0] * t[0] + o[1] * t[1] + o[2] * t[2]);
  o[7] = -(o[4] * t[0] + o[5] * t[1] + o[6] * t[2]);
  o[11] = -(o[8] * t[0] + o[9] * t[1] + o[10] * t[2]);
  o[15] = 1;
  return o;
};
const parentOf = nodes.map((n) => {
  const i = nodes.findIndex((x) => x.name === n.parent);
  return n.parent && i >= 0 && i !== nodes.indexOf(n) ? i : -1;
});
const restInv = rest.map(inverseRigid);
/** World pose of every node at this clip/frame, plus each node's rest inverse. */
function worldAt(clip: Clip | null, frame: number): Mat4[] {
  const byNode = new Map<number, NonNullable<typeof clip>["tracks"][number]>();
  if (clip) for (const t of clip.tracks) byNode.set(t.node, t);
  const locals = nodes.map((n) => {
    const t = byNode.get(n.name);
    if (!t) return n.local;
    const pos = t.pos.length ? samplePos(t.pos, frame) : [n.local[3], n.local[7], n.local[11]];
    const rot = t.rot.length ? sampleRot(t.rot, frame) : [0, 0, 0, 1];
    /* scale is baked into local by trs(pos, quat, scale) with -1 mirroring, so it is
     * cbrt(det(3x3)) - local[12] is translation x, and using its sign turns every
     * bone with negative x into a reflection (palette-repro.ts, 2026-12-16). */
    const d = n.local[0] * (n.local[5] * n.local[10] - n.local[6] * n.local[9]) - n.local[1] * (n.local[4] * n.local[10] - n.local[6] * n.local[8]) + n.local[2] * (n.local[4] * n.local[9] - n.local[5] * n.local[8]);
    return trs(pos, rot, Math.cbrt(d));
  });
  const out = new Array<Mat4>(nodes.length);
  const go = (i: number, d: number): Mat4 =>
    (out[i] ??= parentOf[i] < 0 || d > 64 ? locals[i] : mul(go(parentOf[i], d + 1), locals[i]));
  nodes.forEach((_, i) => go(i, 0));
  return out;
}
function paletteAt(clip: Clip | null, frame: number, conv = 0): Mat4[] {
  const w = worldAt(clip, frame);
  const f = CONVS[conv][1];
  return boneNodes.map((n) => f(w[n], restInv[n]));
}
const elem = (m: Mat4, r: number, c: number) => m[r * 4 + c];
const close = (a: Mat4, b: Mat4) => {
  let w = 0;
  for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) w = Math.max(w, Math.abs(elem(a, r, c) - elem(b, r, c)));
  return w;
};

const P0 = startArg === undefined ? 86 : Number(startArg);
const game: Mat4[] = [];
for (let i = 0; i < boneNodes.length; i++)
  game.push([
    ...regs[P0 + 3 * i].slice(0, 4), ...regs[P0 + 3 * i + 1].slice(0, 4),
    ...regs[P0 + 3 * i + 2].slice(0, 4), 0, 0, 0, 1,
  ].slice(0, 16) as Mat4);

/** The three ways the engine could store a bone's relative transform. */
const transpose = (m: Mat4): Mat4 =>
  [m[0], m[4], m[8], m[12], m[1], m[5], m[9], m[13], m[2], m[6], m[10], m[14], 0, 0, 0, 1] as Mat4;
const CONVS: [string, (p: Mat4, r: Mat4) => Mat4][] = [
  ["pose * inv(rest)", (p, r) => mul(p, r)],
  ["inv(rest) * pose", (p, r) => mul(r, p)],
  ["(pose * inv(rest))^T", (p, r) => transpose(mul(p, r))],
];

const A = allClips.find((c) => c.name === parseInt(ch0hex, 16));
const B = allClips.find((c) => c.name === parseInt(ch1hex, 16));
if (!A || !B) throw new Error(`clip ${A ? "" : ch0hex}${B ? "" : ch1hex} not on this skin`);
const animA = new Set(A.tracks.map((t) => t.node));
const animB = new Set(B.tracks.map((t) => t.node));
const slot = (i: number) => nodes[boneNodes[i]].name;
const onlyA = boneNodes.map((_, i) => i).filter((i) => animA.has(slot(i)) && !animB.has(slot(i)));
const onlyB = boneNodes.map((_, i) => i).filter((i) => animB.has(slot(i)) && !animA.has(slot(i)));
const both = boneNodes.map((_, i) => i).filter((i) => animA.has(slot(i)) && animB.has(slot(i)));
const neither = boneNodes.map((_, i) => i).filter((i) => !animA.has(slot(i)) && !animB.has(slot(i)));
console.log(`channels: ${ch0hex} (dur ${A.duration}) and ${ch1hex} (dur ${B.duration}); slots: only-ch0 ${onlyA.length}, only-ch1 ${onlyB.length}, both ${both.length}, neither ${neither.length}`);

const fit = (clip: Clip, idx: number[], conv: number) => {
  /* `duration` is seconds; key frames are 1/60 s. Sampling 0..duration touches the
   * first key of a tenth-of-a-second clip and nothing else, which makes the fit look
   * flat in phase - it is not flat, it was never moving. */
  const last = (clip.duration || 1) * 60;
  let best = { e: Infinity, f: 0 };
  for (let s = 0; s <= 300; s++) {
    const f = (s / 300) * last;
    const pal = paletteAt(clip, f, conv);
    let e = 0;
    for (const i of idx) e = Math.max(e, close(pal[i], game[i]));
    if (e < best.e) best = { e, f };
  }
  return best;
};
for (let cv = 0; cv < CONVS.length; cv++) {
  const a = onlyA.length ? fit(A, onlyA, cv) : null;
  const b = onlyB.length ? fit(B, onlyB, cv) : null;
  console.log(`  [${CONVS[cv][0]}] ch0 ${a ? `${a.e.toFixed(4)} @key ${a.f.toFixed(2)}` : "-"}  ch1 ${b ? `${b.e.toFixed(4)} @key ${b.f.toFixed(2)}` : "-"}`);
}
{
  const restPal = paletteAt(null, 0);
  const I16 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1] as Mat4;
  const d = (x: Mat4[], y: (m: Mat4) => Mat4) => x.reduce((m, v, i) => Math.max(m, close(v, y(game[i]))), 0);
  void restPal;
  console.log(`  self-test: worst |our rest palette - identity| = ${boneNodes.reduce((m, n) => Math.max(m, close(restPal[boneNodes.indexOf(n)], I16)), 0).toExponential(2)}`);
  /* Which convention is the palette? Compare it, per slot, against the candidates. */
  const per = (name: string, f: (n: number) => Mat4) => {
    const ds = boneNodes.map((n, i) => close(game[i], f(n)));
    console.log(`  |game - ${name}|: min ${Math.min(...ds).toFixed(4)} median ${ds.slice().sort((a, b) => a - b)[ds.length >> 1].toFixed(4)} max ${Math.max(...ds).toFixed(4)}`);
  };
  per("rest world", (n) => rest[n]);
  per("identity", () => I16);
  per("rest transposed", (n) => {
    const m = rest[n];
    return [m[0], m[4], m[8], m[12], m[1], m[5], m[9], m[13], m[2], m[6], m[10], m[14], 0, 0, 0, 1] as Mat4;
  });
}
