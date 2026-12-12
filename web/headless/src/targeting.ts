// The player's targeting and the mind read (docs/targeting-plan.md).
//
// The game's targeting component (vtable 0x22F7D8, the character's +0x138) rebuilds a
// target every frame (0x0A0AB0) from the targetable objects around the player: each
// candidate passes the filter 0x0A0120 (readable C: src/readable/targeting.c, shadow-
// verified) and is scored by where it sits on screen and how far it is; the best is
// the current target. The lock (LT) keeps it while it stays in range, with a grace
// time once it is lost. The scan (A while locked; 0x0A1AF0) looks up the target's
// thought (assets/src/thoughts.ts: by its type's name CRC) and plays its cue.
//
// This port is geometric: the filter's tests and the score's terms with the game's
// parameters (set A of the farm's config, read in the game), in plain floating point,
// not the game's fast-math helpers. A candidate near a band's edge can go the other way
// from the game. Not modelled: line of sight (no collision world: every candidate is
// in sight), the second parameter set (set B: off on the farm), the facing-scored list
// the game prefers in some movement states, the right-stick flick to the next target.

import { GameRng, pickUnplayed, type Played } from "./pick.ts";

export type Vec3 = readonly [number, number, number];

/** a parameter set of the targeting config (component +0x58 -> +0x10) */
export interface TargetParams {
  /** set +0x2C: the range, from the eye */
  readonly range: number;
  /** set +0x38: the eye is pulled back along the view by this; the range grows by it */
  readonly eyeBack: number;
  /** set +0x0C/+0x18: the band of horizontal angles off the view, radians */
  readonly yawLo: number; readonly yawHi: number;
  /** set +0x04/+0x10: the band of elevations, around the view's pitch, radians */
  readonly pitchLo: number; readonly pitchHi: number;
  /** config +0x17C: how long a locked target may be out of reach before it is dropped, s */
  readonly grace: number;
  /** config +0x110: extra range a locked target is kept within */
  readonly keepExtra: number;
}

const DEG = Math.PI / 180;
/** set A on the farm. range, eyeBack and the bands were read from the game's config by
 *  a probe; grace and keepExtra were NOT read -- placeholders until the port from the
 *  readable C of 0x0A0AB0 replaces this (docs/targeting-plan.md step 7) */
export const FARM_PARAMS: TargetParams = {
  range: 16, eyeBack: 2, yawLo: -25 * DEG, yawHi: 25 * DEG, pitchLo: -15 * DEG, pitchHi: 40 * DEG,
  grace: 0.5, keepExtra: 0,
};
/** the on-screen score's weights (0x228ED8, 0x2294A8) and the aim point's height (0x2279D0) */
const W_DIST = 0.25, W_SCREEN = 0.75, AIM_Y = 0.33;
/** the eye's height over the player's position when not at rest (0x225C3C) */
export const EYE_UP = 0.5;

export interface Candidate {
  /** the caller's handle for it */
  readonly key: string;
  readonly pos: Vec3;
  readonly radius: number;
  /** its type's name CRC (the type record's +0x08): the thoughts key */
  readonly typeName: number;
}

export interface View {
  /** the player's position */
  readonly player: Vec3;
  /** the view's forward direction (the camera's), game space */
  readonly forward: Vec3;
  readonly width: number; readonly height: number;
  /** a point to screen pixels (y down), or null when behind the camera */
  project(p: Vec3): readonly [number, number] | null;
}

const sub = (a: Vec3, b: Vec3): Vec3 => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const len = (a: Vec3) => Math.hypot(a[0], a[1], a[2]);

/** the eye the filter measures from: the player, half a unit up, pulled back along the view */
export function eyeOf(view: View, p: TargetParams): Vec3 {
  const f = view.forward, n = len(f) || 1;
  return [view.player[0] - (f[0] / n) * p.eyeBack, view.player[1] - (f[1] / n) * p.eyeBack,
    view.player[2] + EYE_UP - (f[2] / n) * p.eyeBack];
}

/** 0x0A0120 as geometry: may `c` be targeted from this view? */
export function candidateOk(view: View, c: Candidate, p: TargetParams): boolean {
  const eye = eyeOf(view, p);
  const v = sub(c.pos, eye);
  const dist = len(v);
  if (dist > p.range + p.eyeBack) return false;
  const yaw = Math.atan2(view.forward[1], view.forward[0]);
  const ahead = v[0] * Math.cos(yaw) + v[1] * Math.sin(yaw);
  const side = -v[0] * Math.sin(yaw) + v[1] * Math.cos(yaw);
  if (ahead < 0) return false;                                  // behind the eye
  const s = view.project(c.pos);
  if (!s) return false;
  const mx = Math.trunc(view.width / 20), my = Math.trunc(view.height / 20);
  if (s[0] < mx || s[0] > view.width - mx || s[1] < my || s[1] > view.height - my) return false;
  const off = Math.atan2(side, ahead);
  if (off < p.yawLo || off > p.yawHi) return false;
  const pitch = Math.atan2(view.forward[2], Math.hypot(view.forward[0], view.forward[1]));
  const lo = pitch + p.pitchLo, hi = pitch + p.pitchHi;
  const p1 = Math.atan2(v[2], dist), p2 = Math.atan2(v[2] + c.radius, dist);
  if (p1 < lo && p2 < lo) return false;
  if (p1 > hi && p2 > hi) return false;
  return true;                                                  // line of sight: assumed
}

/** 0x0A0AB0's on-screen score: near the aim point and near the player score high */
export function screenScore(view: View, c: Candidate, p: TargetParams): number {
  const s = view.project(c.pos);
  if (!s) return -Infinity;
  const cx = view.width / 2, cy = view.height * AIM_Y;
  const onScreen = ((1 - Math.abs(cx - s[0]) / cx) + (1 - Math.abs(cy - s[1]) / cx)) / 2;
  const d = len(sub(c.pos, eyeOf(view, p)));
  return W_DIST * (1 - d / p.range) + W_SCREEN * onScreen;
}

export interface TargetState {
  /** the current target */
  readonly target: Candidate | undefined;
  /** the lock is on (LT held with a target) */
  readonly locked: boolean;
}

/** The per-frame target and the lock. */
export class Targeting {
  target: Candidate | undefined;
  locked = false;
  private lostAt = -1;
  readonly params: TargetParams;
  constructor(params: TargetParams = FARM_PARAMS) { this.params = params; }

  /** one frame: `lt` is the lock button held; `now` seconds */
  update(view: View, candidates: readonly Candidate[], lt: boolean, now: number): TargetState {
    const p = this.params;
    if (this.locked && lt && this.target) {
      const held = candidates.find((c) => c.key === this.target!.key);
      const d = held ? len(sub(held.pos, view.player)) : Infinity;
      if (held && d <= p.range + p.keepExtra) { this.target = held; this.lostAt = -1; return this.state(); }
      if (this.lostAt < 0) this.lostAt = now;
      if (now - this.lostAt <= p.grace) return this.state();
      this.locked = false;
    }
    if (!lt) this.locked = false;
    this.lostAt = -1;
    let best: Candidate | undefined, bestScore = -Infinity;
    for (const c of candidates) {
      if (!candidateOk(view, c, p)) continue;
      const s = screenScore(view, c, p);
      if (s > bestScore) { best = c; bestScore = s; }   // as the list's sort (0x0A04E0): the first of equals
    }
    this.target = best;
    if (lt && best) this.locked = true;
    return this.state();
  }

  private state(): TargetState { return { target: this.target, locked: this.locked }; }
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
