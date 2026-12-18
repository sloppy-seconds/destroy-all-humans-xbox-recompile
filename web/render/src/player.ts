// A stand-in player and a camera that follows it (?engine=1, a level with
// captures/<group>/player.json). NOT the game's movement or camera:
// - the marker is a plain capsule with a pointer for its facing, not the game's model;
// - it moves by the headless engine's Body (web/headless/src/body.ts), a model fitted
//   to the game's measured motion: runs at the game's speed over the terrain's height
//   (a ray down onto the terrain pieces), A jumps, A in the air thrusts while the
//   scripts leave the jetpack enabled; no collision, slopes or animation. No jetpack
//   is drawn: the game's (its model, clips and flame particles, issue 041) is driven by
//   the movement object's state, whose physics inputs are the wasm runtime's (052/042);
//   the user chose to wait for them rather than feed it this fitted body (2026-12-17);
// - the camera is a simple third-person rig: behind the player at the capture's
//   offset, along the camera heading, pitched as the capture's view direction; the
//   left stick strafes and moves it (the scripts' player.Move slots 1 and 3), the right
//   stick turns the camera (X) and tilts it (Y).
// What is the game's: the start position (player.GetPos on entering the group), the
// camera's starting offset from it (a capture's eye), and the stick values, which are
// read from the headless engine's pad 1 after its dead zone (web/headless input.ts).
// The headless engine's player.GetPos answers this position.

import * as THREE from "three";
import { Body } from "../../headless/src/body.ts";
import type { MoveRequest } from "../../headless/src/systems/player.ts";

/** game (x, y, z), z up, to the viewer's (x, z, -y) */
const g2t = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);

const TURN_SPEED = 2.5;                // camera, radians per second at full right stick

export interface PlayerStart { pos: number[]; camera?: number[]; forward?: number[] }

export class StandInPlayer {
  readonly marker = new THREE.Group();
  /** the real figure, in game coordinates (z up) like everything else under `world`,
   *  so the caller adds this to `world` and the marker to `scene`. Empty when the
   *  group has no player skin (then the capsule marker is the only look). */
  readonly figureRoot = new THREE.Group();
  readonly hasFigure: boolean;
  /** game coordinates, z up */
  readonly pos: THREE.Vector3;
  private facing: number;              // radians in the game's xy plane
  private heading: number;             // the camera's look direction, same plane
  /** the camera's look direction (radians in the game's xy plane) */
  get look(): number { return this.heading; }
  /** the body's facing (radians in the game's xy plane) */
  get facingYaw(): number { return this.facing; }
  /** how high the player is over the ground below (0 where there is none) */
  heightOverGround(): number {
    const g = this.groundAt(this.pos.x, this.pos.y);
    return g === null ? 0 : this.pos.z - g;
  }
  private distance: number;
  private height: number;
  /** the camera's pitch (radians, negative = down), from the capture's view direction */
  private pitch: number;
  private readonly ray = new THREE.Raycaster();
  private readonly ground: () => THREE.Object3D[];
  /** vertical motion: ground, jump, jetpack */
  readonly body: Body;

  constructor(start: PlayerStart, ground: () => THREE.Object3D[], figure?: THREE.Object3D) {
    this.ground = ground;
    this.hasFigure = !!figure;
    if (figure) this.figureRoot.add(figure);
    this.pos = new THREE.Vector3(...(start.pos as [number, number, number]));
    const off = start.camera ?? [-3, 0, 1.6];
    this.distance = Math.max(1.5, Math.hypot(off[0], off[1]));
    this.height = off[2];
    this.heading = Math.atan2(-off[1], -off[0]);   // looking from the eye toward the player
    this.facing = this.heading;
    const fw = start.forward;
    this.pitch = fw ? Math.atan2(fw[2], Math.hypot(fw[0], fw[1])) : -0.25;

    const body = new THREE.Mesh(new THREE.CapsuleGeometry(0.28, 0.9, 6, 12),
      new THREE.MeshStandardMaterial({ color: 0x4fd1c5, roughness: 0.5 }));
    body.position.y = 0.73;
    const nose = new THREE.Mesh(new THREE.ConeGeometry(0.12, 0.35, 12),
      new THREE.MeshStandardMaterial({ color: 0xf6ad55 }));
    nose.rotation.x = Math.PI / 2;     // points along +z of the marker
    nose.position.set(0, 1.05, 0.3);
    const ring = new THREE.Mesh(new THREE.RingGeometry(0.35, 0.45, 24),
      new THREE.MeshBasicMaterial({ color: 0x4fd1c5, side: THREE.DoubleSide, transparent: true, opacity: 0.6 }));
    ring.rotation.x = -Math.PI / 2;
    ring.position.y = 0.02;
    // with the real figure the capsule and its nose are hidden: the ring stays, it
    // reads as an overlay on either look
    this.marker.add(...(figure ? [] : [body, nose]), ring);
    this.figureRoot.visible = !!figure;
    this.body = new Body(this.pos.x, this.pos.y, this.groundAt(this.pos.x, this.pos.y) ?? this.pos.z);
    this.pos.z = this.body.z;
    this.place();
  }

  /** one step from the scripts' movement request (`player.Move`, read through the GUI
   *  port, so all zeros while a menu or the alien mode holds control). The four slots are
   *  positional and mean different things per mode (`site_movement.lua`): the character
   *  sends `(left X, 0, left Y, jump)` and the ship sends `(right X / 1.2, left X, left Y,
   *  0)`, so for the character on foot — all this stand-in is — slot 1 is the lateral axis
   *  and slot 3 is forward. The script calls slot 1 `turn` after the ship's use of it; it
   *  is strafe here, confirmed in the original game (left stick strafes, right stick turns
   *  the camera). `move.up` is the jump button as the scripts see it;
   *  `jetPackEnable`: the scripts' player.SetJetPackEnable flag; `jumpRequested`: the
   *  scripts asked for a jump (player.SetMoveState(TAKEOFF)), which is what starts one.
   *
   *  `cam` (right stick X, Y) is the page's own camera rig, not the game's camera: the
   *  scripts' request carries no camera pitch, and the game's camera is its own system
   *  (docs/mind-read-fidelity-plan.md row 14). */
  update(dt: number, cam: readonly [number, number], move: MoveRequest, jump = false,
         jetPackEnable = true, jumpRequested = false): void {
    const [rx, ry] = cam;
    this.heading -= rx * TURN_SPEED * dt;
    this.pitch = THREE.MathUtils.clamp(this.pitch + ry * 1.2 * dt, -1.2, 0.6);
    const f = new THREE.Vector2(Math.cos(this.heading), Math.sin(this.heading));
    const r = new THREE.Vector2(f.y, -f.x);                       // forward x up
    const mv = f.multiplyScalar(move.forward).add(r.multiplyScalar(move.turn));
    const len = Math.min(1, mv.length());
    if (len > 0.001) this.facing = Math.atan2(mv.y, mv.x);
    const wish: [number, number] = len > 0.001
      ? [(mv.x / mv.length()) * len, (mv.y / mv.length()) * len]
      : [0, 0];
    this.body.update(dt, (x, y) => this.groundAt(x, y), jump, jetPackEnable, wish, jumpRequested);
    this.pos.set(this.body.x, this.body.y, this.body.z);
    this.place();
  }

  /** Follow the game itself (src/wasmGame.ts): the position is the game's, from its
   *  own step; the camera rig is the page's, as in update(). Not yet the game's: the
   *  facing (still the page's, from the scripts' request, as in update()) and the
   *  plain jump's phase: the figure's clips follow "thrust" from the game's jetpack
   *  state (src/wasmGame.ts), but a jump on foot is "air" by the game's height over the
   *  terrain (interim, issue 054: the jump's own state is not found yet). */
  follow(dt: number, cam: readonly [number, number], move: MoveRequest, at: readonly [number, number, number],
         jet: string | null): void {
    const [rx, ry] = cam;
    this.heading -= rx * TURN_SPEED * dt;
    this.pitch = THREE.MathUtils.clamp(this.pitch + ry * 1.2 * dt, -1.2, 0.6);
    const f = new THREE.Vector2(Math.cos(this.heading), Math.sin(this.heading));
    const r = new THREE.Vector2(f.y, -f.x);
    const mv = f.multiplyScalar(move.forward).add(r.multiplyScalar(move.turn));
    if (mv.length() > 0.001) this.facing = Math.atan2(mv.y, mv.x);
    const b = this.body;
    if (dt > 0) { b.vx = (at[0] - b.x) / dt; b.vy = (at[1] - b.y) / dt; b.vz = (at[2] - b.z) / dt; }
    b.x = at[0]; b.y = at[1]; b.z = at[2];
    const ground = this.groundAt(at[0], at[1]);
    const above = ground === null ? 0 : at[2] - ground;
    b.phase = jet === "active" ? "thrust" : jet !== null ? "air" : above < 0.15 ? "ground" : "air";
    this.pos.set(at[0], at[1], at[2]);
    this.place();
  }

  /** put the player at a game position (test drivers) */
  teleport(x: number, y: number, z: number): void {
    this.pos.set(x, y, z);
    this.body.x = x; this.body.y = y; this.body.z = z;
    this.place();
  }

  /** the terrain's height at (x, y) below the player, or null where there is none */
  private groundAt(x: number, y: number): number | null {
    const from = g2t(x, y, this.pos.z + 50);
    this.ray.set(from, new THREE.Vector3(0, -1, 0));
    this.ray.far = 200;
    const hit = this.ray.intersectObjects(this.ground(), true)[0];
    return hit ? hit.point.y : null;
  }

  /** show or hide the whole stand-in (marker overlays and figure together) */
  set visible(v: boolean) { this.marker.visible = v; this.figureRoot.visible = v && this.hasFigure; }

  private place(): void {
    this.marker.position.copy(g2t(this.pos.x, this.pos.y, this.pos.z));
    // the marker's +z (its nose) along the facing; game angle a -> viewer (cos a, -sin a) in xz
    this.marker.rotation.set(0, Math.PI / 2 + this.facing, 0);
    // game coordinates: feet at the position (the skin's rest box starts at z = 0),
    // turned about game z by the facing, after FIGURE_YAW turns the model's own forward
    // onto the facing's angle-0 axis (+x).
    this.figureRoot.position.set(this.pos.x, this.pos.y, this.pos.z);
    this.figureRoot.rotation.set(0, 0, this.facing + StandInPlayer.FIGURE_YAW);
  }

  /** the model faces -y at rest: in the skin's rest skeleton (0xADAE0249) each leg runs
   *  knee -> ankle -> ball -> toe toward -y (ankle y 0.147, toe y 0.016, the body
   *  symmetric in x), and the walk pair swings the feet along y. +pi/2 turns -y onto +x.
   *  Test: web/render/test/locomotion.test.ts. */
  static readonly FIGURE_YAW = Math.PI / 2;

  /** the follow camera, behind the player along the camera heading */
  aim(camera: THREE.PerspectiveCamera): void {
    const eye = g2t(this.pos.x - Math.cos(this.heading) * this.distance,
      this.pos.y - Math.sin(this.heading) * this.distance, this.pos.z + this.height);
    camera.position.copy(eye);
    camera.up.set(0, 1, 0);
    const c = Math.cos(this.pitch);
    camera.lookAt(eye.clone().add(g2t(Math.cos(this.heading) * c, Math.sin(this.heading) * c, Math.sin(this.pitch))));
  }
}
