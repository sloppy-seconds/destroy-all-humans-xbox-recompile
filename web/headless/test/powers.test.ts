// The lock and scan abilities (src/powers.ts) on the pad sequence of farm_scan_cows,
// against the state changes the game made there (DAH_POWERS_LOG, 200 s window: the
// original and the readable C gave the same 24 changes from loop 3900 on).
import { test } from "node:test";
import assert from "node:assert/strict";
import { f } from "../src/fastmath.ts";
import { Powers, Tween, ST_IDLE, ST_ACTIVE, ST_READ, ST_END, type Component, type ScanTarget } from "../src/powers.ts";

/** the farm's scan timing: the configs' values and the two effect records' rates (the disc) */
const FARM = { counterStep: 1, pulseEvery: 1, meterDrain: f(-0.8), pulseRate: 2, beamRate: 1 };
const CONFIGS = { lock: { lockAsks1: true, lockAsks2: false }, scan: { lockAsks1: false, lockAsks2: true } };
const COW: ScanTarget = { id: 7, resistance: 1, creature: true, refuses: false };

class FakeComponent implements Component {
  mode = 0; request = 0;
  readonly calls: [number, number][] = [];
  loop = 0;
  setMode(req: number): void {
    this.calls.push([this.loop, req]);
    this.mode = req === 0 ? 0 : req === 1 ? 3 : this.mode || 2;
  }
}

/** run the probed pad from loop 3940 to 4600; the changes as [loop, ability, from, to] */
function runFarm(target: ScanTarget = COW) {
  const dt = f(1 / 30);
  const comp = new FakeComponent();
  const reads: number[] = [];
  const p = new Powers(FARM, CONFIGS, { read: () => reads.push(comp.loop) });
  const changes: [number, string, number, number][] = [];
  let last = { lock: p.lockState, scan: p.scanState };
  for (let loop = 3940; loop <= 4600; loop++) {
    comp.loop = loop;
    const lt = loop >= 3943 && loop < 4588;
    const a = (loop >= 4197 && loop < 4205) || (loop >= 4497 && loop < 4505);
    p.frame({ dt, lt, a, height: 0, target: lt ? target : undefined }, comp);
    if (p.lockState !== last.lock) changes.push([loop, "lock", last.lock, p.lockState]);
    if (p.scanState !== last.scan) changes.push([loop, "scan", last.scan, p.scanState]);
    last = { lock: p.lockState, scan: p.scanState };
  }
  return { changes, comp, reads, p };
}

test("the tween's frame counts at 30 Hz: 15 at rate 2, 30 at rate 1 (the game's)", () => {
  for (const [rate, n] of [[2, 15], [1, 30]] as const) {
    const t = new Tween(rate);
    let k = 0;
    while (!t.done) { t.step(f(1 / 30)); k++; }
    assert.equal(k, n);
  }
});

test("farm_scan_cows: the game's state changes, on the game's loops", () => {
  const { changes, reads } = runFarm();
  // (the scan's state merges what the game's single machine does within one loop:
  //  4243's end then idle shows as END -> IDLE, and the lock's begin on the same loop)
  assert.deepEqual(changes, [
    [3943, "lock", ST_IDLE, ST_ACTIVE],
    [4197, "lock", ST_ACTIVE, ST_IDLE],
    [4197, "scan", ST_IDLE, ST_ACTIVE],
    [4212, "scan", ST_ACTIVE, ST_READ],
    [4242, "scan", ST_READ, ST_END],
    [4243, "lock", ST_IDLE, ST_ACTIVE],
    [4243, "scan", ST_END, ST_IDLE],
    [4497, "lock", ST_ACTIVE, ST_IDLE],
    [4497, "scan", ST_IDLE, ST_ACTIVE],
    [4512, "scan", ST_ACTIVE, ST_READ],
    [4542, "scan", ST_READ, ST_END],
    [4543, "lock", ST_IDLE, ST_ACTIVE],
    [4543, "scan", ST_END, ST_IDLE],
    [4588, "lock", ST_ACTIVE, ST_IDLE],
  ]);
  assert.deepEqual(reads, [4212, 4512]);
});

test("the abilities' lock requests: LT asks mode 1, the scan 2, the read lets go", () => {
  const { comp } = runFarm();
  assert.deepEqual(comp.calls.slice(0, 4), [[3943, 1], [4197, 2], [4212, 0], [4243, 1]]);
  assert.deepEqual(comp.calls.at(-1), [4588, 0]);
});

test("a type with more resistance needs more pulses: a second A in the windup gives one", () => {
  // resistance 2: the first pulse ends at 4212 with the counter at 1, and A's release at
  // 4205 stopped the pulse timer; the windup waits until the second tap (4497) fires
  // the second pulse, which ends 15 loops later
  const { reads, changes } = runFarm({ ...COW, resistance: 2 });
  assert.deepEqual(reads, [4512]);
  assert.deepEqual(changes.slice(0, 4), [
    [3943, "lock", ST_IDLE, ST_ACTIVE], [4197, "lock", ST_ACTIVE, ST_IDLE],
    [4197, "scan", ST_IDLE, ST_ACTIVE], [4512, "scan", ST_ACTIVE, ST_READ],
  ]);
});

test("the lock waits for the body near the ground", () => {
  const comp = new FakeComponent();
  const p = new Powers(FARM, CONFIGS);
  p.frame({ dt: f(1 / 30), lt: true, a: false, height: 0.5, target: COW }, comp);
  assert.equal(p.lockState, ST_IDLE);
  assert.deepEqual(comp.calls, []);
});
