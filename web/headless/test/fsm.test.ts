// The ability state machine's step (fsmTick, 0x991A0) on a small guest memory.
import { test } from "node:test";
import assert from "node:assert/strict";
import { fsmTick, MSG, type Guest } from "../src/jetpackMovement.ts";

const FSM = 0x100, OWNER = 0x800, A = 0x200, B = 0x210, C = 0x220, DT = 0x3d088889;

/** Three states whose handlers are 0xa0, 0xb0 and 0xc0; `onCall` runs in place of each. */
function machine(onCall: (g: Guest, fn: number, msg: number) => void) {
  const mem = new DataView(new ArrayBuffer(0x1000));
  const calls: [number, number, number, number][] = [];
  const g = {
    u32: (a: number) => mem.getUint32(a, true),
    setU32: (a: number, v: number) => mem.setUint32(a, v, true),
    u8: (a: number) => mem.getUint8(a),
    setU8: (a: number, v: number) => mem.setUint8(a, v),
    call: (fn: number, ecx: number, args: number[]) => {
      calls.push([fn, ecx, args[0]!, args[1]!]);
      onCall(g as unknown as Guest, fn, args[0]!);
      return 0;
    },
  };
  [A, B, C].forEach((rec, i) => { g.setU32(rec + 8, 0xa0 + 0x10 * i); g.setU32(rec + 12, 4 * i); });
  g.setU32(FSM + 0xc, A);
  g.setU32(FSM + 0x10, B);
  return { g: g as unknown as Guest, calls };
}

test("a pending state: exit the old one, enter the new one, update it", () => {
  const { g, calls } = machine(() => {});
  fsmTick(g, FSM, OWNER, DT);
  assert.deepEqual(calls, [
    [0xa0, OWNER, MSG.EXIT, 0], [0xb0, OWNER + 4, MSG.ENTER, 0], [0xb0, OWNER + 4, MSG.PROCESS, DT]]);
  assert.deepEqual([g.u32(FSM + 8), g.u32(FSM + 0xc), g.u32(FSM + 0x10)], [A, B, 0]);
});

test("the state asked for while leaving is the one entered", () => {
  const { g, calls } = machine((m, _fn, msg) => { if (msg === MSG.EXIT) m.setU32(FSM + 0x10, C); });
  fsmTick(g, FSM, OWNER, DT);
  assert.deepEqual(calls.map((c) => c[0]), [0xa0, 0xc0, 0xc0]);
  assert.deepEqual([g.u32(FSM + 8), g.u32(FSM + 0xc), g.u32(FSM + 0x10)], [A, C, 0]);
});

test("a state asked for while entering waits for the next step", () => {
  const { g, calls } = machine((m, _fn, msg) => { if (msg === MSG.ENTER) m.setU32(FSM + 0x10, C); });
  fsmTick(g, FSM, OWNER, DT);
  assert.deepEqual(calls.map((c) => c[2]), [MSG.EXIT, MSG.ENTER]);
  assert.equal(g.u32(FSM + 0x10), C);
});
