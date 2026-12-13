// The alien weapon's power meter (the zap gun's charge), from the game's code.
//
// The weapon object keeps power (+0x18, 0..1) and a state (+0x1C0); its type record
// gives the rates. Values read from the running game for the farm's first on-foot
// weapon: drain 0.25/s (type +0x40), recharge 0.6/s (+0x44), 1.0 needed to start
// (+0x48), a damage tick every 0.3 s (0x225C40), arc phase speed 5 (+0x6C).
//
// * Starting a burst (0x0A8130): only at power >= the start threshold; it then
//   spends 5 frames' worth of drain at once (drain x frame dt x 5, 0x225C38) and the
//   state becomes FIRING. Below the threshold it plays a "dry" sound and fails.
// * While firing (0x0A9220, each update): with the trigger held and power > 0,
//   power -= drain x dt, clamped to [0, 1] (skipped while infinite ammo is on: the
//   byte at 0x2867AC); every 0.3 s of firing it deals a damage tick (0x0A8E80).
//   When the trigger is up or power is 0, a FIRING weapon becomes STOPPED.
// * Releasing (0x0A8580): the effects stop and the state becomes RECHARGING (a new
//   weapon starts RECHARGING too, 0x0A8A10).
// * Recharging (0x0A8260, the message handler, message 0xCFB61F0B carrying dt):
//   power += recharge x dt, clamped to [0, 1]; at 1 the state becomes READY.
//   Readable C weapon_message, verified by the shadow harness.
// Measured on farm_zap: a full burst drains in 3.9 s (116 frames at 30 Hz) and
// recharges in 1.7 s, in steps of 0.02: single-precision sums reach 0.9999996 after
// 50 frames and 1 after 51 (the game wrote both).

export const WeaponState = { Ready: 0, Firing: 1, Stopped: 2, Recharging: 3 } as const;
export type WeaponState = (typeof WeaponState)[keyof typeof WeaponState];

/** the weapon's type record (the weapon object's +0x10; weapons.c WeaponType) */
export interface WeaponType {
  /** +0x40 */ readonly drainPerSec: number;
  /** +0x44 */ readonly rechargePerSec: number;
  /** +0x48 */ readonly powerToStart: number;
}

/** read it from the record that starts at `at` (which record a weapon uses is the
 *  scripts' choice: they equip it by name) */
export function readWeaponType(dv: DataView, at: number): WeaponType {
  const fl = (o: number) => dv.getFloat32(at + o, true);
  return { drainPerSec: fl(0x40), rechargePerSec: fl(0x44), powerToStart: fl(0x48) };
}
export const DAMAGE_TICK = 0.3;
const START_FRAMES = 5;

const f32 = Math.fround;
function clamp01(v: number): number { return v > 0 ? (v <= 1 ? v : 1) : 0; }

export class AlienWeapon {
  power = 1;
  state: WeaponState = WeaponState.Recharging;
  /** seconds of firing since the last damage tick (+0x1C4) */
  tickTimer = 0;
  /** damage ticks dealt (stands in for 0x0A8E80, which is not traced yet) */
  ticks = 0;
  infiniteAmmo = false;

  readonly type: WeaponType;
  constructor(type: WeaponType) { this.type = type; }

  /** 0x0A8130: the trigger goes down. `frameDt` is the clock's frame time. */
  startFiring(frameDt: number): boolean {
    if (this.power < this.type.powerToStart) return false;
    this.tickTimer = 0;
    this.state = WeaponState.Firing;
    this.power = clamp01(f32(this.power - f32(f32(f32(this.type.drainPerSec) * f32(frameDt)) * START_FRAMES)));
    return true;
  }

  /** 0x0A9220: once an update while the weapon is out */
  update(dt: number, triggerHeld: boolean): void {
    if (this.state !== WeaponState.Firing) return;
    if (!triggerHeld || !(this.power > 0)) { this.state = WeaponState.Stopped; return; }
    if (!this.infiniteAmmo) this.power = clamp01(f32(this.power - f32(dt * this.type.drainPerSec)));
    this.tickTimer = f32(this.tickTimer + dt);
    if (this.tickTimer > DAMAGE_TICK) { this.ticks++; this.tickTimer = 0; }
  }

  /** 0x0A8580: the trigger comes up */
  stopFiring(): void { this.state = WeaponState.Recharging; }

  /** 0x0A8260, message 0xCFB61F0B: the recharge step */
  recharge(dt: number): void {
    if (this.state !== WeaponState.Recharging) return;
    const v = clamp01(f32(f32(f32(this.type.rechargePerSec) * f32(dt)) + this.power));
    this.power = v;
    if (v >= 1) this.state = WeaponState.Ready;
  }
}
