// The player character's vertical motion: standing on the ground, the jump, and the
// jetpack. A model fitted to the game, not its code: the recompiled game was driven
// onto the farm and Crypto's height read from memory once per game frame while the
// A button was pressed and held (game time from [[0x286768]+0xC], which steps
// exactly 1/30 s a frame). What each number rests on:
//
//   GRAVITY 9.8        the character type record's -9.8 (+0x1CC on the farm's player
//                      type); a jump's upward speed falls 0.327 per frame
//   JUMP_SPEED 6       the type record's 6 (+0x1D4); with 30 Hz semi-implicit Euler
//                      it gives the measured apex, 1.737 above the ground
//   CLIMB_SPEED 3.5    the type record's 3.5 (+0x260 and +0x290); the jetpack's steady
//                      climb measured 3.48 to 3.51 per second
//   the spool-up       from the press, upward speed dropped to 0, then +12/s/s to 4.35, then easing to 3.5
//                      (time constant 0.35 s); fitted to two flights
//   THRUST_TIME 3.2    the longest thrust: held 10 game seconds, the climb still ended
//                      3.2 s after it began, twice, the same to the frame
//   the coast          after the thrust ends, gravity of 3.9 for 0.6 s, then rising
//                      to 9.8 over 1.3 s; fitted to the same two flights
//   MAX_FALL 10.5      the fall speed it settled at, 10.45 to 10.51
//
// Rules seen: A on the ground jumps; A pressed again in the air starts the jetpack
// while the character's jetpack flag is set (the player.SetJetPackEnable byte, read
// by the jump button's handler 0x05501E). Releasing A ends the thrust. Holding A on
// the ground after a flight does nothing: it takes a new press. After 8.7 s on the
// ground a second flight was the same as the first.
//
// Not known: the thrust's fuel and how fast it refills (here it refills on landing;
// only a full refill after 8.7 s was seen), the climb's small periodic dips (about
// every 0.4 s), the jetpack's horizontal speed, and what decides the coast's shape.

export const STEP = 1 / 30;
export const GRAVITY = 9.8;
export const JUMP_SPEED = 6;
export const CLIMB_SPEED = 3.5;
export const SPOOL_ACCEL = 12;
export const SPOOL_PEAK = 4.35;
export const SETTLE_TIME = 0.35;
export const THRUST_TIME = 3.2;
export const COAST_GRAVITY = 3.9, COAST_HOLD = 0.6, COAST_RAMP = 1.3;
export const MAX_FALL = 10.5;

export type Phase = "ground" | "air" | "thrust" | "coast";

export class Body {
  z: number;
  vz = 0;
  phase: Phase = "ground";
  /** seconds of thrust used since the last landing */
  thrustUsed = 0;
  private spooled = false;
  private coastT = 0;
  private wasHeld = false;
  private carry = 0;

  constructor(z: number) { this.z = z; }

  /** Advance `dt` seconds in fixed game steps. `ground`: the height of the ground
   *  under the character, or null for none; `held`: the A button. */
  update(dt: number, ground: number | null, held: boolean, jetPackEnable: boolean): void {
    this.carry += dt;
    while (this.carry >= STEP) {
      this.carry -= STEP;
      this.step(ground, held, jetPackEnable);
    }
  }

  get jetting(): boolean { return this.phase === "thrust"; }

  private step(ground: number | null, held: boolean, enable: boolean): void {
    const pressed = held && !this.wasHeld;
    this.wasHeld = held;
    if (this.phase === "ground") {
      if (pressed) { this.phase = "air"; this.vz = JUMP_SPEED; }
      else { if (ground !== null) this.z = ground; return; }
    } else if (this.phase === "air" && pressed && enable && this.thrustUsed < THRUST_TIME) {
      this.phase = "thrust";
      this.vz = Math.min(this.vz, 0);   // a jump's upward speed is dropped (measured); a fall's kept (not seen)
      this.spooled = false;
    }
    if (this.phase === "thrust") {
      this.thrustUsed += STEP;
      if (!held || this.thrustUsed >= THRUST_TIME) { this.phase = "coast"; this.coastT = 0; }
      else if (!this.spooled) {
        this.vz += SPOOL_ACCEL * STEP;
        if (this.vz >= SPOOL_PEAK) this.spooled = true;
      } else {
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
    this.z += this.vz * STEP;
    if (ground !== null && this.z <= ground && this.vz <= 0) {
      this.z = ground; this.vz = 0; this.phase = "ground"; this.thrustUsed = 0;
    }
  }
}
