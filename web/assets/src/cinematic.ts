// In-engine cinematics (type 0x1A8F3D2D, looked up by the name cin.Load is given,
// 0x112C90). A 52-byte record, pointers relocated:
//
//   +0x04 tracks, +0x08 their count (48-byte items; the player object 0x112280 makes
//         one scene node per track);
//   +0x0C shots, +0x10 their count (20-byte items: a track's node name, then two
//         (pointer, count) lists of scalar keys: +4 roll, +0xC field of view, both
//         in radians as the values read suggest (0.35 to 1.13 for the second); each
//         key 16 bytes: frame, value, in-tangent, out-tangent);
//   +0x14 / +0x18, +0x1C / +0x20: two more (pointer, count) lists, not read;
//   +0x24 events, +0x28 their count (12-byte items: the frame (u16), then a
//         (pointer, count) list of 8-byte (kind CRC, value) pairs);
//   +0x30 the length in seconds.
//
// The camera is the first shot until an event of kind 0xF4356EC8 names another
// shot's track; it stays on that one until the next such event (in both of the
// farm's records the first shot is the one the events never name first). Other
// event kinds: 0xD890A634 plays a sound cue, its value the cue's name CRC (every one
// in the farm's opening names a cue of the audio group, web/assets/src/audio.ts);
// 0xCE0418E9, 0xCB7A9E63 and 0xD46275DF are not interpreted.
//
// A track: +0x00 the node's descriptor (its name at +4, its model's `lod` at +0x14);
// +0x04 its last key's time, in seconds; +0x08 a CRC, not resolved; +0x0C position
// keys, +0x10 their count; +0x14 rotation keys, +0x18 their count; +0x24 / +0x28 its
// events, laid out as the record's (kinds: the CRCs of SetAnim, with a clip name's
// CRC, of Hide, and of another the display code pairs with Hide; others not read).
//
//   position key, 40 bytes: the frame (u16; the next u16 is not used), then value,
//     in-tangent and out-tangent, each three floats: the float form of the animation
//     clips' position key (anim.ts), evaluated the same way here;
//   rotation key, 8 bytes: the animation clips' rotation key (anim.ts, unpackQuat).
//
// Key frames count from the cinematic's start, at 60 Hz. A shot's track is a camera:
// it looks along its local +y with z up (checked on the farm's opening shot, whose +y
// points at the group of tracks it frames). The interpolation of the float keys was
// not read from the game's code; it is taken to be the clips' Hermite.
import type { Group } from "./group.ts";
import type { Pointers } from "./reloc.ts";
import type { Entry } from "./dir.ts";
import { unpackQuat, type PosKey, type RotKey } from "./anim.ts";

export const T_CINEMATIC = 0x1a8f3d2d;
/** the event kind that plays a sound cue */
export const EV_SOUND = 0xd890a634;
/** the event kind that cuts to a shot */
const CUT = 0xf4356ec8;

export interface CinTrack {
  readonly node: number;
  readonly time: number;
  readonly crc: number;
  readonly pos: PosKey[];
  readonly rot: RotKey[];
  /** the model the track moves: its node descriptor's +0x14, a `lod` */
  readonly lod?: Entry;
  /** the track's own events (+0x24 list), frame and (kind CRC, value) */
  readonly events: { frame: number; kind: number; value: number }[];
}

/** track event kinds: the CRCs of the display/object natives' names */
export const EV_SET_ANIM = 0x7879b5b4;   // SetAnim, the value a clip name's CRC
export const EV_HIDE = 0x2769c38a;       // Hide (0x0FA2F0 sets flag 0x20)
export const EV_UNHIDE = 0x55b18329;     // its counterpart (0x0FA2F0 clears the flag)

export interface ScalarKey { readonly frame: number; readonly v: number; readonly tin: number; readonly tout: number }

export interface Shot { readonly track: CinTrack; readonly roll: ScalarKey[]; readonly fov: ScalarKey[] }

export interface Cinematic {
  readonly name: number;
  readonly length: number;
  readonly tracks: CinTrack[];
  /** the camera tracks, in the record's order (the first is the opening one) */
  readonly shots: Shot[];
  /** camera cuts: from `frame` on, the shot whose track has this node name */
  readonly cuts: { frame: number; node: number }[];
  /** sound cues to start: at `frame`, the cue named `cue` */
  readonly sounds: { frame: number; cue: number }[];
}

/** the shot in use at `frame` */
export function shotAt(c: Cinematic, frame: number): Shot | undefined {
  let node = c.shots[0]?.track.node;
  for (const k of c.cuts) if (k.frame <= frame) node = k.node;
  return c.shots.find((s) => s.track.node === node);
}

/** a scalar track at `frame`: the clips' Hermite (anim.ts) on one value */
export function sampleScalar(keys: readonly ScalarKey[], frame: number): number | undefined {
  if (!keys.length) return undefined;
  if (frame <= keys[0].frame) return keys[0].v;
  for (let i = 0; i + 1 < keys.length; i++) {
    const a = keys[i], b = keys[i + 1];
    if (frame > b.frame) continue;
    const u = b.frame > a.frame ? (frame - a.frame) / (b.frame - a.frame) : 0;
    const c3 = a.tout + b.tin - 2 * b.v + 2 * a.v, c2 = -b.tin - 2 * a.tout + 3 * b.v - 3 * a.v;
    return ((c3 * u + c2) * u + a.tout) * u + a.v;
  }
  return keys[keys.length - 1].v;
}

const view = (g: Group, block: number) => { const b = g.block(block); return new DataView(b.buffer, b.byteOffset, b.byteLength); };

export function readCinematic(g: Group, p: Pointers, name: number): Cinematic | undefined {
  const e = g.dir.entries.find((x) => (x.type >>> 0) === T_CINEMATIC && (x.name >>> 0) === name >>> 0);
  if (!e || e.size < 52) return undefined;
  const rv = view(g, e.block);
  const length = rv.getFloat32(e.offset + 0x30, true);
  const tl = p.at(e.block, e.offset + 4), nt = rv.getUint32(e.offset + 8, true);
  const tracks: CinTrack[] = [];
  /** a (pointer, count) list of 12-byte events: frame (u16), then (pointer, count) of
   *  8-byte (kind, value) pairs; the record's own list and each track's share it */
  const events = (blk: number, at: number) => {
    const out: { frame: number; kind: number; value: number }[] = [];
    const el = p.at(blk, at), ne = view(g, blk).getUint32(at + 4, true);
    if (!el || ne > 4096) return out;
    const ev = view(g, el.block);
    for (let i = 0; i < ne; i++) {
      const o = el.offset + 12 * i;
      const it = p.at(el.block, o + 4), n = ev.getUint32(o + 8, true);
      if (!it || n > 64) continue;
      const iv = view(g, it.block);
      for (let k = 0; k < n; k++) out.push({ frame: ev.getUint16(o, true), kind: iv.getUint32(it.offset + 8 * k, true) >>> 0, value: iv.getUint32(it.offset + 8 * k + 4, true) >>> 0 });
    }
    return out;
  };
  if (tl && nt < 1024) {
    const lv = view(g, tl.block);
    for (let i = 0; i < nt; i++) {
      const o = tl.offset + 48 * i;
      const nd = p.at(tl.block, o);
      const node = nd ? view(g, nd.block).getUint32(nd.offset + 4, true) : 0;
      const pos: PosKey[] = [], rot: RotKey[] = [];
      const pk = p.at(tl.block, o + 12), np = lv.getUint32(o + 16, true);
      if (pk && np < 4096) {
        const v = view(g, pk.block);
        for (let k = 0; k < np; k++) {
          const ko = pk.offset + 40 * k, f = (x: number) => v.getFloat32(ko + x, true);
          pos.push({ frame: v.getUint16(ko, true), p: [f(4), f(8), f(12)], tin: [f(16), f(20), f(24)], tout: [f(28), f(32), f(36)] });
        }
      }
      const rk = p.at(tl.block, o + 20), nr = lv.getUint32(o + 24, true);
      if (rk && nr < 4096) {
        const v = view(g, rk.block);
        for (let k = 0; k < nr; k++) {
          const ko = rk.offset + 8 * k;
          rot.push({ frame: v.getUint16(ko, true), q: unpackQuat(v.getUint16(ko + 2, true), v.getUint16(ko + 4, true), v.getUint16(ko + 6, true)) });
        }
      }
      const sub = nd && p.at(nd.block, nd.offset + 0x14);
      const lod = sub ? g.sortedIn(sub.block).find((x) => x.offset === sub.offset) : undefined;
      tracks.push({ node: node >>> 0, time: lv.getFloat32(o + 4, true), crc: lv.getUint32(o + 8, true), pos, rot, lod, events: events(tl.block, o + 36) });
    }
  }
  const scalars = (blk: number, at: number): ScalarKey[] => {
    const q = p.at(blk, at), n = view(g, blk).getUint32(at + 4, true);
    if (!q || n > 4096) return [];
    const v = view(g, q.block);
    return Array.from({ length: n }, (_, k) => {
      const o = q.offset + 16 * k;
      return { frame: v.getUint32(o, true) & 0xffff, v: v.getFloat32(o + 4, true), tin: v.getFloat32(o + 8, true), tout: v.getFloat32(o + 12, true) };
    });
  };
  const shots: Shot[] = [];
  const sl = p.at(e.block, e.offset + 0xc), ns = rv.getUint32(e.offset + 0x10, true);
  if (sl && ns < 256) {
    const sv = view(g, sl.block);
    for (let i = 0; i < ns; i++) {
      const o = sl.offset + 20 * i;
      const t = tracks.find((x) => x.node === sv.getUint32(o, true) >>> 0);
      if (t) shots.push({ track: t, roll: scalars(sl.block, o + 4), fov: scalars(sl.block, o + 12) });
    }
  }
  const own = events(e.block, e.offset + 0x24);
  const cuts = own.filter((x) => x.kind === CUT).map((x) => ({ frame: x.frame, node: x.value }));
  const sounds = own.filter((x) => x.kind === EV_SOUND).map((x) => ({ frame: x.frame, cue: x.value }));
  return { name: name >>> 0, length, tracks, shots, cuts, sounds };
}
