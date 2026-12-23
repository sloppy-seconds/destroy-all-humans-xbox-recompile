// The player's targeting and the mind read (docs/targeting-plan.md): the game's own
// routines, ported from their readable C, step for step and in single precision.
//
//   0x0A0AB0  the per-frame update       src/readable/lockon.c (predict-checked)
//   0x09FFF0  set the lock mode          src/readable/lockon.c
//   0x09FF70  select an object           src/readable/lockon.c
//   0x09FED0  clear the selection        src/readable/lockon.c
//   0x0A0120  may an object be targeted  src/readable/targeting.c (shadow-verified)
//   0x0A04E0  the candidates' sort       src/readable/targeting.c (shadow-verified)
//   0x0A72E0  the candidate query's own test, after the world's sphere query
//   0x0E1660  a point to the screen
//   fast maths: fastmath.ts (src/readable/vecmath.c)
//
// What the game asks of the rest of its world is the caller's to answer, each frame,
// through `Frame`: the camera and viewport, the character (position, facing, movement
// state, pose), the objects the world's sphere query found, whether the owning ability
// accepts an object (its slots' test, owner vtable +0x78), whether its kind may be
// targeted, and line of sight. tools/lockon-replay.ts feeds a trace of the game's
// answers through this and compares the results with the game's, bit for bit.
//
// Not ported: the right-stick flick to the next target (0x0A0800). The update reaches
// it only with the stick pushed past the config's threshold while locked; there it
// sets the flag as the game does and calls `notify.flick`.

import { GameRng, pickUnplayed, type Played } from "./pick.ts";
import {
  f, fastAsin, fastCos, fastSin, vec2Angle, vsub, vlength, vlengthSq, vdistance, vnormalize, vscale, vrotateZ,
  type V3,
} from "./fastmath.ts";

export type Vec3 = readonly [number, number, number];

// ---- the config: the owning ability's type record (owner +0x10) ----

/** a parameter set of the filter (config +0xDC: set A; +0x124: set B) */
export interface TargetSet {
  /** +0x00 (set B only: used at all) */
  readonly enabled: boolean;
  /** +0x04 / +0x10: the band of elevations, added to the view's pitch */
  readonly pitchLo: number; readonly pitchHi: number;
  /** +0x0C / +0x18: the band of horizontal angles off the view */
  readonly yawLo: number; readonly yawHi: number;
  /** +0x2C: the range */
  readonly range: number;
  /** +0x38: the eye is pulled back along the view by this; the range grows by it */
  readonly eyeBack: number;
}

export interface TargetConfig {
  /** +0xB8 targeting at all */ readonly enabled: boolean;
  /** +0xB9 / +0xBA: the owner locking asks for mode 1 / 2 */ readonly lockAsks1: boolean; readonly lockAsks2: boolean;
  /** +0xBB / +0xBC: mode 1 becomes 3, else 4, else 5 */ readonly mode3: boolean; readonly mode4: boolean;
  /** +0xBF: prefer the current target (and the screen list in every movement state) */ readonly preferCurrent: boolean;
  /** +0xC9 / +0xCA: the flick on / also while the owner locks */ readonly flickOn: boolean; readonly flickAlways: boolean;
  /** +0xCC: s after a selection before a flick; +0xD0 the push; +0xD4 the rearm */
  readonly flickWait: number; readonly flickPush: number; readonly flickRearm: number;
  readonly setA: TargetSet; readonly setB: TargetSet;
  /** +0x110: a locked target is kept within range + this */ readonly keepExtra: number;
  /** +0x118 / +0x11C: the facing score's weights, angle and distance */ readonly wFacingAngle: number; readonly wFacingDist: number;
  /** +0x178: a clear sets +0x1AD when this is above 0 */ readonly clearFlagIf: number;
  /** +0x17C: how long a locked target may be out of reach, s */ readonly grace: number;
  /** +0x184: added to the pitch the filter is given */ readonly pitchOffset: number;
}

/** read a config from its type record (the record starts at `at` in `dv`) */
export function readTargetConfig(dv: DataView, at: number): TargetConfig {
  const b = (o: number) => dv.getUint8(at + o) !== 0, fl = (o: number) => dv.getFloat32(at + o, true);
  const set = (o: number): TargetSet => ({
    enabled: b(o), pitchLo: fl(o + 4), yawLo: fl(o + 0xc), pitchHi: fl(o + 0x10), yawHi: fl(o + 0x18),
    range: fl(o + 0x2c), eyeBack: fl(o + 0x38),
  });
  return {
    enabled: b(0xb8), lockAsks1: b(0xb9), lockAsks2: b(0xba), mode3: b(0xbb), mode4: b(0xbc), preferCurrent: b(0xbf),
    flickOn: b(0xc9), flickAlways: b(0xca), flickWait: fl(0xcc), flickPush: fl(0xd0), flickRearm: fl(0xd4),
    setA: set(0xdc), setB: set(0x124), keepExtra: fl(0x110), wFacingAngle: fl(0x118), wFacingDist: fl(0x11c),
    clearFlagIf: fl(0x178), grace: fl(0x17c), pitchOffset: fl(0x184),
  };
}
/** the type records of the ability that locks (LT) and of the one that scans (LT+A), by
 *  name CRC: the configs the game's targeting component was seen to use on the farm */
export const LOCK_CONFIG_CRC = 0x711032df, SCAN_CONFIG_CRC = 0x98fbc022;

// ---- what the world answers ----

export interface TObject {
  /** vtable +0x44 */ readonly id: number;
  /** vtable +0x1C */ readonly pos: Vec3;
  /** vtable +0x28: the query's and the filter's radius */ readonly radius: number;
  /** vtable +0x2C: the radius a TargetRef keeps */ readonly refRadius: number;
  /** vtable +0x38: bits 0x18 pick the filter's set B */ readonly flags: number;
  /** the owning ability's test (owner vtable +0x78) */ readonly accept: boolean;
  /** its kind lets it be targeted (0x04A350, 0x08C190) */ readonly kindOk: boolean;
}

export interface Viewport {
  /** +0x50: world to view, 16 floats; view x left, y up, z ahead */ readonly m: readonly number[];
  /** +0x100 / +0x104: the view's half-extents at distance 1 */ readonly sx: number; readonly sy: number;
  /** +0x108 */ readonly near: number;
  /** +0x228 / +0x22C, pixels */ readonly w: number; readonly h: number;
}

export interface Frame {
  /** the game clock, s (a float) */ readonly now: number;
  /** the character can target now (vtable +0x114) / may lock (+0x118) */ readonly canTarget: boolean; readonly mayLock: boolean;
  /** the component's pose test (0x082550) */ readonly samePose: boolean;
  /** the character's movement state (0x0817C0) */ readonly moveState: number;
  /** the character's position */ readonly char: Vec3;
  /** the body's facing, yaw and pitch (0x081800, 0x081820) */ readonly facing: readonly [number, number];
  /** the owning ability, if any: its lock flag (+0x34) and config */
  readonly owner: { readonly locking: boolean; readonly config: TargetConfig } | null;
  /** the character's camera (+0x134 -> +0x10): its flags (+0x2C), its backward axis (+0x60, a unit
   *  vector pointing from the view back at the camera) and position (+0x20); "none" without
   *  the holder, null without a camera */
  readonly camera: { readonly flags: number; readonly back: Vec3; readonly pos: Vec3 } | null | "none";
  readonly viewport: Viewport;
  /** what the world's sphere query found and queryKeeps() kept (0x0A72E0), in its order */
  readonly found: readonly TObject[];
  /** the object with this id, if it still exists (0x10BC40) */
  resolve(id: number): TObject | undefined;
  /** line of sight to it (0x0A77F0) */
  lineOfSight(o: TObject): boolean;
}

/** the events the game sends other objects */
export interface Notify {
  /** the object is (no longer) the selection: its vtable +0x18 */
  highlight?(o: TObject, on: boolean): void;
  /** the owner hears of a selection / a clear: its vtable +0x64 / +0x68 */
  ownerSelected?(ref: TargetRef): void;
  ownerCleared?(ref: TargetRef): void;
  /** the character hears the mode: its vtable +0x134 */
  mode?(mode: number): void;
  /** the right stick flicked (0x0A0800, not ported) */
  flick?(stick: number): void;
}

/** {x, y, z, radius, id}: what the component keeps of an object */
export interface TargetRef { x: number; y: number; z: number; radius: number; id: number }
const refOf = (o: TObject): TargetRef => ({ x: o.pos[0], y: o.pos[1], z: o.pos[2], radius: o.refRadius, id: o.id });
/** 0x0A6F70: the cleared ref: x, y, z from the game's constant at 0x278BEC (zeros, as
 *  read in the game), radius 0, id -1 */
const clearedRef = (): TargetRef => ({ x: 0, y: 0, z: 0, radius: 0, id: -1 });

export interface Entry { readonly score: number; readonly a: number; readonly b: number; readonly obj: TObject }

// the executable's constants
const HALF = f(0.5), AIM_Y = f(0.33), W_DIST = f(0.25), W_SCREEN = f(0.75), PI = f(Math.PI), TINY = f(1e-6);

/** 0x0E1660: a point to screen pixels, or null in front of the near plane (the game then gives 0, 0) */
export function project(vp: Viewport, p: Vec3): [number, number] | null {
  const m = vp.m;
  const x = f(f(f(f(m[8] * p[2]) + f(m[4] * p[1])) + f(p[0] * m[0])) + m[12]);
  const y = f(f(f(f(m[9] * p[2]) + f(m[1] * p[0])) + f(m[5] * p[1])) + m[13]);
  const z = f(f(f(f(m[10] * p[2]) + f(m[2] * p[0])) + f(m[6] * p[1])) + m[14]);
  if (!(z > vp.near)) return null;
  const kx = f(-1 / vp.sx), ky = f(-1 / vp.sy), inv = f(1 / z);
  const x0 = f(f(kx * x) * inv), y0 = f(f(y * inv) * ky);
  return [f(f(vp.w >> 1) * f(x0 + 1)), f(f(y0 + 1) * f(vp.h >> 1))];
}

/** 0x0A72E0 after the world's sphere query: kept when the object allows it (its vtable
 *  +0x40, `targetable`) and its distance less its radius, at least 0, is below the range */
export function queryKeeps(o: TObject, targetable: boolean, centre: Vec3, range: number): boolean {
  if (!targetable) return false;
  let d = f(vdistance(o.pos, centre) - o.radius);
  if (!(0 < d)) d = 0;
  return d < range;
}

/** the update's query centre: the character half a unit up */
export function queryCentre(char: Vec3): Vec3 { return [char[0], char[1], f(char[2] + HALF)]; }

/** the screen margin, 5% of a side, an integer */
const div20 = (n: number) => (n / 20) | 0;

/** 0x0A0120: may `o` be targeted from the view (yaw, pitch)? `vis.v` carries line of
 *  sight: once set it is not asked again */
export function candidateOk(fr: Frame, o: TObject, yaw: number, pitch: number, onScreen: boolean,
  vis: { v: boolean }): boolean {
  const owner = fr.owner;
  if (!owner || !o.accept) return false;
  const cfg = owner.config;
  const set = cfg.setB.enabled && (o.flags & 0x18) !== 0 ? cfg.setB : cfg.setA;
  const P: V3 = [fr.char[0], fr.char[1], fr.char[2]];
  if (!fr.samePose) P[2] = f(P[2] + HALF);
  const pt = f(pitch + cfg.pitchOffset);
  // the eye: pulled back along the view's direction
  const D: V3 = [fastCos(yaw), fastSin(yaw), fastSin(pt)];
  vscale(vnormalize(D), set.eyeBack);
  const eye = vsub(P, D);
  const V = vsub(o.pos, eye);
  const dist = vlength(V);
  if (dist > f(set.range + set.eyeBack)) return false;
  vrotateZ(V, -yaw);
  if (V[0] < 0) return false;                                   // behind the eye
  if (!o.kindOk) return false;
  if (onScreen) {
    const { w, h } = fr.viewport, mx = div20(w), my = div20(h);
    const s = project(fr.viewport, o.pos) ?? [0, 0];
    if (mx > s[0] || w - mx < s[0] || my > s[1] || h - my < s[1]) return false;
    const ang = vec2Angle(V[0], V[1]);
    if (ang < set.yawLo || ang > set.yawHi) return false;
    const vlo = f(pt + set.pitchLo), vhi = f(pt + set.pitchHi);
    const hdz = f(o.pos[2] - eye[2]);
    const p1 = vec2Angle(dist, hdz);
    const p2 = vec2Angle(dist, f(o.radius + hdz));
    if (!(p1 >= vlo || p1 !== p1) && p2 < vlo) return false;     // the span [p1, p2] must meet [vlo, vhi]
    if (!(p1 <= vhi || p1 !== p1) && !(p2 <= vhi || p2 !== p2)) return false;
  }
  if (vis.v) return true;
  vis.v = fr.lineOfSight(o);
  return vis.v;
}

/** 0x0A04E0: highest first, the first of equals first, a NaN never ahead */
export function sortEntries(l: Entry[]): void {
  for (let s = 0; l.length - s > 1; s++) {
    let best = s;
    for (let i = s + 1; i < l.length; i++) if (l[i].score > l[best].score) best = i;
    if (best !== s) l.splice(s, 0, ...l.splice(best, 1));
  }
}

/** The targeting component (the character's +0x138): its fields, by the game's offsets. */
export class Targeting {
  /** +0xF4 the camera's position */ camPos: [number, number, number] = [0, 0, 0];
  /** +0x100 / +0x104 the view's yaw and pitch */ yaw = 0; pitch = 0;
  /** +0x108 the selection */ sel: TargetRef = clearedRef();
  /** +0x11C the current target: the screen list's best */ cur: TargetRef = clearedRef();
  /** +0x1A4 when selected (or the mode changed) */ selTime = 0;
  /** +0x1A8 when the locked target went out of reach */ lostTime = 0;
  /** +0x1AC, +0x1AD flags */ f1ac = 0; f1ad = 0;
  /** +0x1B0 flicked (until the stick comes back) */ flicked = 0;
  /** +0x1B4 / +0x1B8 the right stick */ stickX = 0; stickY = 0;
  /** +0x1BC the lock mode: 0 none; 2 asked by the scan; 3-5 locked */ mode = 0;
  /** +0x1C0 a lock request (input 0xD0FD9F42 sets it, 0xFBC87C3E clears it) */ request = 0;
  /** +0x1E0 the screen list, +0x1EC the facing list */ lists: [Entry[], Entry[]] = [[], []];
  notify: Notify = {};

  private fr!: Frame;

  private resolve(r: TargetRef): TObject | undefined { return this.fr.resolve(r.id); }

  /** the selection, as the world resolves it now */
  selected(fr: Frame): TObject | undefined { return fr.resolve(this.sel.id); }

  /** 0x09FF70 */
  select(o: TObject): void {
    const old = this.resolve(this.sel);
    if (old?.id === o.id) return;
    if (old) this.notify.highlight?.(old, false);
    this.sel = refOf(o);
    this.selTime = this.fr.now;
    this.lostTime = 0;
    this.f1ac = 1;
    this.notify.highlight?.(o, true);
    if (this.fr.owner) this.notify.ownerSelected?.(this.sel);
  }

  /** 0x09FED0 */
  clear(): void {
    const old = this.resolve(this.sel);
    if (old) {
      this.notify.highlight?.(old, false);
      if (this.fr.owner) this.notify.ownerCleared?.(this.sel);
    }
    this.sel.id = -1;
    this.selTime = 0; this.lostTime = 0; this.f1ac = 0; this.flicked = 0;
    this.stickX = 0; this.stickY = 0;                    // the game's zero pair at 0x278BE4
    const cfg = this.fr.owner?.config;
    this.f1ad = cfg && cfg.clearFlagIf > 0 ? 1 : 0;
  }

  /** 0x09FFF0. `fr` when called from outside an update. */
  setMode(req: number, fr: Frame = this.fr): void {
    this.fr = fr;
    const owner = fr.owner;
    let mode = req;
    const valid = (r: TargetRef) => this.resolve(r) !== undefined;
    const done = () => {
      if (this.mode !== mode) { this.selTime = fr.now; this.lostTime = 0; }
      this.mode = mode;
      this.notify.mode?.(mode);
    };
    if (!fr.samePose) {
      if (!owner || req === 0) { mode = 0; done(); return; }
      const cfg = owner.config;
      if (req === 2 && this.mode !== 0) {
        mode = this.mode;
      } else {
        if (!cfg.enabled || !fr.mayLock) { mode = 0; done(); return; }
        if (!valid(this.sel) && (!cfg.preferCurrent || !valid(this.cur))) { mode = 0; done(); return; }
        if (req === 1) mode = cfg.mode3 ? 3 : cfg.mode4 ? 4 : 5;
      }
    }
    if (mode !== 0 && owner && owner.config.preferCurrent && valid(this.cur)) this.select(this.resolve(this.cur)!);
    done();
  }

  /** 0x0A0AB0: one frame */
  update(fr: Frame): void {
    this.fr = fr;
    this.lists = [[], []];
    if (!fr.canTarget) { this.setMode(0); this.clear(); this.cur = clearedRef(); return; }
    const cfg = fr.owner?.config;
    if (!cfg || !cfg.enabled) return;     // (the game reads the config through the owner unchecked)
    const centre = queryCentre(fr.char);
    const range = cfg.setA.range;
    const cam = fr.camera;
    if (cam === "none") return;           // the candidates freed; not even the update's end
    if (!cam || (cam.flags & 2)) return;
    this.yaw = f(vec2Angle(cam.back[0], cam.back[1]) + PI);   // the view: the back axis turned round
    this.pitch = f(-fastAsin(cam.back[2]));
    this.camPos = [cam.pos[0], cam.pos[1], cam.pos[2]];

    const W = fr.viewport.w, H = fr.viewport.h;
    for (const o of fr.found) {
      const vis = { v: false };
      // in view: scored by where it is on screen and how near
      if (candidateOk(fr, o, this.yaw, this.pitch, true, vis)) {
        const s = project(fr.viewport, o.pos) ?? [0, 0];
        const halfW = f(W * HALF), aimY = f(H * AIM_Y);
        const across = f(1 - f(Math.abs(f(halfW - s[0])) / W));
        const down = f(1 - f(Math.abs(f(aimY - s[1])) / H));
        const onScreen = f(f(down + across) * HALF);
        const dist = f(vlength(vsub(o.pos, centre)) / range);
        this.lists[0].push({ score: f(f(f(1 - dist) * W_DIST) + f(onScreen * W_SCREEN)), a: s[0], b: s[1], obj: o });
      }
      // in sight: also scored by the angle off the body's facing
      if (vis.v) {
        const [fyaw, fpitch] = fr.facing;
        if (!candidateOk(fr, o, fyaw, fpitch, true, vis)) continue;
        const v = vrotateZ(vsub(o.pos, centre), -fyaw);
        const ang = Math.abs(vec2Angle(v[0], v[1]));
        const dist = f(vlength(v) / range);
        const score = f(f(f(1 - f(ang / cfg.setA.yawHi)) * cfg.wFacingAngle) + f(f(1 - dist) * cfg.wFacingDist));
        this.lists[1].push({ score, a: 0, b: 0, obj: o });
      }
    }

    if (!fr.canTarget) { this.setMode(0); this.clear(); this.tail(); return; }

    // locked: keep the selection while in reach, with a grace time out of it
    if (this.mode) {
      const held = this.resolve(this.sel);
      if (held) {
        const reach = f(cfg.keepExtra + range);
        let kept = false;
        if (vlengthSq(vsub(held.pos, fr.char)) < f(reach * reach)) kept = fr.lineOfSight(held);
        const now = fr.now;
        let drop = false;
        if (kept) this.lostTime = 0;
        else if (this.lostTime > TINY && f(now - this.lostTime) > cfg.grace) drop = true;
        else if (this.lostTime < TINY) this.lostTime = now;
        if (!drop) {
          const may = cfg.flickOn && this.mode !== 2 && (cfg.flickAlways || !fr.owner!.locking);
          const push = Math.abs(this.stickX);
          if (f(now - this.selTime) > cfg.flickWait && may && !this.flicked) {
            if (push > cfg.flickPush) { this.flicked = 1; this.notify.flick?.(-this.stickX); }
          } else if (push < cfg.flickRearm) {
            this.flicked = 0;
          }
          this.tail();
          return;
        }
      }
      this.clear();
    }

    // not locked, or the lock lost: select the best
    sortEntries(this.lists[0]);
    sortEntries(this.lists[1]);
    const bestScreen = this.lists[0][0]?.obj, bestFacing = this.lists[1][0]?.obj;
    const st = fr.moveState;
    const facingStates = !cfg.preferCurrent && (st === 0x1e || st === 0x1f || st === 0x20 || st === 0x21 || st === 0x23);
    const pick = facingStates ? bestFacing : (bestScreen ?? bestFacing);
    if (pick) {
      this.select(pick);
      if (this.mode) this.setMode(this.mode);
    } else {
      this.setMode(0);
      this.clear();
    }
    this.cur = bestScreen ? refOf(bestScreen) : clearedRef();
    this.tail();
  }

  /** the update's end: with no lock, a pending request or the owner locking asks for one */
  private tail(): void {
    const owner = this.fr.owner;
    if (owner && this.mode === 0) {
      const c = owner.config;
      if (this.request || (c.lockAsks1 && owner.locking)) this.setMode(1);
      else if (c.lockAsks2 && owner.locking) this.setMode(2);
    }
  }
}

/** A target type's thoughts, picked as 0x097200 does: at random among those not yet
 *  played, then all again, but never the one just played (pick.ts). The extra options
 *  a number can add (the record's number map) are not read. */
export class ThoughtPicker<T> {
  private readonly state = new Map<number, Played>();
  private readonly lists: ReadonlyMap<number, readonly T[]>;
  private readonly rng: GameRng;
  constructor(lists: ReadonlyMap<number, readonly T[]>, rng: GameRng = new GameRng()) {
    this.lists = lists; this.rng = rng;
  }

  pick(key: number): T | undefined {
    const list = this.lists.get(key);
    if (!list?.length) return undefined;
    let st = this.state.get(key);
    if (!st) { st = { played: 0, last: 0 }; this.state.set(key, st); }
    return list[list.length > 1 ? pickUnplayed(st, list.length, this.rng) : 0];
  }
}
