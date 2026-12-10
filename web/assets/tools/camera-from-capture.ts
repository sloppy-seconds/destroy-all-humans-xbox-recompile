// The game's camera for each screenshot of a capture, for the viewer's ?match= mode
// (docs/formats/assets.md, "Camera"). Prints counts; writes <out>/<shot>.json and a
// copy of <shot>.png (keep <out> under game_files/: it is the game's image):
//
//   DAH_SHOT_DIR=<dir> DAH_SHOT_AT=130,160 DAH_GPU_INPUT_LOG=<dir>/inputs.txt \
//     DAH_GPU_INPUT_ALL=1 ... ./build/dah_recomp > <dir>/log 2>&1
//   node tools/camera-from-capture.ts <dir> <group dir> <out dir>
//
// The log's "[SHOT] <name> at flip <n>" ties an image to a frame (the one before the
// flip is used); inputs.txt has one "A <flip> <program> c28 .. c39 v <first vertex>"
// line per draw. The vertex programs put clip = c36..c39 x position (then divide by
// w and scale by c2, offset by c1, to the screen), so c36-c39 are projection x view x
// the draw's own placement. For a draw placed without rotation:
//   c36 = fx (right, r), c37 = fy (up, u), c39 = (forward, f), c39.w = depth,
// with (r, u, f) = view x (placement - eye): the axes are the ones most such draws
// share. A terrain draw's first vertex finds its piece on the disc (by position), the
// piece its placement, and so the eye: placement - (r right + u up + f forward). The
// eye is the mean over the frame's terrain draws; the spread is printed.

import { createReadStream, readFileSync, writeFileSync, copyFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { join } from "node:path";
import { openGroup } from "../src/node.ts";
import { T } from "../src/types.ts";
import { placements } from "../src/world.ts";
import { geometryBuffer, attributes } from "../src/geometry.ts";

const [cap, dir, out] = process.argv.slice(2);
if (!cap || !dir || !out) throw new Error("usage: camera-from-capture.ts <capture dir> <group dir> <out dir>");

// terrain vertex position -> its piece's placement
const g = openGroup(dir);
const at = new Map<number, readonly number[]>();
for (const p of placements(g)) at.set(p.name, p.position);
const key = (x: number, y: number, z: number) => `${Math.fround(x)},${Math.fround(y)},${Math.fround(z)}`;
const placedAt = new Map<string, readonly number[]>();
for (const te of g.ofType(T.terrain)) {
  const r = g.bytes(te);
  const ge = g.find(T.terrainGeometry, new DataView(r.buffer, r.byteOffset, r.byteLength).getUint32(r.length - 4, true));
  if (!ge || !at.has(te.name)) continue;
  const a = attributes(geometryBuffer(g, ge));
  for (let i = 0; i < a.position.length; i += 3) placedAt.set(key(a.position[i], a.position[i + 1], a.position[i + 2]), at.get(te.name)!);
}

const shots = [...readFileSync(join(cap, "log"), "utf8").matchAll(/\[SHOT\] (\S+) at flip (\d+)/g)].map((m) => ({ name: m[1], flip: +m[2] - 1 }));
const lines = new Map<number, string[][]>(shots.map((s) => [s.flip, []]));
for await (const line of createInterface({ input: createReadStream(join(cap, "inputs.txt")) })) {
  if (!line.startsWith("A ")) continue;
  const l = lines.get(+line.slice(2, line.indexOf(" ", 2)));
  if (l) l.push(line.split(" "));
}

// %a hex floats as printf writes them
const hexf = (s: string) => {
  const m = /^(-?)0x([01])\.?([0-9a-f]*)p([+-]\d+)$/.exec(s);
  if (!m) return parseFloat(s);
  const v = (parseInt(m[2]) + (m[3] ? parseInt(m[3], 16) / 16 ** m[3].length : 0)) * 2 ** +m[4];
  return m[1] ? -v : v;
};
const len = (a: number[]) => Math.hypot(a[0], a[1], a[2]);
const rows = (w: string[]) => w.slice(11, 15).map((s) => s.split(",").map(Number));
const axesOf = (c: number[][]) => {
  const fx = len(c[0]), fy = len(c[1]);
  return { right: c[0].slice(0, 3).map((x) => x / fx), up: c[1].slice(0, 3).map((x) => x / fy), forward: c[3].slice(0, 3), fx, fy };
};
const near = (a: number[], b: number[], e = 1e-4) => a.every((x, i) => Math.abs(x - b[i]) < e);

for (const s of shots) {
  const L = lines.get(s.flip)!;
  // candidate axes: a unit forward and a right perpendicular to up; the set most share
  const cand = new Map<string, number>();
  for (const w of L) {
    const a = axesOf(rows(w));
    if (Math.abs(len(a.forward) - 1) > 1e-3 || Math.abs(a.right.reduce((t, x, i) => t + x * a.up[i], 0)) > 1e-3) continue;
    const k = [...a.right, ...a.up, ...a.forward].map((x) => x.toFixed(4)).join(",");
    cand.set(k, (cand.get(k) ?? 0) + 1);
  }
  const best = [...cand].sort((a, b) => b[1] - a[1])[0];
  if (!best) { console.log(s.name, "no unrotated draw"); continue; }
  const ref = best[0].split(",").map(Number);
  let ax: ReturnType<typeof axesOf> | undefined;
  const eyes: number[][] = [];
  let unrotated = 0;
  for (const w of L) {
    const c = rows(w), a = axesOf(c);
    if (!near([...a.right, ...a.up, ...a.forward], ref, 1e-3)) continue;
    unrotated++; ax = a;
    const t = placedAt.get(key(...(w[w.indexOf("v") + 1].split(",").map(hexf) as [number, number, number])));
    if (!t) continue;
    const r = c[0][3] / a.fx, u = c[1][3] / a.fy, f = c[3][3];
    eyes.push([0, 1, 2].map((k) => t[k] - (a.right[k] * r + a.up[k] * u + a.forward[k] * f)));
  }
  if (!ax || !eyes.length) { console.log(s.name, "no terrain draw to place the eye"); continue; }
  const eye = [0, 1, 2].map((k) => eyes.reduce((t, e) => t + e[k], 0) / eyes.length);
  const spread = Math.max(...eyes.map((e) => Math.hypot(e[0] - eye[0], e[1] - eye[1], e[2] - eye[2])));
  writeFileSync(join(out, `${s.name}.json`), JSON.stringify({ eye, right: ax.right, up: ax.up, forward: ax.forward, fx: ax.fx, fy: ax.fy, image: `${s.name}.png` }));
  copyFileSync(join(cap, `${s.name}.png`), join(out, `${s.name}.png`));
  console.log(s.name, { flip: s.flip, draws: L.length, unrotated, terrainDraws: eyes.length, eyeSpread: +spread.toFixed(5),
    fovyDeg: +(2 * Math.atan(1 / ax.fy) * 180 / Math.PI).toFixed(2), aspect: +(ax.fy / ax.fx).toFixed(4) });
}
