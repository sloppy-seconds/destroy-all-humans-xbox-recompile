/**
 * Reproduce the game's uploaded bone palette from the traced pair events (issue 010).
 *
 * The ground truth is the NV2A batch capture (`DAH_GPU_INPUT_LOG`): at constant
 * register c[86], three float4 registers per bone, in the batch's own bone order
 * (proven pose-free by palette-align.ts). The input is the scene trace's Q lines:
 * every pair the game asserted, with its flip and the two clip names. Between two
 * asserts the channels run on their own - each assert restarts its clips (verified
 * clip_start 0x000CC780 zeroes the channel time), and a channel wraps at its end
 * (CC970's wrap path). So the pose at a captured frame is fully determined by the
 * trace: the last pair before the frame, plus elapsed flips / fps, plus the
 * start-offset float the Q line carries.
 *
 * The pair members write disjoint bone sets (docs/formats/assets.md "Bone palette"),
 * so each bone is posed by whichever channel owns its track and there is no blend
 * rule. Bones neither channel owns hold their rest local transform.
 *
 * Usage: npx tsx tools/palette-repro.ts <scene.txt> <inputs.txt> <group dir> <skin hex> <frame> [frame...] [--fps 30] [--lag 4]
 *
 * Reports, per captured frame: the active pair and predicted phase per channel, the
 * free-fit phase (what the palette says the phase *is*), and the worst-element error
 * of the composed palette against the game's. A true match is ~1e-3; the known floor
 * is the 2.0e-3 second-pose-source residual (issue 008).
 */
import { readFileSync } from "node:fs";
import { openGroup } from "../src/node.ts";
import { Pointers } from "../src/reloc.ts";
import { T } from "../src/types.ts";
import { skinSections } from "../src/skin.ts";
import { hierarchy, poses, trs, type Mat4 } from "../src/objects.ts";
import { clips, samplePos, sampleRot, type Clip } from "../src/anim.ts";

const argv = process.argv.slice(2);
const flag = (name: string, dflt: string) => {
  const i = argv.indexOf(name);
  if (i < 0) return dflt;
  const v = argv[i + 1];
  argv.splice(i, 2);
  return v;
};
const fps = Number(flag("--fps", "30"));
const lag = Number(flag("--lag", "4")); // keys: the channel time starts ~2 flips after the assert flip
const [tracePath, logPath, groupDir, skinHex, ...frameArgs] = argv;
const wantFrames = frameArgs.map(Number).filter((f) => !Number.isNaN(f));
if (!tracePath || !logPath || !groupDir || !skinHex || !wantFrames.length)
  throw new Error("usage: palette-repro.ts <scene.txt> <inputs.txt> <group dir> <skin hex> <frame>... [--fps 30] [--lag 4]");

const g = openGroup(groupDir);
const p = new Pointers(g);
const skin = g.dir.entries.find((e) => e.type === T.skin && e.name === parseInt(skinHex, 16))!;
if (!skin) throw new Error(`skin ${skinHex} not in group`);
const secs = skinSections(g, p, skin)!;
const nodes = hierarchy(g, p, skin)!;
const rest = poses(nodes);
const allClips = clips(g, p, skin);
const clipByName = new Map(allClips.map((c) => [c.name, c]));

/* ---- the trace: the player's pair asserts -------------------------------------- */
/* Q <flip> r <ret> x <animator> d <ch0 name> a <ch1 name> <ch0> <ch1> <f?> <f?> ...
   Field order from src/dah_scene_trace.c dah_scene_trace_pair: d is edx (the first
   clip name), then stack args from sp+4. The pair starter passes both names through,
   so a[0] is the second name and a[1], a[2] repeat them. */
interface Assert { flip: number; anim: number; ch: [number, number]; f: number[] }
const asserts: Assert[] = [];
for (const line of readFileSync(tracePath, "latin1").split("\n")) {
  if (!line.startsWith("Q ")) continue;
  const w = line.trim().split(/\s+/);
  const flip = +w[1];
  const ai = w.indexOf("a");
  if (ai < 0) continue;
  const ch0 = parseInt(w[ai - 1], 16), ch1 = parseInt(w[ai + 1], 16);
  if (!clipByName.has(ch0) || !clipByName.has(ch1)) continue; // not this skin's pair
  asserts.push({
    flip, anim: parseInt(w[5], 16), ch: [ch0, ch1],
    f: w.slice(ai + 4, ai + 8).map((x) => f32(x)),
  });
}
asserts.sort((a, b) => a.flip - b.flip);
function f32(hex: string): number {
  const buf = new DataView(new ArrayBuffer(4));
  buf.setUint32(0, parseInt(hex, 16));
  return buf.getFloat32(0);
}

/* ---- the capture: the skin's batches and their palettes at the wanted frames ---- */
function hexfloat(s: string): number {
  const m = /^(-?)0x([01])\.([0-9a-f]+)p([+-]?\d+)$/.exec(s);
  if (!m) return NaN;
  const frac = parseInt(m[3], 16) / Math.pow(16, m[3].length);
  return (m[1] === "-" ? -1 : 1) * (+m[2] + frac) * Math.pow(2, +m[4]);
}
interface Spec { v0: number[]; boneNodes: number[]; slots: number[] }
const specs: Spec[] = [];
secs.forEach((s) => s.batches.forEach((b) => {
  const v = b.vertexStart;
  specs.push({ v0: [0, 1, 2].map((k) => s.position[3 * v + k]), boneNodes: b.bones.map(([n]) => n), slots: b.bones.map(([, sl]) => sl) });
}));
/** the skin's biggest-bone-count batch per wanted frame: its palette and bone order */
const captured = new Map<number, { regs: number[][]; boneNodes: number[]; slots: number[] }>();
{
  let cur: { frame: number; c?: number[][] } | null = null;
  for (const line of readFileSync(logPath, "latin1").split("\n")) {
    if (line.startsWith("B ")) {
      const m = line.match(/inputs=(\d+).*frame=(\d+)/);
      cur = m && wantFrames.includes(+m[2]) ? { frame: +m[2] } : null;
    } else if (cur) {
      if (line.startsWith("C ")) cur.c = line.slice(2).trim().split(" ").map((r) => r.split(",").map(Number));
      else if (line.startsWith("V 0 ") && cur.c) {
        const f = line.slice(4).trim().split(" ")[0].split(",").map(hexfloat);
        const spec = specs.find((sp) => [0, 1, 2].every((k) => Math.abs(f[k] - sp.v0[k]) < 1e-5));
        const best = captured.get(cur.frame);
        if (spec && (!best || spec.boneNodes.length > best.boneNodes.length))
          captured.set(cur.frame, { regs: cur.c, boneNodes: spec.boneNodes, slots: spec.slots });
        cur = null;
      }
    }
  }
}

/* ---- composition: the verified convention --------------------------------------- */
const mul = (a: Mat4, b: Mat4): Mat4 => {
  const o = new Array<number>(16).fill(0);
  for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) for (let k = 0; k < 4; k++) o[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
  return o;
};
const inverseRigid = (m: Mat4): Mat4 => {
  /* The game's stored inverse (bone record +0x90) is the plain transpose inverse,
   * with NO scale correction - verified bit-exact against the runtime record
   * (4.9e-6) for a bone whose rest scale is 0.99853. Dividing by s^2 here was
   * issue 008's "second pose source": a ~0.65 deg residual on every bone with
   * rest scale != 1. */
  const t = [m[3], m[7], m[11]], o = new Array<number>(16).fill(0);
  for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) o[r * 4 + c] = m[c * 4 + r];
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
/* the batch's bone entries are indices into `nodes` (palette-channels' convention:
 * nodes[boneNodes[i]]), and clip tracks key on the node's name. */

/** local track of `node` in `clip`, if any */
function trackOf(clip: Clip | null, node: number) {
  if (!clip) return null;
  return clip.tracks.find((t) => t.node === node) ?? null;
}
/** the node's own scale from its local matrix: det of the 3x3 is s^3 (trs scales
 * every rotation column by s), so cbrt(det) recovers the signed scale - the mirror
 * of a mirrored bone included. local[12] is translation x, NOT scale. */
function scaleOf(m: Mat4): number {
  const det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
  return Math.cbrt(det);
}
/** world pose of every node with both channels sampled at their own frames */
function worldAt(a: Clip | null, fa: number, b: Clip | null, fb: number): Mat4[] {
  const locals = nodes.map((n) => {
    const ta = trackOf(a, n.name), tb = trackOf(b, n.name);
    const t = ta ?? tb;
    const m = n.local;
    if (!t) return m;
    const frame = t === ta ? fa : fb;
    const pos = t.pos.length ? samplePos(t.pos, frame) : [m[3], m[7], m[11]];
    if (!t.rot.length) {
      const o = m.slice() as Mat4;
      o[3] = pos[0]; o[7] = pos[1]; o[11] = pos[2];
      return o;
    }
    return trs(pos, sampleRot(t.rot, frame), Math.sign(scaleOf(m)));
  });
  const out = new Array<Mat4>(nodes.length);
  const go = (i: number, d: number): Mat4 =>
    (out[i] ??= parentOf[i] < 0 || d > 64 ? locals[i] : mul(go(parentOf[i], d + 1), locals[i]));
  nodes.forEach((_, i) => go(i, 0));
  return out;
}
const elem = (m: Mat4, r: number, c: number) => m[r * 4 + c];
const close = (a: Mat4, b: Mat4) => {
  let w = 0;
  for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) w = Math.max(w, Math.abs(elem(a, r, c) - elem(b, r, c)));
  return w;
};
const P0 = 86;
function gamePalette(regs: number[][], boneNodes: number[]): Mat4[] {
  return boneNodes.map((_, i) =>
    [...regs[P0 + 3 * i].slice(0, 4), ...regs[P0 + 3 * i + 1].slice(0, 4),
     ...regs[P0 + 3 * i + 2].slice(0, 4), 0, 0, 0, 1].slice(0, 16) as Mat4);
}
/** worst element of composed-palette vs game palette; `skip` = slots in neither
 * clip (the second pose source, issue 008) - reported separately */
function worst(a: Clip | null, fa: number, b: Clip | null, fb: number, game: Mat4[], boneNodes: number[], skip: Set<number>): { all: number; tracked: number } {
  const w = worldAt(a, fa, b, fb);
  let all = 0, tracked = 0;
  boneNodes.forEach((n, i) => {
    const e = close(mul(w[n], restInv[n]), game[i]);
    all = Math.max(all, e);
    if (!skip.has(i)) tracked = Math.max(tracked, e);
  });
  return { all, tracked };
}
/** free-fit one channel's frame on the slots only it animates (palette-channels' fit) */
function fitPhase(clip: Clip, other: Clip | null, game: Mat4[], boneNodes: number[]): { e: number; f: number } {
  const own = (c: Clip | null, name: number) => !!c?.tracks.some((t) => t.node === name);
  const slots = boneNodes
    .map((n, i) => [n, i] as const)
    .filter(([n]) => own(clip, nodes[n].name) && !own(other, nodes[n].name));
  const last = (clip.duration || 1) * 60;
  let best = { e: Infinity, f: 0 };
  for (let s = 0; s <= 600; s++) {
    const f = (s / 600) * last;
    const w = worldAt(clip, f, other, 0);
    let e = 0;
    for (const [n, i] of slots) e = Math.max(e, close(mul(w[n], restInv[n]), game[i]));
    if (e < best.e) best = { e, f };
  }
  return best;
}

/* ---- report --------------------------------------------------------------------- */
console.log(`trace: ${asserts.length} pair asserts on skin ${skinHex}; fps ${fps}; lag ${lag} keys`);
for (const frame of wantFrames) {
  const cap = captured.get(frame);
  if (!cap) { console.log(`frame ${frame}: batch not captured`); continue; }
  const before = asserts.filter((a) => a.flip <= frame);
  const act = before[before.length - 1];
  if (!act) { console.log(`frame ${frame}: no pair asserted before it`); continue; }
  const A = clipByName.get(act.ch[0])!, B = clipByName.get(act.ch[1])!;
  const game = gamePalette(cap.regs, cap.boneNodes);
  const dt = (frame - act.flip) / fps;
  /* the validated phase model (2-D palette fit, issue 010): the sampled phase is
   * elapsed time minus a ~4 key startup lag; the Q/N floats prime the sampler's
   * key cursors (CC410) and do NOT offset the pose */
  const fa = ((dt * 60 - lag) % (A.duration * 60) + A.duration * 60) % (A.duration * 60);
  const fb = ((dt * 60 - lag) % (B.duration * 60) + B.duration * 60) % (B.duration * 60);
  const untracked = new Set<number>();
  cap.boneNodes.forEach((n, i) => {
    if (!A.tracks.some((t) => t.node === nodes[n].name) && !B.tracks.some((t) => t.node === nodes[n].name)) untracked.add(i);
  });
  if (process.env.DUMP) {
    const I16 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1] as Mat4;
    console.log(`  slots: ${cap.boneNodes.length}, slot==index: ${cap.slots.every((s, i) => s === i)}`);
    const ex = process.env.SLOT !== undefined ? Number(process.env.SLOT)
      : cap.boneNodes.findIndex((n) => A.tracks.some((t) => t.node === nodes[n].name) && !B.tracks.some((t) => t.node === nodes[n].name));
    if (ex >= 0) {
      const n = cap.boneNodes[ex];
      const show = (t: string, m: Mat4) => console.log(`   ${t}: ` + [0, 1, 2].map((r) => m.slice(r * 4, r * 4 + 4).map((x) => x.toFixed(3).padStart(8)).join(" ")).join(" | "));
      const w = worldAt(A, fa, B, fb);
      show("game", game[ex]);
      show("ours", mul(w[n], restInv[n]));
      show("pose", w[n]);
      show("rest", rest[n]);
      show("restInv", restInv[n]);
      show("inv*pose", mul(restInv[n], w[n]));
      show("game*rest", mul(game[ex], rest[n]));
      const p = mul(w[n], restInv[n]);
      show("ours^T", [p[0], p[4], p[8], p[12], p[1], p[5], p[9], p[13], p[2], p[6], p[10], p[14], 0, 0, 0, 1] as Mat4);
      void I16;
    }
  }
  const pred = worst(A, fa, B, fb, game, cap.boneNodes, untracked);
  const fitA = fitPhase(A, B, game, cap.boneNodes), fitB = fitPhase(B, A, game, cap.boneNodes);
  const composed = worst(A, fitA.f, B, fitB.f, game, cap.boneNodes, untracked);
  console.log(`frame ${frame}: pair ${act.ch[0].toString(16)}+${act.ch[1].toString(16)} ` +
    `asserted ${frame - act.flip} flips ago (${dt.toFixed(2)} s), floats ${act.f.map((x) => x.toFixed(2)).join(" ")}, untracked ${untracked.size}`);
  console.log(`  predicted phase ch0 ${fa.toFixed(1)} ch1 ${fb.toFixed(1)} keys -> worst ${pred.all.toFixed(4)} (tracked-only ${pred.tracked.toFixed(4)})`);
  console.log(`  free-fit        ch0 ${fitA.f.toFixed(1)} (err ${fitA.e.toFixed(4)}) ch1 ${fitB.f.toFixed(1)} (err ${fitB.e.toFixed(4)})`);
  console.log(`  composed at free-fit phases -> worst ${composed.all.toFixed(4)} (tracked-only ${composed.tracked.toFixed(4)})`);
  if (process.argv.includes("--outliers")) {
    /* per-bone anatomy: key counts and, for static (single-key) tracks, the axis/angle
     * between the game's local rotation and the clip key — the second-pose-source
     * signature (issue 008). Mirror bones (det rest < 0) are skipped: a rotation
     * quaternion is not defined for them. */
    const w = worldAt(A, fa, B, fb);
    const qm = (p: number[], q: number[]) => [p[3] * q[0] + p[0] * q[3] + p[1] * q[2] - p[2] * q[1], p[3] * q[1] + p[1] * q[3] + p[2] * q[0] - p[0] * q[2], p[3] * q[2] + p[2] * q[3] + p[0] * q[1] - p[1] * q[0], p[3] * q[3] - p[0] * q[0] - p[1] * q[1] - p[2] * q[2]];
    const rows = cap.boneNodes.map((n, i) => {
      const NAME = nodes[n].name;
      const ta = A.tracks.find((x) => x.node === NAME), tb = B.tracks.find((x) => x.node === NAME);
      const t = ta ?? tb;
      const e = close(mul(w[n], restInv[n]), game[i]);
      let off = "";
      if (t && t.rot.length === 1 && scaleOf(rest[n]) > 0) {
        const qk = sampleRot(t.rot, t === ta ? fa : fb);
        const wg = mul(game[i], rest[n]);
        const lg = parentOf[n] >= 0 ? mul(inverseRigid(w[parentOf[n]]), wg) : wg;
        const tr = lg[0] + lg[5] + lg[10];
        if (tr > 0) {
          const s = Math.sqrt(tr + 1) * 2;
          const qg = [(lg[9] - lg[6]) / s, (lg[2] - lg[8]) / s, (lg[4] - lg[1]) / s, 0.25 * s];
          const l = Math.hypot(...qg); const qn = qg.map((x) => x / l);
          const kl = Math.hypot(...qk); const kn = qk.map((x) => x / kl);
          const qo = qm(qn, [-kn[0], -kn[1], -kn[2], kn[3]]);
          const ol = Math.hypot(...qo);
          const ang = 2 * Math.acos(Math.min(1, Math.abs(qo[3] / ol))) * 180 / Math.PI;
          off = ` off ${ang.toFixed(2)}deg`;
        }
      }
      return { i, NAME, keys: t ? `${t.pos.length}p/${t.rot.length}r` : "none", e, off };
    });
    for (const r of rows.sort((x, y) => y.e - x.e).slice(0, 6))
      console.log(`  slot ${r.i} ${r.NAME.toString(16)} keys ${r.keys} err ${r.e.toFixed(4)}${r.off}`);
  }
}
