// The player character's motion: running, the jump, and the jetpack. A model fitted
// to the game, not its code: the recompiled game was driven onto the farm and
// Crypto's position read from memory once per game frame while A and the stick were
// pressed and held (game time from [[0x286768]+0xC], which steps exactly 1/30 s a
// frame; five runs). What each number rests on:
//
//   GRAVITY 9.8        the character type record's -9.8 (+0x1CC on the farm's player
//                      type); a jump's upward speed falls 0.327 per frame
//   JUMP_SPEED 6       the type record's 6 (+0x1D4); with 30 Hz semi-implicit Euler
//                      it gives the measured apex, 1.737 above the ground
//   RUN_SPEED 6        full stick on the ground: 5.98 to 6.01 per second
//   CLIMB_SPEED 3.5    the type record's 3.5 (+0x260 and +0x290); the jetpack's steady
//                      climb measured 3.48 to 3.51 per second
//   the thrust         climb speed rises 12/s/s to CLIMB_SPEED and stays there (three
//                      presses in the air, none overshot). Pressed while a jump is
//                      still taking off, the jump's speed is dropped and the climb
//                      overshoots to about 4.35, easing back to 3.5 (time constant
//                      0.35 s; four starts)
//   THRUST_TIME 3.2    one supply for all of a flight's presses: held 10 s, the thrust
//                      ended 3.2 s after it began, twice to the frame; three presses
//                      of about 0.85, 1.1 and 1.25 s ended it at the same total. It
//                      does not refill in the air; after 2.0 s on the ground it was
//                      full again (shorter waits not tried; here it refills on landing)
//   the coast          once the thrust stops (released or spent), gravity of 3.9 for
//                      0.6 s, then rising to 9.8 over 1.3 s; a release mid-air showed
//                      the same 3.9
//   MAX_FALL 10.5      the fall speed it settled at, 10.45 to 10.51
//   the air's sideways speed, toward the stick's direction at AIR_ACCEL 5/s/s: up to
//                      JET_SPEED 10.45 while thrusting (8.8 to 10.47 measured), down
//                      to AIR_SPEED 3.0 coasting or falling with the stick held, to 0
//                      without it (5.0 to 0.5 per second over a second)
//
// Rules seen: A on the ground jumps; A in the air (jumping, or coasting after a
// thrust) thrusts while the character's jetpack flag is set (player.SetJetPackEnable,
// the byte the jump button's handler 0x05501E reads) and the supply lasts. Releasing
// A stops the thrust. Holding A on the ground after a flight does nothing: it takes a
// new press.
//
// Not modelled: with the stick held the climb was slower and uneven (0.5 to 2.7 per
// second, one flight), and a still climb dips briefly about every 0.4 s, so the model
// flies about 0.8 higher than the game; starting the thrust while falling (not seen);
// running off a ledge (the stand-in keeps to the terrain).

import { Health } from "./health.ts";

export const STEP = 1 / 30;
export const GRAVITY = 9.8;
export const JUMP_SPEED = 6;
export const RUN_SPEED = 6;
export const CLIMB_SPEED = 3.5;
export const THRUST_ACCEL = 12;
export const LIFTOFF_PEAK = 4.35;
export const SETTLE_TIME = 0.35;
export const THRUST_TIME = 3.2;
export const COAST_GRAVITY = 3.9, COAST_HOLD = 0.6, COAST_RAMP = 1.3;
export const MAX_FALL = 10.5;
export const JET_SPEED = 10.45, AIR_SPEED = 3.0, AIR_ACCEL = 5;

export type Phase = "ground" | "air" | "thrust" | "coast";

/** What the character stands on: the ground's height at (x, y), or null for none. */
export type GroundAt = (x: number, y: number) => number | null;

export class Body {
  x: number; y: number; z: number;
  vx = 0; vy = 0; vz = 0;
  phase: Phase = "ground";
  /** seconds of thrust used since the last landing */
  thrustUsed = 0;
  private liftoff = false;
  private peaked = false;
  private coastT = 0;
  private carry = 0;
  /** the last four steps' vertical speeds (the game's ring at +0x2DC, for fall damage) */
  private readonly recent = [0, 0, 0, 0];
  private ri = 0;
  /** game seconds stepped */
  time = 0;
  /** the character's health; the owner may swap in the engine's (Player.health) */
  health: Health | null;

  constructor(x: number, y: number, z: number, health: Health | null = null) {
    this.x = x; this.y = y; this.z = z; this.health = health;
  }

  get jetting(): boolean { return this.phase === "thrust"; }
  /** the thrust left, 0..1 */
  get fuel(): number { return Math.max(0, 1 - this.thrustUsed / THRUST_TIME); }

  /** Advance `dt` seconds in fixed game steps. `held`: the jump button as the scripts
   *  see it (their `up`, so 0 whenever they have no control); `wish`: the stick as a
   *  world-space direction (x, y), length 0..1; `requested`: the game asked for a jump
   *  this frame (the scripts' player.SetMoveState(TAKEOFF), which is what starts one).
   *  `held` alone never starts anything (see step). */
  update(dt: number, ground: GroundAt, held: boolean, jetPackEnable: boolean,
         wish: readonly [number, number] = [0, 0], requested = false): void {
    this.carry += dt;
    while (this.carry >= STEP) {
      this.carry -= STEP;
      // one request is one press: it goes to the first step only, or a slow frame
      // (several steps) would turn one press into a jump and a thrust
      this.step(ground, held, jetPackEnable, wish, requested);
      requested = false;
      this.time += STEP;
      this.health?.update(STEP, this.time);
    }
  }

  private step(groundAt: GroundAt, held: boolean, enable: boolean,
               wish: readonly [number, number], requested: boolean): void {
    // Only the scripts' request starts a jump or a thrust: A is not read by the movement
    // code (src/readable/movement.c, 0x4F9E0). gui_site_input_main_alien.lua turns the
    // press into siteMovement.Jump() -> SetMoveState(TAKEOFF), and an input object that
    // takes the press first (the ability selector under LT, a menu) means no request.
    // `held` (the scripts' `up`, read off the Game port whatever took the press) only
    // keeps a thrust going.
    const pressed = requested;
    if (this.phase === "ground") {
      this.vx = wish[0] * RUN_SPEED; this.vy = wish[1] * RUN_SPEED;
      this.x += this.vx * STEP; this.y += this.vy * STEP;
      if (pressed) { this.phase = "air"; this.vz = JUMP_SPEED; }
      else {
        const g = groundAt(this.x, this.y);
        if (g !== null) this.z = g;
        return;
      }
    } else if ((this.phase === "air" || this.phase === "coast") && pressed && enable && this.thrustUsed < THRUST_TIME) {
      this.phase = "thrust";
      this.liftoff = this.vz > CLIMB_SPEED;      // a jump still taking off
      if (this.liftoff) this.vz = 0;
      this.peaked = false;
    }
    if (this.phase === "thrust") {
      this.thrustUsed += STEP;
      if (!held || this.thrustUsed >= THRUST_TIME) { this.phase = "coast"; this.coastT = 0; }
      else if (this.vz < CLIMB_SPEED && !this.peaked) {
        this.vz += THRUST_ACCEL * STEP;
        if (!this.liftoff && this.vz >= CLIMB_SPEED) { this.vz = CLIMB_SPEED; this.peaked = true; }
        if (this.liftoff && this.vz >= LIFTOFF_PEAK) this.peaked = true;
      } else if (this.liftoff && !this.peaked) {
        this.vz += THRUST_ACCEL * STEP;
        if (this.vz >= LIFTOFF_PEAK) this.peaked = true;
      } else {
        this.peaked = true;
        this.vz = CLIMB_SPEED + (this.vz - CLIMB_SPEED) * Math.exp(-STEP / SETTLE_TIME);
      }
    }
    if (this.phase === "air") this.vz -= GRAVITY * STEP;
    else if (this.phase === "coast") {
      this.coastT += STEP;
      const k = Math.min(1, Math.max(0, (this.coastT - COAST_HOLD) / COAST_RAMP));
      this.vz -= (COAST_GRAVITY + (GRAVITY - COAST_GRAVITY) * k) * STEP;
    }
    this.vz = Math.max(this.vz, -MAX_FALL);
    this.recent[this.ri] = this.vz; this.ri = (this.ri + 1) & 3;
    // sideways in the air: toward the stick's speed for this phase
    const top = this.phase === "thrust" ? JET_SPEED : AIR_SPEED;
    const dx = wish[0] * top - this.vx, dy = wish[1] * top - this.vy;
    const d = Math.hypot(dx, dy), most = AIR_ACCEL * STEP;
    if (d <= most) { this.vx += dx; this.vy += dy; } else { this.vx += dx / d * most; this.vy += dy / d * most; }
    this.x += this.vx * STEP; this.y += this.vy * STEP; this.z += this.vz * STEP;
    const g = groundAt(this.x, this.y);
    if (g !== null && this.z <= g && this.vz <= 0) {
      this.z = g; this.vz = 0; this.phase = "ground"; this.thrustUsed = 0;
      this.health?.land(Math.min(...this.recent), this.time);
      this.recent.fill(0);
    }
  }
}
