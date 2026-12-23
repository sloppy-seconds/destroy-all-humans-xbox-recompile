// Locomotion: which walk / jog / run clips the character plays, and how fast.
//
// TS from the readable C, src/readable/locomotion.c:
//   speed_band_select   0x000883A0   -> speedBandSelect
//   locomotion_drive    0x00056DC0   -> locomotionDrive
// and the edges of the two animation states that run it, read from their handlers:
//   0x000537E0 (state 0x14, standing)    leaves when speed > band0.lower + margin
//   0x00057220 (state 0x1E, locomotion)  enter: band := none; update: drive, then
//                                        leave when speed < band0.lower
// The speed is the owner's smoothed horizontal speed (owner+0x2A0): blend_toward
// (0x0005BC30, timing.c) at rate record+0x1D8 per second, scale 1.0 (constructor
// 0x000520F0), toward |(vx, vy)| - message_simulate, movement_owner.c.
//
// Everything here reads the character type record (type 0x1D9D48EC, the entry named
// after the skin), the same bytes the game reads: no number in this file is ours.
//
// Not ported, and so not modelled (not defaulted - the branch is absent):
//   - the turn clause of both edges (|owner+0x14| against 1e-4), whose producer is
//     0x00051270 (issues/001, unverified): turning on the spot does not enter
//     locomotion on the page;
//   - the alternate table (owner+0x2C), the alternate names (0x00080740), the name
//     remap (0x000809D0), the carry override (0x0009D6B0) and the secondary animator
//     (character+0x2FC). In the walking capture none of them was active: every clip
//     the locomotion drive started was a primary name from the +0x2E8 table.

export interface SpeedBand {
  /** channel 0 and channel 1 clip names */
  readonly clips: readonly [number, number];
  /** the speed the clips were authored at: rate = speed / this */
  readonly naturalSpeed: number;
  /** the lowest speed the band covers */
  readonly lowerSpeed: number;
}

export interface SpeedBandTable {
  readonly bands: readonly SpeedBand[];
  /** hysteresis above the next band's lower */
  readonly margin: number;
  readonly count: number;
}

export interface LocomotionType {
  /** record+0x1D8: the speed blend's rate per second */
  readonly speedBlendRate: number;
  /** record+0x2E8: the band table the on-foot character drives */
  readonly bands: SpeedBandTable;
}

const RECORD_BANDS = 0x2e8;
const RECORD_SPEED_BLEND = 0x1d8;
const BAND_SIZE = 0x18;
export const BAND_NONE = 1000;

/** read it from the record that starts at `at` */
export function readLocomotionType(dv: DataView, at: number): LocomotionType {
  const u = (o: number) => dv.getUint32(at + o, true);
  const f = (o: number) => dv.getFloat32(at + o, true);
  const bands: SpeedBand[] = [];
  for (let i = 0; i < 4; i++) {
    const b = RECORD_BANDS + i * BAND_SIZE;
    bands.push({ clips: [u(b), u(b + 4)], naturalSpeed: f(b + 0x10), lowerSpeed: f(b + 0x14) });
  }
  return {
    speedBlendRate: f(RECORD_SPEED_BLEND),
    bands: { bands, margin: f(RECORD_BANDS + 0x60), count: dv.getInt32(at + RECORD_BANDS + 0x64, true) },
  };
}

const fr = Math.fround;

/**
 * speed_band_select (0x000883A0): keep `current` while lower[current] < speed <=
 * lower[current + 1] + margin (the last band has no top; NaN keeps it), otherwise the
 * highest band whose lower is at or below the speed - -1 below band 0.
 */
export function speedBandSelect(t: SpeedBandTable, current: number, speed: number): number {
  const lower = t.bands[current]?.lowerSpeed ?? NaN;
  const upper = current + 1 < t.count ? fr(t.bands[current + 1].lowerSpeed + t.margin) : 3.4028234663852886e38;
  if (Number.isNaN(speed)) return current;
  if (speed > lower && speed <= upper) return current;
  if (Number.isNaN(lower) && speed <= upper) return current;
  for (let i = 0; i < t.count; i++) if (speed < t.bands[i].lowerSpeed) return i - 1;
  return t.count - 1;
}

/** what the drive needs of the animator: the page's PairAnim implements it */
export interface LocomotionChannels {
  /** 0x0007DDE0: start `name` on channel `idx` unless it is already there (or
   *  `force`), at `startFrac` of its duration; true if it started */
  assert(idx: number, name: number, startFrac: number, force: boolean): boolean;
  /** 0x00028220: the channel's time / its clip's duration */
  phase(idx: number): number;
  /** 0x0007DED0: the channel's playback rate */
  setRate(idx: number, rate: number): void;
  /** 0x0007DF20: the channel's time := frac * duration */
  setPhase(idx: number, frac: number): void;
}

/**
 * locomotion_drive (0x00056DC0), the on-foot case (see the header): pick the band for
 * `speed`, assert its pair (a band change starts the new clips at the old one's phase,
 * and channel 1 restarts with channel 0), channel 0 at speed / natural speed, channel 1
 * the same while the two halves are within 0.1 of a cycle, faster to catch up when not.
 * `state.band` is owner+0x1BC; returns the band, -1 below band 0.
 */
export function locomotionDrive(type: LocomotionType, state: { band: number }, speed: number,
  ch: LocomotionChannels, force = false): number {
  const t = type.bands;
  const current = state.band === BAND_NONE ? 0 : state.band;
  const band = speedBandSelect(t, current, speed);
  if (band < 0) return band;
  const b = t.bands[band];
  const startFrac = state.band !== BAND_NONE ? fr(ch.phase(0)) : 0;
  state.band = band;

  const started0 = ch.assert(0, b.clips[0], startFrac, force);
  ch.assert(1, b.clips[1], startFrac, started0);

  const ratio = fr(speed / b.naturalSpeed);
  ch.setRate(0, ratio);
  const p0 = fr(ch.phase(0));
  let d = Math.abs(fr(ch.phase(1) - p0));
  if (!(d <= 0.5) && !Number.isNaN(d)) d = fr(1 - d);       // the short way round
  if (d < 0.1) { ch.setRate(1, ratio); return band; }
  if (!(d < 2)) { ch.setPhase(1, p0); ch.setRate(1, ratio); return band; }
  const gain = fr(fr(15 * d) * ratio), twice = fr(ratio + ratio);
  ch.setRate(1, gain <= twice || Number.isNaN(gain) ? gain : twice);
  return band;
}

/**
 * The standing / locomotion states around the drive (0x000537E0 and 0x00057220), and
 * the speed they read. `update` once per game frame with the body's horizontal speed;
 * `moving` says which state the character is in.
 */
export class Locomotion {
  readonly type: LocomotionType;
  /** owner+0x2A0: the smoothed horizontal speed (blend_toward, k = clamp(rate dt, 0, 1)) */
  speed = 0;
  /** in state 0x1E (locomotion) rather than 0x14 (standing) */
  moving = false;
  /** owner+0x1BC */
  readonly state = { band: BAND_NONE };

  constructor(type: LocomotionType) { this.type = type; }

  /** smooth the speed toward `horizSpeed` (message_simulate, before the state
   *  machine runs), then the standing state's edge (0x537E0 on update) */
  update(dt: number, horizSpeed: number, onGround = true): void {
    const k = Math.min(Math.max(fr(fr(this.type.speedBlendRate * dt) * 1.0), 0), 1);
    this.speed = fr(fr((1 - k) * this.speed) + fr(k * horizSpeed));
    // the air states are other states of the same machine: neither of these two runs
    if (!onGround) { this.moving = false; return; }
    if (!this.moving && this.speed > fr(this.type.bands.margin + this.type.bands.bands[0].lowerSpeed)) {
      this.moving = true;
      this.state.band = BAND_NONE;                 // 0x57220 on enter
    }
  }

  /** the locomotion state's update (0x57220): drive, then leave below band 0's lower.
   *  Returns false when it left, so the caller hands the figure back to standing. */
  drive(ch: LocomotionChannels): boolean {
    if (!this.moving) return false;
    locomotionDrive(this.type, this.state, this.speed, ch);
    if (this.speed < this.type.bands.bands[0].lowerSpeed) this.moving = false;
    return this.moving;
  }
}
