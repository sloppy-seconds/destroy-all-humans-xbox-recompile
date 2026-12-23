// Skeletal animation clips (docs/formats/assets.md, "Animation"). A skin's +0xC4 is a
// hash table: a mask, then (name, clip) pairs. A clip, pointers relocated:
//
//   +0x04 tracks, +0x08 their count; +0x0C 80-byte texture-anim items (material
//   animation, 0x0CEB80; not read here), +0x10 their count;
//   +0x30 duration in seconds. Key times are frames at 60 Hz (u16).
//
// A track, 36 bytes: the node's name; +0x04 position keys, +0x08 count; +0x0C rotation
// keys, +0x10 count; +0x14..+0x20 two more (pointer, count) channels, not read.
//
//   position key, 20 bytes: frame, then value, in-tangent, out-tangent, each three
//     int16 x 0.001; between keys a cubic Hermite (0x0CD0B0);
//   rotation key, 8 bytes: frame, then a quaternion (x y z w) as four 12-bit signed
//     values x 0.0005 packed in six bytes (0x0CCFF0); between keys a slerp (0x0D5B00).
//
// The values are the node's local transform, replacing its rest pose.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Pointers } from "./reloc.ts";

export interface PosKey { readonly frame: number; readonly p: number[]; readonly tin: number[]; readonly tout: number[] }
export interface RotKey { readonly frame: number; readonly q: number[] }
export interface Track { readonly node: number; readonly pos: PosKey[]; readonly rot: RotKey[] }
export interface Clip {
  readonly name: number; readonly duration: number; readonly tracks: Track[];
  /** clip +0x2C bit 1: wraps at its end (channel_resample 0x000CC970), else plays once */
  readonly loops: boolean;
}

const view = (g: Group, block: number) => { const b = g.block(block); return new DataView(b.buffer, b.byteOffset, b.byteLength); };
const s12 = (v: number) => ((v & 0xfff) << 20) >> 20;

/** Four 12-bit signed values in six bytes, as the game unpacks them (0x0CCFF0). */
export function unpackQuat(a: number, b: number, c: number): number[] {
  const y = (a >>> 12) | ((b >>> 12) << 4) | ((c >>> 12) << 8);
  return [s12(a), s12(y), s12(b), s12(c)].map((v) => v * 0.0005);
}

/** A skin's clips: the table at its +0xC4. */
export function clips(g: Group, p: Pointers, skin: Entry): Clip[] {
  const t = p.at(skin.block, skin.offset + 0xc4);
  return t ? clipTable(g, p, t) : [];
}

/** The clips of a clip table at `t` - a skin's +0xC4, or an `animation` record a Lod
 *  names at +0xE4 (the Lod load 0x0F2F10 files that record the same way, 0x0CE770). */
export function clipTable(g: Group, p: Pointers, t: { block: number; offset: number }): Clip[] {
  const tv = view(g, t.block);
  const mask = tv.getUint32(t.offset, true);
  if (mask > 0xffff) return [];
  const out: Clip[] = [];
  for (let i = 0; i <= mask; i++) {
    const c = p.at(t.block, t.offset + 8 + 8 * i);
    if (!c) continue;
    const cv = view(g, c.block);
    const tl = p.at(c.block, c.offset + 4), nt = cv.getUint32(c.offset + 8, true);
    if (!tl || nt > 512) continue;
    const lv = view(g, tl.block);
    const tracks: Track[] = [];
    for (let k = 0; k < nt; k++) {
      const o = tl.offset + 36 * k;
      const pos: PosKey[] = [], rot: RotKey[] = [];
      const pp = p.at(tl.block, o + 4), pn = lv.getUint32(o + 8, true);
      if (pp && pn < 4096) {
        const v = view(g, pp.block);
        for (let j = 0; j < pn; j++) {
          const ko = pp.offset + 20 * j, s = (x: number) => v.getInt16(ko + x, true) * 0.001;
          pos.push({ frame: v.getInt16(ko, true), p: [s(2), s(4), s(6)], tin: [s(8), s(10), s(12)], tout: [s(14), s(16), s(18)] });
        }
      }
      const rp = p.at(tl.block, o + 0xc), rn = lv.getUint32(o + 0x10, true);
      if (rp && rn < 4096) {
        const v = view(g, rp.block);
        for (let j = 0; j < rn; j++) {
          const ko = rp.offset + 8 * j;
          rot.push({ frame: v.getInt16(ko, true), q: unpackQuat(v.getUint16(ko + 2, true), v.getUint16(ko + 4, true), v.getUint16(ko + 6, true)) });
        }
      }
      tracks.push({ node: lv.getUint32(o, true), pos, rot });
    }
    out.push({ name: tv.getUint32(t.offset + 4 + 8 * i, true), duration: cv.getFloat32(c.offset + 0x30, true), tracks,
      loops: (cv.getUint8(c.offset + 0x2c) & 2) !== 0 });
  }
  return out;
}

const span = <K extends { frame: number }>(keys: readonly K[], f: number): [K, K, number] => {
  if (f <= keys[0].frame) return [keys[0], keys[0], 0];
  for (let i = 1; i < keys.length; i++) if (f < keys[i].frame) {
    const a = keys[i - 1], b = keys[i];
    return [a, b, (f - a.frame) / (b.frame - a.frame)];
  }
  const l = keys[keys.length - 1];
  return [l, l, 0];
};

/** A position track at `frame` (fractional), as 0x0CD0B0 evaluates it. */
export function samplePos(keys: readonly PosKey[], frame: number): number[] {
  const [a, b, u] = span(keys, frame);
  if (a === b) return [...a.p];
  return [0, 1, 2].map((i) => {
    const p0 = a.p[i], t0 = a.tout[i], p1 = b.p[i], t1 = b.tin[i];
    const c3 = t0 + t1 - 2 * p1 + 2 * p0, c2 = -t1 - 2 * t0 + 3 * p1 - 3 * p0;
    return ((c3 * u + c2) * u + t0) * u + p0;
  });
}

/** A rotation track at `frame`: slerp along the shorter arc (0x0D5B00). */
export function sampleRot(keys: readonly RotKey[], frame: number): number[] {
  const [a, b, u] = span(keys, frame);
  if (a === b) return [...a.q];
  let q1 = b.q, d = a.q.reduce((s, v, i) => s + v * q1[i], 0);
  if (d < 0) { q1 = q1.map((v) => -v); d = -d; }
  let w0 = 1 - u, w1 = u;
  if (1 - d > 1e-4) { const th = Math.acos(Math.min(1, d)), s = Math.sin(th); w0 = Math.sin((1 - u) * th) / s; w1 = Math.sin(u * th) / s; }
  return a.q.map((v, i) => v * w0 + q1[i] * w1);
}
