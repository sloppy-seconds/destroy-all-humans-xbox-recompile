// The jetpack on the player figure, replayed from a recorded live session
// (docs/recording-a-session.md): what the game did to the prop, on the session clock.
//
// Every input comes from the game:
//   - the model: the farm's prop type 22A0C6A1, top Lod 5DC7746C (assets/src/prop.ts);
//   - the clip starts: the session's C lines on the prop's animator (clip_start
//     0x0CC780, verified readable C): clip, channel, start fraction; a null clip
//     clears the channel, as clip_start does;
//   - when it is drawn: the spans of flips in which the game drew its Lod (L lines);
//   - where it is: attach_follow_node 0x1095C0 (verified readable C, TS in
//     headless/src/jetpack.ts) on Crypto's node 3B3D89AF (0x585A0): the node's world
//     matrix gives the position, a uniform scale (row 0's length) and the rotation;
//   - the Active clip's rate: the Active state's Process (0x50120, verified) sets
//     channel 0's rate to the clip's duration x the character type record's +0x26C
//     (0.4 on the farm's ADAE0249: 3.33 s x 0.4 = 1.333, the clip lasts the tank),
//     or x 0.01 while char+0x361 is set. The session does not record +0x361; the
//     farm_jetpack recording (same save, same level) shows rate 1.333 on every Active
//     frame, so the type record's rate is used - stated here, not assumed silently.
//     clip_start resets the rate to 1, so every other clip runs at 1.
//   - which tracks write: clip_start without blend-in (f1 < 1e-6, every jetpack start
//     in the live session) poses every track type that has keys at the start
//     (0x000CB490 -> 0x000CF570), and every frame after that only types with more
//     than one key (0x000CF470). So the thrust bands on channel 3, all one-key, set
//     the open pose once and do not hold it against the fold on channel 0.
//     0x000CF570 copies a type with no keys from a second pose table
//     ([0x2745B4]+0x3004); that table is not read, so such types are left alone.
// Not applied: the figure's 4-key rebuild lag (measured on the figure only).
import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { Materials } from "../../assets/src/material.ts";
import { T } from "../../assets/src/types.ts";
import { propLods, propModel } from "../../assets/src/prop.ts";
import { propObject, type TextureCache } from "./build.ts";
import { PairAnim } from "./skinanim.ts";
import { attachFollow } from "../../headless/src/jetpack.ts";

export const JETPACK_TYPE = 0x22a0c6a1;
/** Crypto's node the jetpack hangs on (0x000585A0) */
export const JETPACK_NODE = 0x3b3d89af;
const ACTIVE_CLIP = 0x65e86346;
const DRAIN = 0x26c;

export interface PropStart { readonly t: number; readonly flip: number; readonly clip: string; readonly channel: number; readonly start: number; readonly f1?: number }
export interface SessionJetpackTrack {
  readonly animator: string;
  readonly starts: readonly PropStart[];
  readonly shown: readonly (readonly [number, number])[];
}

export class SessionJetpack {
  readonly obj: THREE.Object3D;
  readonly anim: PairAnim;
  private readonly track: SessionJetpackTrack;
  private readonly node: THREE.Object3D;
  private readonly drain: number;
  private applied = -Infinity;
  private si = 0;

  private constructor(obj: THREE.Object3D, anim: PairAnim, track: SessionJetpackTrack, node: THREE.Object3D, drain: number) {
    this.obj = obj; this.anim = anim; this.track = track; this.node = node; this.drain = drain;
    obj.visible = false;
    obj.matrixAutoUpdate = true;
  }

  /** null when the group has no jetpack prop, the figure no node 3B3D89AF, or the type
   *  record is missing - each said by the caller, never stood in for */
  static build(g: Group, mats: Materials, tex: TextureCache, figureBones: Map<number, THREE.Bone>,
    typeRec: { dv: DataView; at: number } | null, track: SessionJetpackTrack): SessionJetpack | string {
    const type = g.find(T.type, JETPACK_TYPE);
    const lod = type && propLods(g, mats.ptr, type)[0];
    const pm = lod && propModel(g, mats.ptr, lod);
    if (!pm) return "no jetpack prop type 22A0C6A1 in this group";
    const node = figureBones.get(JETPACK_NODE);
    if (!node) return "the figure has no node 3B3D89AF";
    if (!typeRec) return "no character type record ADAE0249";
    const { obj, bones } = propObject(g, mats, tex, pm);
    // clip_start takes 0x000CB490's path (no blend-in) when f1 < [0x232980] = 1e-6; the
    // blend path (0x000CC410) is not read, so a session that needs it is refused
    const blend = track.starts.find((e) => parseInt(e.clip, 16) !== 0 && (e.f1 ?? 0) >= 1e-6);
    if (blend) return `clip ${blend.clip} at ${blend.t} s blends in (f1 ${blend.f1}): 0x000CC410 is not read`;
    const anim = new PairAnim(bones, new Map(pm.clips.map((c) => [c.name >>> 0, c])), { lagKeys: 0, channels: 4, startPose: true });
    return new SessionJetpack(obj, anim, track, node, typeRec.dv.getFloat32(typeRec.at + DRAIN, true));
  }

  /** bring the prop to session second t (seeking back replays from the start) */
  seek(t: number): void {
    if (t < this.applied) { this.anim.clear(); this.si = 0; this.applied = -Infinity; }
    const s = this.track.starts;
    while (this.si < s.length && s[this.si].t <= t) {
      const e = s[this.si++];
      if (this.applied > -Infinity) this.anim.update(e.t - this.applied);
      this.applied = e.t;
      const name = parseInt(e.clip, 16) >>> 0;
      if (name === 0) { this.anim.stop(e.channel); continue; }
      this.anim.assert(e.channel, name, e.start, true);
      if (name === ACTIVE_CLIP && e.channel === 0) this.anim.setRate(0, this.anim.duration(0) * this.drain);
    }
    if (this.applied > -Infinity && t > this.applied) { this.anim.update(t - this.applied); this.applied = t; }
    this.obj.visible = this.track.shown.some(([a, b]) => t >= a && t < b);
    // attach_follow_node: the node is the figure's bone, already in the world
    this.node.updateWorldMatrix(true, false);
    const m = this.node.matrixWorld.elements;
    const p = attachFollow(m, m);
    this.obj.position.set(...p.position);
    this.obj.quaternion.set(...p.quat).normalize();
    this.obj.scale.setScalar(p.scale);
  }
}
