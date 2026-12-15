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
//
// The sampling here mirrors the verified C (src/readable/vecmath.c, anim.c,
// animation.c): cubic Hermite for positions (0x0CD0B0), the slerp/lerp hybrid for
// rotations (0x0D5B00) with the flip at dot < 0 and the 1e-4 lerp epsilon read from
// the image. The pair members write disjoint bone sets, so there is no blend between
// them - each bone takes the value of whichever clip owns its track. Playback rate is
// 1.0: the game's clip_start (0x000CC780) sets the channel rate to [0x225C28] = 1.0,
// and walk-vs-stand is not a rate or weight difference - the replay census shows the
// same pair and the same parameters for both; the state machine re-asserts (restarts)
// the ground cycle every ~0.67 s standing and ~2.69 s walking (issues/007).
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
   * a pair the game had already been running). `frac` is the game's per-channel
   * start float (the Q/N line value, e.g. 0.16 / 0.23 for the ground cycle):
   * each channel opens at `frac[i] * duration` into its clip, which is what the
   * palette reproduction matches at (tools/palette-repro.ts - the float is the
   * clip_start blend time, and the sampled phase is elapsed + float * duration).
   * `loop` wraps a channel at its end instead of stopping. A name missing from
   * the skin's table is skipped rather than guessed at, and false means neither
   * member was found - which is how a wrong table shows up instead of silently
   * doing nothing.
   */
  play(pair: readonly [number, number], phase = 0, loop = false,
    frac: readonly [number, number] = [0, 0]): boolean {
    let started = false;
    pair.forEach((name, i) => {
      const c = this.byName.get(name);
      if (!c || !(c.duration > 0)) return;
      this.clip[i] = c;
      this.t[i] = phase + frac[i] * c.duration;
      this.loop[i] = loop;
      this.last[i] = name;
      started = true;
    });
    return started;
  }

  /** true while either channel still has a clip writing */
  get busy(): boolean { return this.clip.some((c) => c !== null); }

  /**
   * Advance and write the bones at the game's rate (1.0 - see the header). A
   * channel that has finished stops writing, so the skeleton holds that clip's
   * final pose until the next pair replaces it - which is what a non-looping
   * clip does; a `loop` channel wraps instead. Re-calling `play` restarts the
   * channel time, as the game's clip_start does on every re-assertion.
   */
  update(dt: number): void {
    for (let i = 0; i < CHANNELS; i++) {
      const c = this.clip[i];
      if (!c) continue;
      this.t[i] += dt;
      if (this.t[i] >= c.duration) {
        if (this.loop[i]) { this.t[i] %= c.duration; } else { this.clip[i] = null; continue; }
      }
      const f = this.t[i] * 60; // key frames are 1/60 s; duration is seconds
      for (const tr of c.tracks) {
        const b = this.bones.get(tr.node);
        if (!b) continue;
        if (tr.pos.length) b.position.fromArray(samplePos(tr.pos, f));
        if (tr.rot.length) b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
      }
    }
  }
}
