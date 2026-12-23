// The lock (LT) and the mind scan (LT+A): the two abilities that own the targeting
// component, translated from the verified readable C (src/readable/powers.c: 0x4F6B0,
// 0x991A0, 0x97C90, 0x98050, 0x97D70, 0x9A6C0, 0x9A760, 0xA19F0, 0x99120, 0x98FA0,
// 0xA1A30, 0xA3C90) and the scan's states as read (0xA1A90 idle, 0xA16C0 the windup,
// 0xA1AF0 the read, 0xA1850 the end; the pulse and beam effects 0xA6920 and their
// tween 0x93D30).
//
// What drives it per frame (the game's order on farm_scan_cows): the owner's states and
// effects advance by dt, then the pad's edges are handled, then the targeting update.
//
// The scan, as the game runs it:
//   begin (A while locked on a creature): the counter = the target type's +0x508, the
//     first pulse, the pulse timer = config +0x1E4;
//   windup: the timer counts down while A is held (A's release sets it to -1; a press
//     fires a pulse and restarts it) and fires a pulse when it runs out; a pulse is an
//     effect whose tween runs at its record's rate (config +0x1EC's record, +0x74) and,
//     when it reaches 1, takes config +0x1E0 off the counter; at (or below) 1e-4 the read;
//   read: the thought is chosen and voiced, the beam runs at config +0x244's record's
//     rate, and the lock is let go (0x97D70); when the beam reaches 1, the end;
//   end: one update later the scan ends and the lock, if LT is still held, begins again.
// On the farm: a cow's +0x508 is 1 and the pulse rate 2, so 15 frames (0.5 s) of windup;
// the beam's rate 1, 30 frames (1.0 s) of read.
//
// What the page cannot answer and gives as inputs (see docs/targeting-plan.md,
// Follow-ups): whether the target is a creature (kind 0x54473A6E) and whether its own
// machine refuses (+0xBC vtable +0x48); the energy meter (character +0x370, drained by
// config +0x1E8 through 0x59560); the LT release's route through the input handler
// 0x9ECF0 (taken here to call the owner's end, not forced, as the probe showed).

import { f } from "./fastmath.ts";

export const ST_IDLE = 0xd08c8e0b, ST_ACTIVE = 0x12067e39, ST_READ = 0xf159a33f, ST_END = 0xe626bbfa;
const TINY = f(1e-4);            // 0x22F9A8, 0x22F31C
const GROUNDED = f(0.3);         // 0x225C40

/** the scan's timing, from its config and the two effect records it names */
export interface ScanTiming {
  /** +0x1E0: what a finished pulse takes off the counter */ readonly counterStep: number;
  /** +0x1E4: s between pulses while A is held */ readonly pulseEvery: number;
  /** +0x1E8: the energy meter's drain per s during the windup */ readonly meterDrain: number;
  /** the pulse effect's tween rate (the record named by +0x1EC, its +0x74) */ readonly pulseRate: number;
  /** the beam's tween rate (the record named by +0x244, its +0x74) */ readonly beamRate: number;
}

/** read the timing: `cfg` the scan's config record, `rateOf` an effect record's +0x74 by name CRC */
export function readScanTiming(cfg: DataView, at: number, rateOf: (crc: number) => number | undefined): ScanTiming | null {
  const fl = (o: number) => cfg.getFloat32(at + o, true);
  const pulseRate = rateOf(cfg.getUint32(at + 0x1ec, true) >>> 0), beamRate = rateOf(cfg.getUint32(at + 0x244, true) >>> 0);
  if (pulseRate === undefined || beamRate === undefined) return null;
  return { counterStep: fl(0x1e0), pulseEvery: fl(0x1e4), meterDrain: fl(0x1e8), pulseRate: f(pulseRate), beamRate: f(beamRate) };
}

/** 0x93D30: t grows by dt * rate up to 1 */
export class Tween {
  t = 0;
  readonly rate: number;
  constructor(rate: number) { this.rate = rate; }
  step(dt: number): void {
    if (!(this.t < 1)) return;
    let t = f(this.t + f(dt * this.rate));
    if (!(t < 1)) t = 1;
    this.t = t;
  }
  get done(): boolean { return !(this.t < 1); }
}

/** the scan's target as the page knows it */
export interface ScanTarget {
  readonly id: number;
  /** its type record's +0x508: how many pulses' worth the read takes */ readonly resistance: number;
  /** kind 0x54473A6E */ readonly creature: boolean;
  /** its machine at +0xBC says no (vtable +0x48) */ readonly refuses: boolean;
}

/** what the abilities ask of the targeting component */
export interface Component {
  /** +0x1BC */ readonly mode: number;
  /** +0x1C0 */ readonly request: number;
  /** 0x9FFF0 */ setMode(req: number): void;
}

export interface PowerInput {
  readonly dt: number;
  readonly lt: boolean;
  readonly a: boolean;
  /** the body's height over the ground ([char+0x130]+0x20) */ readonly height: number;
  /** the lock's target (the component's selection), if any */ readonly target: ScanTarget | undefined;
  /** the energy meter (character +0x370); the page has none and gives 1 */ readonly meter?: number;
}

export interface PowerEvents {
  /** the read began on this target (0xA1AF0's enter: the thought, its cue) */
  read?(target: ScanTarget): void;
}

interface Config { readonly lockAsks1: boolean; readonly lockAsks2: boolean }

type Owner = "lock" | "scan";

export class Powers {
  /** the component's owner (+0x58) */ owner: Owner = "lock";
  /** each ability's +0x34: it began targeting */ readonly locking = { lock: false, scan: false };
  lockState = ST_IDLE;
  scanState = ST_IDLE;
  /** the scan's +0xC0 */ counter = 0;
  /** the scan's +0xB8, the pulse timer */ pulseTimer = -1;
  /** the scan's +0xFC */ endTimer = 0;
  /** the scan's target (its +0x38) */ scanTarget: ScanTarget | undefined;
  /** the pulses running, and the beam */ readonly pulses: Tween[] = [];
  beam: Tween | null = null;
  private lastLt = false;
  private lastA = false;

  readonly timing: ScanTiming;
  readonly configs: { lock: Config; scan: Config };
  readonly events: PowerEvents;
  constructor(timing: ScanTiming, configs: { lock: Config; scan: Config }, events: PowerEvents = {}) {
    this.timing = timing; this.configs = configs; this.events = events;
  }

  /** the beam is on (the read state) */
  get reading(): boolean { return this.scanState === ST_READ; }

  /** one frame */
  frame(inp: PowerInput, comp: Component): void {
    const dt = f(inp.dt);
    // the owner's states and effects
    if (this.owner === "scan" && this.locking.scan) this.scanUpdate(dt, inp, comp);
    // the pad's edges
    const lt = inp.lt, a = inp.a;
    if (lt && !this.lastLt && this.owner === "lock") this.lockTryBegin(inp, comp);
    if (!lt && this.lastLt) {
      if (this.owner === "lock") this.lockEnd(false, comp); else this.scanEnd(false, inp, comp);
    }
    if (a && !this.lastA) {
      if (this.owner === "lock" && this.lockState === ST_ACTIVE) this.handOver(inp, comp);
      else if (this.owner === "scan" && this.scanState === ST_ACTIVE) { this.pulse(); this.pulseTimer = this.timing.pulseEvery; }
    }
    if (!a && this.lastA && this.owner === "scan" && this.scanState === ST_ACTIVE) this.pulseTimer = -1;
    this.lastLt = lt; this.lastA = a;
  }

  /** 0x97C90 */
  private beginTarget(who: Owner, comp: Component): boolean {
    this.locking[who] = true;                      // +0xC5 / +0xC8 are set in both configs
    const c = this.configs[who];
    if (c.lockAsks1) comp.setMode(1); else if (c.lockAsks2) comp.setMode(2);
    return this.locking[who];
  }

  /** 0x98050 */
  private endTarget(who: Owner, force: boolean, comp: Component): void {
    if (!this.locking[who] && !force) return;
    this.locking[who] = false;
    if (this.owner === who && comp.mode && !comp.request) comp.setMode(0);
    if (who === "scan") this.scanTarget = undefined;
  }

  /** 0x97D70 */
  private dropLock(who: Owner, comp: Component): void {
    if (this.owner === who && comp.mode && !comp.request) comp.setMode(0);
  }

  /** 0x9A6C0 */
  private lockTryBegin(inp: PowerInput, comp: Component): boolean {
    if (f(inp.height) > GROUNDED) { this.lockState = ST_IDLE; return false; }
    this.beginTarget("lock", comp);
    this.lockState = ST_ACTIVE;
    return true;
  }

  /** 0x9A760 */
  private lockEnd(force: boolean, comp: Component): void {
    if (!this.locking.lock && !force) { this.endTarget("lock", force, comp); return; }
    this.lockState = ST_IDLE;
    this.endTarget("lock", force, comp);
  }

  /** 0x9A380, A on the lock: the scan takes over on the lock's target */
  private handOver(inp: PowerInput, comp: Component): void {
    const t = inp.target;
    // no target: the refusal sound (config +0x3C). Not a creature, or one that
    // refuses: the game hands over and the scan fails to begin (0xA3C90); what then
    // gives the component back is not read yet, so the page keeps the lock.
    if (!t || !t.creature || t.refuses) return;
    this.owner = "scan";                            // 0x9D440
    this.scanTarget = t;
    this.scanTryBegin(t, inp, comp);
    this.lockEnd(true, comp);
  }

  /** 0xA3C90 */
  private scanTryBegin(t: ScanTarget, inp: PowerInput, comp: Component): boolean {
    if (t.creature && !t.refuses && this.beginTarget("scan", comp)) {
      this.scanState = ST_ACTIVE;
      this.scanWindupEnter(t);
      this.pulse();
      this.pulseTimer = this.timing.pulseEvery;
      return true;
    }
    this.scanEnd(true, inp, comp);
    return false;
  }

  /** 0xA16C0's enter */
  private scanWindupEnter(t: ScanTarget): void {
    this.counter = f(t.resistance);
  }

  /** 0xA1290 / 0x99A10: a pulse */
  private pulse(): void { this.pulses.push(new Tween(this.timing.pulseRate)); }

  /** the scan's update: its state (the machine's tick), then its pulses (0x99C90) */
  private scanUpdate(dt: number, inp: PowerInput, comp: Component): void {
    switch (this.scanState) {
      case ST_ACTIVE:                               // 0xA16C0
        if (dt > TINY) {
          if (this.pulseTimer > 0) {
            this.pulseTimer = f(this.pulseTimer - dt);
            if (this.pulseTimer < TINY) { this.pulse(); this.pulseTimer = this.timing.pulseEvery; }
          }
          if ((inp.meter ?? 1) < TINY) { this.scanEnd(true, inp, comp); return; }
        }
        break;
      case ST_READ:                                 // 0xA1AF0
        if (this.beam) {
          this.beam.step(dt);
          if (this.beam.done) { this.scanState = ST_END; this.endTimer = 0; }
        }
        break;
      case ST_END:                                  // 0xA1850
        if (dt > TINY) {
          this.endTimer = f(this.endTimer - dt);
          if (this.endTimer < 0) { this.scanEnd(true, inp, comp); return; }
        }
        break;
    }
    for (let i = 0; i < this.pulses.length; i++) {
      const p = this.pulses[i]!;
      p.step(dt);
      if (p.done) { this.pulses.splice(i--, 1); this.scanCounter(comp); }
    }
  }

  /** 0x99120 */
  private scanCounter(comp: Component): void {
    if (!(this.counter > 0)) return;
    this.counter = f(this.counter - this.timing.counterStep);
    if (this.counter <= TINY) this.scanGoto(ST_READ, comp);
  }

  /** 0xA19F0 */
  private scanGoto(st: number, comp: Component): void {
    if (this.scanState === st) return;
    this.scanState = st;
    if (st === ST_READ) {                           // 0xA1AF0's enter
      this.beam = new Tween(this.timing.beamRate);
      if (this.scanTarget) this.events.read?.(this.scanTarget);
      this.dropLock("scan", comp);
    }
  }

  /** 0xA1A30, then 0x98FA0 */
  private scanEnd(force: boolean, inp: PowerInput, comp: Component): void {
    const st = this.scanState;
    if (!force && st !== ST_IDLE && st !== ST_ACTIVE) return;
    if (!this.locking.scan) return;
    this.scanState = ST_IDLE;                       // 0xA1A90's enter
    this.pulseTimer = -1;
    this.pulses.length = 0; this.beam = null;
    const wasOwner = this.owner === "scan";
    this.endTarget("scan", force, comp);
    if (wasOwner) {
      this.owner = "lock";                          // 0x9D440
      if (inp.lt) this.lockTryBegin(inp, comp);     // the lock's +0x9C: it still wants to
    }
  }
}
