// The jetpack prop (issues/041), from shadow-verified readable C:
//
//   thrustBand / ThrustBand  - movement_thrust_band_update 0x0004F5C0
//                              (src/readable/movement_states.c)
//   attachFollow             - attach_follow_node 0x001095C0 (src/readable/attach.c)
//   mat3ToQuat               - mat3_to_quat 0x000D5710 (src/readable/vecmath.c)
//
// The state machine, the supply it reads (+0xE4) and the controller's move that feeds
// it are ported too, in jetpackMovement.ts (0x0004F7D0..0x000505E0, 0x0004FC30,
// 0x00054680), and checked against the game composed: tools/jetpack-replay.ts
// --composed. They run on recorded game inputs (jetpackSession.ts, the jetpack.html
// page), not on the page's fitted body. The owner's steering and per-frame update are
// ported too (OWNER_ROUTINES), but they produce a velocity: the position is the physics
// library's step (issue 042), so nothing on the page may drive them from its fitted body
// phases yet.

/** A 4x4 matrix as the game stores it: 16 floats, rows, translation in the fourth row
 *  (row-vector convention: a point is transformed as p * M). */
export type GameMatrix = readonly number[];

const f = Math.fround;

// ---- 0x0004F5C0 ----

/** The clip each thrust band starts on channel 3 of the jetpack's instance. */
export const THRUST_BAND_CLIPS = [0x1797e7e6, 0x86cda2da, 0x57341ae9, 0x023642aa] as const;
export const THRUST_CHANNEL = 3;

/** The band the supply falls in: 0 below 0.25, 1 to 0.5, 2 to 0.75, 3 above; NaN is 0. */
export function thrustBand(supply: number): 0 | 1 | 2 | 3 {
  if (supply < 0.25) return 0;
  if (supply <= 0.5) return 1;
  if (supply <= 0.75) return 2;
  if (supply > 0.75) return 3;
  return 0;
}

/** The movement object's +0x110: the last band a clip was started for (the constructor
 *  0x00050690 zeroes it). */
export class ThrustBand {
  band = 0;
  /** One call of 0x0004F5C0: the clip to start on channel 3, or null. Band 3 starts its
   *  clip on every call, so at full thrust the clip restarts each frame. */
  update(supply: number): number | null {
    const b = thrustBand(supply);
    if (b === this.band && b !== 3) return null;
    this.band = b;
    return THRUST_BAND_CLIPS[b];
  }
}

// ---- 0x000D5710 ----

/** A rotation matrix's upper 3x3 (rows) to a quaternion (x, y, z, w). */
export function mat3ToQuat(m: GameMatrix): [number, number, number, number] {
  const M = (r: number, c: number) => m[r * 4 + c];
  const trace = f(f(M(1, 1) + M(0, 0)) + M(2, 2));
  if (trace > 0) {
    const s = Math.sqrt(f(trace + 1)), r = f(0.5 / f(s));
    return [f(f(M(1, 2) - M(2, 1)) * r), f(f(M(2, 0) - M(0, 2)) * r), f(f(M(0, 1) - M(1, 0)) * r), f(s * 0.5)];
  }
  const next = [1, 2, 0];
  let i = 0;
  if (M(1, 1) > M(0, 0)) i = 1;
  if (M(2, 2) > M(i, i)) i = 2;
  const j = next[i], k = next[j];
  const s = Math.sqrt(f(f(f(M(i, i) - M(j, j)) - M(k, k)) + 1));
  const sf = f(s), r = sf === 0 ? sf : f(0.5 / sf);
  const q = [0, 0, 0];
  q[i] = f(s * 0.5);
  q[j] = f(f(M(j, i) + M(i, j)) * r);
  q[k] = f(f(M(k, i) + M(i, k)) * r);
  return [q[0], q[1], q[2], f(f(M(j, k) - M(k, j)) * r)];
}

// ---- 0x001095C0 ----

/** out = a * b, rows (0x000D6480, the library multiply). */
export function matMul(a: GameMatrix, b: GameMatrix): number[] {
  const o = new Array<number>(16).fill(0);
  for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) {
    let s = 0;
    for (let k = 0; k < 4; k++) s += a[r * 4 + k] * b[k * 4 + c];
    o[r * 4 + c] = f(s);
  }
  return o;
}

export interface PropTransform {
  readonly position: [number, number, number];
  readonly scale: number;
  readonly quat: [number, number, number, number];
}

/**
 * Where an attached prop goes: `node` is the node record's matrix (+0x50), relative
 * to the root unless `node === root`; `root` is the root's, in the world. The prop
 * takes the translation row, a uniform scale - the first row's length - and the
 * rotation. The jetpack hangs on Crypto's node 0x3B3D89AF (0x000585A0).
 */
export function attachFollow(node: GameMatrix, root: GameMatrix): PropTransform {
  const composed = node !== root;
  const m = composed ? matMul(node, root) : root;
  const x2 = m[0] * m[0], y2 = m[1] * m[1], z2 = m[2] * m[2];
  const sum = f(composed ? (z2 + y2) + x2 : (x2 + y2) + z2);
  return { position: [m[12], m[13], m[14]], scale: f(Math.sqrt(sum)), quat: mat3ToQuat(m) };
}
