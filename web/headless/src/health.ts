// The player character's health, fall damage and regeneration, from the game's code.
//
// * Health is the damage component's +0x1C (the character's +0xBC component, so the
//   character's +0xD8), its maximum +0x20 (vtable +8 and +0xC read them). Crypto's is
//   60 of 60 on the farm (read from the running game; where 60 comes from is not
//   traced yet).
// * Changing it (0x106280): health + amount, clamped to [0, max]; a result below
//   0.0001 is set to 0.
// * Changing it by an amount (0x106A00, readable C character_change_health): a
//   gain goes straight onto the pool; a loss is sent through the take-damage
//   chain as a hit, so it restarts the regeneration wait. Zero or NaN does nothing.
// * SetHealth from the scripts (0x106A80, character_set_health_fraction) takes a
//   fraction of the maximum, clamped to [0, 1] (NaN as 0), and changes health by
//   fraction x max - health.
// * Clamping (0x106280) is readable C health_change, verified by the shadow harness.
// * Fall damage (0x051BE0, on landing): the movement keeps the last four frames'
//   vertical speeds (a ring at +0x2DC, stride 12). If the most negative of them, and
//   0, is at or below -[type +0x2A0] (10 for Crypto), it damages by [type +0x2A8] +
//   random x [type +0x2AC] (20 + 0 for Crypto), through 0x07E8B0 -> 0x106F20.
//   Measured: every jetpack landing (10.5 per second) cost exactly 20.
// * Regeneration (0x085A60, each frame): while health is below the maximum and more
//   than 7 s (0x22DD54) of game time have passed since the last damage, it heals
//   max x dt x 0.5 (0x225C3C), i.e. a full bar in 2 s. Measured: 1 per frame from 7.0 s
//   after a landing, on the ground and in the air.

export const MAX_HEALTH = 60;
export const FALL_DAMAGE_SPEED = 10;
export const FALL_DAMAGE = 20;
export const REGEN_DELAY = 7;
export const REGEN_RATE = 0.5;
const EPSILON = 0.0001;

export class Health {
  value: number;
  max: number;
  /** game time of the last damage */
  lastDamage = -Infinity;
  /** the game time update() last saw: when a binding changes health */
  now = 0;

  constructor(max = MAX_HEALTH) { this.max = max; this.value = max; }

  /** 0x0120E0, the character's vtable +0x50: health / max, as GetHealthFrac answers */
  get frac(): number { return this.value / this.max; }

  /** 0x106280: add `amount` (negative to damage), clamped to [0, max] */
  add(amount: number): void {
    let h = this.value + amount;
    if (h < 0) h = 0;
    if (h > this.max) h = this.max;
    this.value = h < EPSILON ? 0 : h;
  }

  damage(amount: number, now: number): void {
    this.add(-amount);
    this.lastDamage = now;
  }

  /** 0x106A00: a gain heals, a loss is damage (through the take-damage chain in the
   *  game; its type multiplier is 1 for everything that reaches here so far) */
  change(amount: number, now = this.now): void {
    if (amount > 0) this.add(amount);
    else if (amount < 0) this.damage(-amount, now);
  }

  /** 0x106A80: what the scripts' SetHealth does */
  setFraction(fraction: number, now = this.now): void {
    const f = fraction > 0 ? Math.min(fraction, 1) : 0;
    this.change(Math.fround(Math.fround(f * this.max) - this.value), now);
  }

  /** a landing whose fastest fall over the last four frames was `fall` (negative) */
  land(fall: number, now: number): void {
    if (Math.min(fall, 0) <= -FALL_DAMAGE_SPEED) this.damage(FALL_DAMAGE, now);
  }

  /** 0x085A60, once a frame */
  update(dt: number, now: number): void {
    this.now = now;
    if (this.value < this.max && now - this.lastDamage > REGEN_DELAY) this.add(this.max * dt * REGEN_RATE);
  }
}
