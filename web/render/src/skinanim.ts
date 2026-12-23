// The game poses a character with two matched clips at once, not one. In every scene
// trace of Crypto's skin, each clip start appears as a channel-0 / channel-1 pair on
// the same flip with the same duration, and the two members' track sets are mostly
// disjoint (issues/007: seven pairs; 14 tracks on ch0, 24 on ch1). This applies the
// pair: hand it a figure's bones and the skin's clips, then play a pair when
// something happens.
//
// What a pair is *for* comes from the trace, never from a clip name: names are CRCs
// and there is no reverse table. See PLAYER_PAIRS in main.ts for the observed set.
//
// This mirrors the verified C, routine by routine (src/readable/animation.c):
//   - clip_start (0x000CC780): an assert restarts the channel time; rate is 1.0
//     ([0x225C28]); the Q-line floats prime the sampler's key cursors (CC410) and
//     do NOT offset the visible pose (proven by the 2-D palette fit, issue 010).
//   - channel_resample (0x000CC970): t += rate * dt each frame (chan+0x10, which
//     0x0007DED0 sets); a clip whose flag +0x2C bit 1 is set wraps at its duration,
//     any other stops writing and the bone holds its last value.
//   - composition (0x000F2850 / 0x000D58C0 / 0x000F2420, verified bit-exact against
//     the game's NV2A palette uploads, issue 008): local = trs(sampled pos, sampled
//     quat, sign(rest scale)) - the game scales every rotation column by the record
//     scale, a scalar +/-1 - and the palette entry is world * plain-transpose-inverse
//     of the rest local. Three.js skinning computes exactly that product when the
//     bind matrices come from the rest pose, so writing position/quaternion on each
//     bone and pinning scale to +/-1 reproduces the game's palette.
//   - sampling: cubic Hermite for positions (0x0CD0B0), the slerp/lerp hybrid for
//     rotations (0x0D5B00) - both in ../../assets/src/anim.ts, shadow-verified.
//   - rebuild lag: the game rebuilds bone worlds on a dirty list at ~15 Hz while
//     palettes upload at ~30 Hz, so an uploaded pose lags the clip clock by about
//     one rebuild pass (~4 key frames). The palette fit measures it at 4; it is a
//     constant, not a blend, and it is why single-key bones whose parent is animated
//     by the other channel sit ~0.6 deg off a no-lag model (issue 008, closed).
// There is no weight blend. Rate is 1.0 except where something sets it: locomotion
// (locomotion_drive 0x00056DC0, ../../headless/src/locomotion.ts) picks a walk / jog /
// run pair by speed band and plays it at speed / the band's natural speed.
import * as THREE from "three";
import { samplePos, sampleRot, type Clip } from "../../assets/src/anim.ts";

/** bone index -> bone, keyed by the disc's node number. */
export type BoneMap = Map<number, THREE.Bone>;

/** The bones of a figure built by `skinned()`, whose bone objects are named `n<hex>`. */
export function figureBones(figure: THREE.Object3D): BoneMap {
  const bones: BoneMap = new Map();
  figure.traverse((x) => {
    const b = x as THREE.Bone;
    if (b.isBone && x.name.startsWith("n")) bones.set(parseInt(x.name.slice(1), 16), b);
  });
  return bones;
}

/** Channels 0 and 1 are the matched pair. Channel 2 appears in the trace at the spawn
 *  and is not modelled here: neither of its clips is in the farm skin's table. */
export const CHANNELS = 2;

/** The rebuild-pass lag in key frames (1/60 s each); see the header. */
export const LAG_KEYS = 4;

export class PairAnim {
  private readonly channels: number;
  private readonly clip: (Clip | null)[];
  private readonly t: number[];
  private readonly loop: boolean[];
  /** chan+0x10: playback rate (clip_start resets it to 1.0) */
  private readonly rate: number[];
  private readonly lagKeys: number;
  /** clip_start's non-blending path (0x000CB490 / 0x000CF570 at the start, 0x000CF470 every frame) */
  private readonly startPose: boolean;
  /** the last clip each channel played, for the HUD and for tests */
  readonly last: (number | null)[];
  private readonly bones: BoneMap;
  private readonly byName: Map<number, Clip>;

  /**
   * `bones` is the figure's bone map; the constructor pins every bone's scale to
   * +/-1 (the game's record-scale rule: the local matrix scales rotation columns
   * by the record scale, a scalar sign, while the bind inverse keeps the rest
   * scale - verified at 4.9e-6 against the runtime record).
   *
   * `channels`: how many animator channels run (the figure's pair is 2; a prop's
   * clip starts name their channel, and the jetpack's thrust bands use 3).
   */
  constructor(bones: BoneMap, byName: Map<number, Clip>, opts: { lagKeys?: number; channels?: number; startPose?: boolean } = {}) {
    this.bones = bones;
    this.byName = byName;
    this.lagKeys = opts.lagKeys ?? LAG_KEYS;
    this.channels = opts.channels ?? CHANNELS;
    this.startPose = opts.startPose ?? false;
    this.clip = Array(this.channels).fill(null);
    this.t = Array(this.channels).fill(0);
    this.loop = Array(this.channels).fill(false);
    this.rate = Array(this.channels).fill(1);
    this.last = Array(this.channels).fill(null);
    for (const b of bones.values()) {
      const s = Math.sign(b.scale.x) || 1;
      b.scale.set(s, s, s);
    }
  }

  /**
   * Start one observed pair, `[channel 0 clip, channel 1 clip]`, from `phase`
   * seconds in (0 = from the top; the session replay passes the elapsed time of
   * a pair the game had already been running). `loop` wraps a channel at its end
   * instead of stopping. A name missing from the skin's table is skipped rather
   * than guessed at, and false means neither member was found - which is how a
   * wrong table shows up instead of silently doing nothing.
   */
  play(pair: readonly [number, number], phase = 0, loop = false): boolean {
    let started = false;
    pair.forEach((name, i) => {
      const c = this.byName.get(name);
      if (!c || !(c.duration > 0)) return;
      this.clip[i] = c;
      this.t[i] = phase;
      this.loop[i] = loop;
      this.rate[i] = 1;
      this.last[i] = name;
      started = true;
    });
    return started;
  }

  /** stop every channel (a page seeking back replays from the start) */
  clear(): void { this.clip.fill(null); this.t.fill(0); this.rate.fill(1); this.last.fill(null); }

  /** true while either channel still has a clip writing */
  get busy(): boolean { return this.clip.some((c) => c !== null); }

  /** true while a channel plays a clip that will end (a one-shot: jump, zap, PK) */
  get oneShot(): boolean { return this.clip.some((c, i) => c !== null && !this.loop[i]); }

  /**
   * 0x0007DDE0 on one channel: start `name` unless it is already the channel's clip
   * (or `force`), `startFrac` of the way in (clip_start's f2 x duration), looping as
   * the clip's own flag says. True if it started. A name missing from the skin's
   * table starts nothing.
   */
  assert(idx: number, name: number, startFrac: number, force: boolean): boolean {
    if (!force && this.clip[idx] && this.last[idx] === name) return false;
    const c = this.byName.get(name);
    if (!c || !(c.duration > 0)) return false;
    this.clip[idx] = c;
    this.t[idx] = Math.min(Math.max(startFrac, 0), 1) * c.duration;
    this.loop[idx] = c.loops;
    this.rate[idx] = 1;
    this.last[idx] = name;
    if (this.startPose) this.poseAt(c, Math.max(0, this.t[idx] * 60 - this.lagKeys));
    return true;
  }

  /** 0x000CB490 -> 0x000CF570: every track type with any keys, posed at the start */
  private poseAt(c: Clip, f: number): void {
    for (const tr of c.tracks) {
      const b = this.bones.get(tr.node);
      if (!b) continue;
      if (tr.pos.length) b.position.fromArray(samplePos(tr.pos, f));
      if (tr.rot.length) b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
    }
  }

  /** 0x00028220: the channel's time over its clip's duration (0 with no clip) */
  phase(idx: number): number {
    const c = this.clip[idx];
    return c ? this.t[idx] / c.duration : 0;
  }

  /** 0x0007DED0 */
  setRate(idx: number, rate: number): void { this.rate[idx] = rate; }

  /** clip_start 0x000CC780 with a null clip: the channel's clip and name are cleared,
   *  so it stops writing and the bones hold their pose */
  stop(idx: number): void { this.clip[idx] = null; this.last[idx] = null; }

  /** the channel's clip duration (0x0004F470 reads it), 0 with no clip */
  duration(idx: number): number { return this.clip[idx]?.duration ?? 0; }

  /** 0x0007DF20: time := frac * duration */
  setPhase(idx: number, frac: number): void {
    const c = this.clip[idx];
    if (c) this.t[idx] = frac * c.duration;
  }

  /**
   * Advance each channel by dt (rate 1.0) and write its tracks' bones at
   * `t - LAG_KEYS/60` seconds - the rebuild-pass lag. A channel that has finished
   * stops writing, so the skeleton holds that clip's final pose until the next
   * pair replaces it; a `loop` channel wraps. Re-calling `play` restarts the
   * channel time, as the game's clip_start does on every re-assertion.
   */
  update(dt: number): void {
    for (let i = 0; i < this.channels; i++) {
      const c = this.clip[i];
      if (!c) continue;
      this.t[i] += this.rate[i] * dt;
      if (this.t[i] >= c.duration) {
        if (this.loop[i]) { this.t[i] %= c.duration; } else { this.clip[i] = null; continue; }
      }
      const f = Math.max(0, this.t[i] * 60 - this.lagKeys); // key frames are 1/60 s
      for (const tr of c.tracks) {
        const b = this.bones.get(tr.node);
        if (!b) continue;
        // startPose: 0x000CF470 samples only a type with more than one key; a one-key
        // type was written at the start and is not written again
        const min = this.startPose ? 2 : 1;
        if (tr.pos.length >= min) b.position.fromArray(samplePos(tr.pos, f));
        if (tr.rot.length >= min) b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
      }
    }
  }
}
