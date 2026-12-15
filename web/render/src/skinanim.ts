// The game poses a character with two matched clips at once, not one. In every scene
// trace of Crypto's skin, each clip start appears as a channel-0 / channel-1 pair on
// the same flip with the same duration, and the two members' track sets are disjoint
// (issues/007: seven pairs, no exceptions; 14 tracks on ch0, 24 on ch1, 11 + 18 = 29
// bones between them). So a single clip per skeleton - what the placed-object animators
// do - cannot express it. This applies the pair instead: hand it a figure's bones and
// the skin's clips, then play a pair when something happens.
//
// What a pair is *for* comes from the trace, never from a clip name: names are CRCs and
// there is no reverse table. See PLAYER_PAIRS in main.ts for the observed set and the
// evidence behind each label.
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

export class PairAnim {
  private readonly clip: (Clip | null)[] = Array(CHANNELS).fill(null);
  private readonly t: number[] = Array(CHANNELS).fill(0);
  private readonly loop: boolean[] = Array(CHANNELS).fill(false);
  /** the last clip each channel played, for the HUD and for tests */
  readonly last: (number | null)[] = Array(CHANNELS).fill(null);
  private readonly bones: BoneMap;
  private readonly byName: Map<number, Clip>;

  constructor(bones: BoneMap, byName: Map<number, Clip>) {
    this.bones = bones;
    this.byName = byName;
  }

  /**
   * Start one observed pair, `[channel 0 clip, channel 1 clip]`, from `phase`
   * seconds in (0 = from the top; the session replay passes the elapsed time of
   * a pair the game had already been running). `loop` wraps a channel at its end
   * instead of stopping - what the locomotion and idle pairs do while the state
   * machine keeps them running (issues/007: sustained walking starts no new
   * clip, the layer pair just keeps going). A name missing from the skin's
   * table is skipped rather than guessed at, and false means neither member was
   * found - which is how a wrong table shows up instead of silently doing nothing.
   */
  play(pair: readonly [number, number], phase = 0, loop = false): boolean {
    let started = false;
    pair.forEach((name, i) => {
      const c = this.byName.get(name);
      if (!c || !(c.duration > 0)) return;
      this.clip[i] = c;
      this.t[i] = phase;
      this.loop[i] = loop;
      this.last[i] = name;
      started = true;
    });
    return started;
  }

  /** true while either channel still has a clip writing */
  get busy(): boolean { return this.clip.some((c) => c !== null); }

  /**
   * Advance and write the bones. A channel that has finished stops writing, so
   * the skeleton holds that clip's final pose until the next pair replaces it -
   * which is what a non-looping clip does; a `loop` channel wraps instead.
   * `rate` scales playback: the page's first-cut model of walk vs run, since
   * sustained locomotion changes no clip and magnitude must enter through rate
   * (or a blend weight the trace cannot show) - issues/007.
   * `weight` blends the sampled pose between the clip's first frame (0 = the
   * neutral pose it opens on) and the sampled frame (1 = full amplitude). The
   * game's walk is a shallower stride than the ground cycle's full lunge, so
   * the page walks at partial weight and runs at full (issues/007).
   */
  update(dt: number, rate = 1, weight = 1): void {
    for (let i = 0; i < CHANNELS; i++) {
      const c = this.clip[i];
      if (!c) continue;
      this.t[i] += dt * rate;
      if (this.t[i] >= c.duration) {
        if (this.loop[i]) { this.t[i] %= c.duration; } else { this.clip[i] = null; continue; }
      }
      const f = this.t[i] * 60; // key frames are 1/60 s; duration is seconds
      for (const tr of c.tracks) {
        const b = this.bones.get(tr.node);
        if (!b) continue;
        if (tr.pos.length) {
          const p = samplePos(tr.pos, f);
          if (weight < 1) {
            const p0 = samplePos(tr.pos, 0);
            for (let k = 0; k < 3; k++) p[k] = p0[k] + (p[k] - p0[k]) * weight;
          }
          b.position.fromArray(p);
        }
        if (tr.rot.length) {
          if (weight < 1) {
            const q0 = new THREE.Quaternion().fromArray(sampleRot(tr.rot, 0)).normalize();
            b.quaternion.copy(q0.slerp(new THREE.Quaternion().fromArray(sampleRot(tr.rot, f)).normalize(), weight));
          } else {
            b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
          }
        }
      }
    }
  }
}
