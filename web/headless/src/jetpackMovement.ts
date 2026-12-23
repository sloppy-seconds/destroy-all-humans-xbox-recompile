// The jetpack's movement object, from the trace-verified readable C:
//
//   messageHandler   0x0004F800  movement_message         src/readable/movement.c
//   jumpRequest      0x0004F9E0  movement_jump_request    src/readable/movement.c
//   thrustStep       0x0004FC30  movement_thrust_step     src/readable/movement.c
//   ownerMove        0x00054680  movement_owner_move      src/readable/movement_owner.c
//   thrustBandUpdate 0x0004F5C0  movement_thrust_band_update  src/readable/movement_states.c
//   the seven state handlers 0x0004F7D0..0x000505E0, putAway 0x0004FB50,
//   shutdown 0x0004FBA0                                    src/readable/movement_states.c
//
// Written over guest addresses, exactly as the C is: every field is read and written
// through `Guest`, and every routine the C reaches through guest_call goes through
// `Guest.call`. That is what lets `tools/jetpack-replay.ts` check each routine against
// the game the way DAH_READABLE=trace checked the C - its calls answered from a
// recording of the original - and lets a page run them over a small guest memory of
// its own, with the leaves (clips, sounds, emitters, the body) supplied from outside.
//
// Arithmetic: the title runs the x87 at single precision, so every x87 operation
// rounds to a 24-bit mantissa (`r24`, the C's x87_round24) and a store to a float
// field rounds again (a no-op inside float range). Comparisons are on the values as
// the C compares them; NaN falls where the C's `!(a < b)` puts it.

/** Guest memory and calls, as the C sees them through GUEST() and guest_call. */
export interface Guest {
  u8(va: number): number;
  u32(va: number): number;
  f32(va: number): number;
  setU8(va: number, v: number): void;
  setU32(va: number, v: number): void;
  setF32(va: number, v: number): void;
  /** a call into the guest: eax, and the value it left in ST0 when it pushed one
   *  (`st0` undefined otherwise). `ecx` 0 marks a callee with no `this`. */
  call(va: number, ecx: number, args: readonly number[]): { eax: number; st0?: number };
}

// ---- arithmetic ----

const fbuf = new DataView(new ArrayBuffer(8));
export function bitsOf(x: number): number { fbuf.setFloat32(0, x, true); return fbuf.getUint32(0, true); }
export function floatOf(u: number): number { fbuf.setUint32(0, u >>> 0, true); return fbuf.getFloat32(0, true); }

/** x87_round24: a 24-bit mantissa, the exponent left alone (precision control narrows
 *  the mantissa only). Inside float range that is Math.fround. */
export function r24(x: number): number {
  const ax = Math.abs(x);
  if ((ax <= 3.4028234663852886e38 && ax >= 1.1754943508222875e-38) || ax === 0 || x !== x || ax === Infinity)
    return Math.fround(x);
  const e = Math.floor(Math.log2(ax)) + 1;          // frexp: |x| / 2^e in [0.5, 1)
  const m = x / 2 ** e;
  return Math.fround(m) * 2 ** e;
}
const add = (a: number, b: number) => r24(a + b);
const sub = (a: number, b: number) => r24(a - b);
const mul = (a: number, b: number) => r24(a * b);
const div = (a: number, b: number) => r24(a / b);

// ---- constants from the image (their VA; values checked by tools/jetpack-replay.ts) ----

export const K = {
  ZERO: 0,                         // 0x00225C20
  ONE: 1,                          // 0x00225C28
  EPS6: Math.fround(1e-6),         // 0x00229970
  EPS4: Math.fround(1e-4),         // 0x00229974
  QUARTER: 0.25,                   // 0x00229980
  HALF: 0.5,                       // 0x00229984 (also the 0.5 s ground time)
  THREE_QUARTER: 0.75,             // 0x00229988
  V_ONE_A: 1,                      // 0x00247570
  V_ONE_B: 1,                      // 0x00247574
  V_TEN: 10,                       // 0x00247578
  V_HALF: 0.5,                     // 0x0024757C
  DEADZONE: Math.fround(0.001),    // 0x00226178
} as const;
export const K_VA: Record<keyof typeof K, number> = {
  ZERO: 0x225c20, ONE: 0x225c28, EPS6: 0x229970, EPS4: 0x229974, QUARTER: 0x229980,
  HALF: 0x229984, THREE_QUARTER: 0x229988, V_ONE_A: 0x247570, V_ONE_B: 0x247574,
  V_TEN: 0x247578, V_HALF: 0x24757c, DEADZONE: 0x226178,
};
export const WORLD_PTR_VA = 0x286768;
const FAR_BELOW = 0xc47a0000;      // -1000.0f, an immediate in 0x4FC30

// ---- names ----

export const MSG = { ENTER: 0x9e7edf34, PROCESS: 0xbdf7c019, EXIT: 0x37ec8c25 } as const;
export const MSG_JUMP = 0x96ae7ac4, MSG_RECHARGE = 0xcfb61f0b, MSG_SIMULATE = 0xd2eb1b81;
export const SUB_JUMP_DOWN = 0x9894bb9b, SUB_JUMP_UP = 0xe1b15fba;
export const ST = {
  CLOSED: 0xf1be7e52, OPENING: 0x279e961b, ACTIVE: 0x65e86346, SPUTTER: 0x0cfd2af7,
  HIT: 0xc164e438, INACTIVE: 0xd08c8e0b, CLOSING: 0x130f6f1e,
} as const;
export const THRUST_BAND_CLIPS = [0x1797e7e6, 0x86cda2da, 0x57341ae9, 0x023642aa] as const;

/** the movement object (vtable 0x00229A50), offsets checked by the C's static asserts */
export const MV = {
  SUB14: 0x14, ANIMATED: 0x28, CHARACTER: 0xc0, STICK_X: 0xc4, STICK_Y: 0xc8,
  FSM: 0xcc, CURRENT: 0xd8, SUPPLY: 0xe4, REACTION: 0xe8, GROUND_TIMER: 0xec,
  EMITTERS: 0xf0, HELD: 0x10c, REQUESTED: 0x10d, DISABLED: 0x10e, BAND: 0x110,
} as const;
/** the character */
export const CH = { TYPE: 0x1c, POS_SUB: 0x18, VELOCITY: 0xc0, SEND: 0x12c, REACTION_ALLOWED: 0x350, LOW_POWER: 0x361 } as const;
/** the character's type record */
export const TR = {
  GROUND_ARM: 0x1e4, IMPULSE: 0x25c, STRENGTH: 0x260, RAMP: 0x264, DRAIN: 0x26c,
  REFILL: 0x270, REFILL_CLOSED: 0x274, LOW_MARK: 0x278, UPLIFT: 0x1cc,
} as const;

export const FN = {
  STATE_REQ: 0x4f6b0, STATE_TICK: 0x991a0, THRUST_BAND: 0x4f5c0, PLAY_CLIP: 0x108ea0,
  ANIM_PROGRESS: 0x28220, SUB_UPDATE: 0x94a90, SUB_STOP: 0x94ae0, CHAR_ENTER: 0x7e410,
  CHAR_EXIT: 0x7e430, CLIP_DURATION: 0x4f470, SET_RATE: 0x4f4c0, CHAR_MOVE: 0x7e5d0,
  SHUTDOWN_TAIL: 0x585e0, MOVE_STATE: 0x817c0, MOVE_FLOAT: 0x81840, STACK_POS: 0x81850,
  SEND_CRC: 0x885c0, UNHANDLED: 0x10b4c0, CLAMP: 0x17ea0, REQ_CLOSING: 0x4fbf0,
  VEC2_LEN: 0xd4e10, VEC3_NORM: 0xd5010, VEC3_SCALE: 0xd4a90, VEC3_ADD: 0xd4770,
  APPROACH: 0x10efb0, OWNER_TICK: 0x50fc0, ABS: 0xd41a0, MOVE_STEER: 0x54060,
  MOVE_APPLY: 0x54200, MOVE_FRAME: 0x54590, CAST_F762918F: 0x53fb0, CAST_38082939: 0x53fd0,
} as const;

// ---- shared helpers (the C's static functions) ----

const vcall = (g: Guest, obj: number, off: number, args: readonly number[]) =>
  g.call(g.u32(g.u32(obj) + off), obj, args);
const st0 = (r: { st0?: number }): number => {
  if (r.st0 === undefined) throw new Error("expected a float result in ST0");
  return r.st0;
};

function stateRequest(g: Guest, m: number, crc: number): void {
  const fsm = m + MV.FSM;
  if (g.call(FN.STATE_REQ, fsm, [crc]).eax & 0xff) g.call(FN.STATE_TICK, fsm, [m, 0]);
}
function currentState(g: Guest, m: number): number {
  const rec = g.u32(m + MV.CURRENT);
  return rec ? g.u32(rec) : 0;
}
function announce(g: Guest, m: number, crc: number): void {
  vcall(g, m, 0x6c, [crc, 0, 0, 0, 1, 0]);
}
function playClipAt(g: Guest, m: number, crc: number, start: number): void {
  g.call(FN.PLAY_CLIP, g.u32(m + MV.ANIMATED), [crc, m, 0, 0, start]);
}
function reactionRunning(g: Guest, m: number): boolean {
  return g.f32(m + MV.REACTION) > K.EPS4
    || g.f32(g.u32(m + MV.CHARACTER) + CH.REACTION_ALLOWED) > K.EPS4;
}
function reactionClear(g: Guest, m: number): boolean {
  return g.f32(m + MV.REACTION) < K.EPS4
    && g.f32(g.u32(m + MV.CHARACTER) + CH.REACTION_ALLOWED) < K.EPS4;
}
function thrustBandCall(g: Guest, m: number): void { g.call(FN.THRUST_BAND, m, []); }
function sub14Set(g: Guest, m: number, v: number): void {
  const o = m + MV.SUB14;
  g.call(g.u32(g.u32(o)), o, [v]);
}
function clipInFlight(g: Guest, m: number): boolean {
  const animator = g.u32(g.u32(m + MV.ANIMATED) + 0x08);
  if (!animator) return false;
  if (!g.u8(animator + 0x1d0) || !g.u32(animator)) return false;
  const p = Math.fround(st0(g.call(FN.ANIM_PROGRESS, m, [0])));
  return !(p >= K.ONE);
}
function sendToCharacter(g: Guest, chr: number, crc: number): void {
  g.call(FN.SEND_CRC, g.u32(g.u32(chr + CH.SEND) + 0x6c), [crc]);
}

// ---- 0x0004F5C0 ----

export function thrustBandOf(supply: number): 0 | 1 | 2 | 3 {
  if (supply < K.QUARTER) return 0;
  if (supply <= K.HALF) return 1;
  if (supply <= K.THREE_QUARTER) return 2;
  if (supply > K.THREE_QUARTER) return 3;
  return 0;
}
export function thrustBandUpdate(g: Guest, m: number): void {
  const band = thrustBandOf(g.f32(m + MV.SUPPLY));
  if (band === (g.u32(m + MV.BAND) | 0) && band !== 3) return;
  g.setU32(m + MV.BAND, band);
  g.call(FN.PLAY_CLIP, g.u32(m + MV.ANIMATED), [THRUST_BAND_CLIPS[band], m, 3, 0, 0]);
}

// ---- the state handlers ----

export function stateClosed(g: Guest, m: number, msg: number): void {
  if (msg !== MSG.ENTER) return;
  sub14Set(g, m, 0);
  g.call(FN.CHAR_MOVE, g.u32(m + MV.CHARACTER), [0]);
}

export function stateOpening(g: Guest, m: number, msg: number, dtBits: number): void {
  if (msg === MSG.ENTER) {
    g.call(FN.CHAR_MOVE, g.u32(m + MV.CHARACTER), [m]);
    sub14Set(g, m, 1);
    announce(g, m, 0x8b2259a0);
    playClipAt(g, m, 0xd02e3793, 0);
    return;
  }
  if (msg !== MSG.PROCESS) return;
  g.call(FN.SUB_UPDATE, m + MV.EMITTERS, [dtBits]);
  if (clipInFlight(g, m)) { thrustBandCall(g, m); return; }
  if (reactionRunning(g, m)) {
    if (currentState(g, m) !== ST.HIT) stateRequest(g, m, ST.HIT);
  } else if (g.u8(m + MV.HELD)) {
    if (currentState(g, m) !== ST.SPUTTER) stateRequest(g, m, ST.SPUTTER);
  } else if (currentState(g, m) !== ST.ACTIVE) {
    stateRequest(g, m, ST.ACTIVE);
  }
  thrustBandCall(g, m);
}

/** `dtSlot`: the guest address of the dt argument; Active keeps its rate there. */
export function stateActive(g: Guest, m: number, msg: number, dtSlot: number): void {
  const dt = g.f32(dtSlot);
  if (msg === MSG.ENTER) {
    g.setU8(m + MV.DISABLED, 1);
    announce(g, m, 0x1674e2f1);
    playClipAt(g, m, ST.ACTIVE, bitsOf(Math.fround(K.ONE - g.f32(m + MV.SUPPLY))));
    g.call(FN.CHAR_ENTER, g.u32(m + MV.CHARACTER), []);
    return;
  }
  if (msg === MSG.EXIT) {
    g.call(FN.CHAR_EXIT, g.u32(m + MV.CHARACTER), []);
    announce(g, m, 0x4dfb9c2e);
    g.call(FN.SUB_STOP, m + MV.EMITTERS, []);
    return;
  }
  if (msg !== MSG.PROCESS || !(dt > K.EPS6)) return;
  g.setU8(m + MV.DISABLED, 0);
  g.call(FN.SUB_UPDATE, m + MV.EMITTERS, [bitsOf(dt)]);
  if (reactionRunning(g, m)) {
    if (currentState(g, m) !== ST.HIT) stateRequest(g, m, ST.HIT);
  } else if (g.u8(m + MV.HELD)) {
    if (currentState(g, m) !== ST.SPUTTER) stateRequest(g, m, ST.SPUTTER);
  } else {
    // the thrust clip runs at clip duration x the drain rate: one play per tank
    const chr = g.u32(m + MV.CHARACTER);
    g.setU32(dtSlot, g.u8(chr + CH.LOW_POWER) ? 0x3c23d70a : g.u32(g.u32(chr + CH.TYPE) + TR.DRAIN));
    const dur = st0(g.call(FN.CLIP_DURATION, m, [0, 0]));
    g.call(FN.SET_RATE, m, [bitsOf(mul(dur, g.f32(dtSlot))), 0]);
    if (g.f32(m + MV.SUPPLY) < K.EPS4 && currentState(g, m) !== ST.INACTIVE)
      stateRequest(g, m, ST.INACTIVE);
  }
  thrustBandCall(g, m);
}

export function stateSputter(g: Guest, m: number, msg: number): void {
  if (msg !== MSG.PROCESS) return;
  if (!reactionRunning(g, m)) {
    if (!g.u8(m + MV.HELD)) {
      if (g.u8(m + MV.REQUESTED)) {
        if (currentState(g, m) !== ST.ACTIVE) stateRequest(g, m, ST.ACTIVE);
      } else if (currentState(g, m) !== ST.INACTIVE) {
        stateRequest(g, m, ST.INACTIVE);
      }
    }
  } else if (currentState(g, m) !== ST.HIT) {
    stateRequest(g, m, ST.HIT);
  }
  thrustBandCall(g, m);
}

export function stateHit(g: Guest, m: number, msg: number): void {
  if (msg === MSG.ENTER) { announce(g, m, 0xa5fe6d7d); playClipAt(g, m, ST.INACTIVE, 0); return; }
  if (msg === MSG.EXIT) { announce(g, m, 0x38bf67d7); return; }
  if (msg !== MSG.PROCESS) return;
  if (reactionClear(g, m)) {
    if (g.u8(m + MV.HELD)) {
      if (currentState(g, m) !== ST.SPUTTER) stateRequest(g, m, ST.SPUTTER);
    } else if (g.u8(m + MV.REQUESTED)) {
      if (currentState(g, m) !== ST.ACTIVE) stateRequest(g, m, ST.ACTIVE);
    } else if (currentState(g, m) !== ST.INACTIVE) {
      stateRequest(g, m, ST.INACTIVE);
    }
  }
  thrustBandCall(g, m);
}

export function stateInactive(g: Guest, m: number, msg: number): void {
  if (msg === MSG.ENTER) { playClipAt(g, m, ST.INACTIVE, 0); announce(g, m, 0xd93cd9d7); return; }
  if (msg === MSG.EXIT) { announce(g, m, 0xd537c1c3); return; }
  if (msg !== MSG.PROCESS) return;
  if (!reactionRunning(g, m)) {
    if (g.u8(m + MV.REQUESTED)) return;
    announce(g, m, 0xb1bb226a);
    return;
  }
  if (currentState(g, m) !== ST.HIT) stateRequest(g, m, ST.HIT);
  thrustBandCall(g, m);
}

export function stateClosing(g: Guest, m: number, msg: number): void {
  if (msg === MSG.ENTER) { announce(g, m, 0x79cf1e13); playClipAt(g, m, 0x267d4d75, 0); return; }
  if (msg !== MSG.PROCESS) return;
  if (clipInFlight(g, m)) return;
  if (currentState(g, m) !== ST.CLOSED) stateRequest(g, m, ST.CLOSED);
}

export function putAway(g: Guest, m: number): void {
  g.setU8(m + MV.REQUESTED, 0);
  if (currentState(g, m) !== ST.ACTIVE) return;
  stateRequest(g, m, ST.INACTIVE);
}

/** 0x0004FBF0 (src/readable/movement_states.c movement_request_closing): ask for
 *  Closing unless it is already the state, and tick - the only way into Closing, whose
 *  Enter starts the fold clip 0x267D4D75. */
export function requestClosing(g: Guest, m: number): void {
  if (currentState(g, m) !== ST.CLOSING) stateRequest(g, m, ST.CLOSING);
}

export function shutdown(g: Guest, m: number): void {
  g.setU8(m + MV.REQUESTED, 0);
  if (currentState(g, m) !== ST.CLOSED) stateRequest(g, m, ST.CLOSED);
  g.call(FN.SHUTDOWN_TAIL, m, []);
}

// ---- 0x0004F800 ----

function clamp01(g: Guest, v: number): number {
  return st0(g.call(FN.CLAMP, 0, [0, bitsOf(v), 0x3f800000]));
}

export function messageHandler(g: Guest, m: number, msg: number): void {
  const pass = () => g.call(FN.UNHANDLED, m, [msg]);
  switch (g.u32(msg + 4) >>> 0) {
    case MSG_JUMP: {
      const s = g.u32(msg + 8) >>> 0;
      if (s === SUB_JUMP_DOWN) {
        if (g.u8(m + MV.DISABLED)) return;
        g.setU8(m + MV.HELD, 1);
      } else if (s === SUB_JUMP_UP) {
        if (g.u8(m + MV.DISABLED)) return;
        g.setU8(m + MV.HELD, 0);
      }
      pass();
      return;
    }
    case MSG_RECHARGE: {
      const st = g.u32(g.u32(m + MV.CURRENT)) >>> 0;
      const dt = g.f32(msg + 8);
      if (st !== ST.ACTIVE && st !== ST.SPUTTER && st !== ST.HIT) {
        if (g.f32(m + MV.SUPPLY) < K.ONE) {
          const chr = g.u32(m + MV.CHARACTER), typ = g.u32(chr + CH.TYPE);
          const rate = g.f32(typ + (st === ST.CLOSED || st === ST.CLOSING ? TR.REFILL_CLOSED : TR.REFILL));
          g.setF32(m + MV.SUPPLY, add(mul(rate, dt), g.f32(m + MV.SUPPLY)));
          g.setF32(m + MV.SUPPLY, Math.fround(clamp01(g, g.f32(m + MV.SUPPLY))));
          if (g.f32(m + MV.SUPPLY) === K.ONE) sendToCharacter(g, chr, 0x28a392c8);
        }
      }
      g.setF32(m + MV.REACTION, Math.fround(g.f32(m + MV.REACTION) - dt));
      pass();
      return;
    }
    case MSG_SIMULATE:
      g.call(FN.STATE_TICK, m + MV.FSM, [m, g.u32(msg + 8)]);
      pass();
      return;
    default:
      pass();
  }
}

// ---- 0x0004F9E0 ----

export function jumpRequest(g: Guest, m: number): void {
  const chr = g.u32(m + MV.CHARACTER), rec = g.u32(m + MV.CURRENT), cur = g.u32(rec) >>> 0;
  const typ = g.u32(chr + CH.TYPE), fsm = m + MV.FSM;
  const request = (crc: number) => {
    if (g.u32(rec) >>> 0 === crc) return;
    if (g.call(FN.STATE_REQ, fsm, [crc]).eax & 0xff) g.call(FN.STATE_TICK, fsm, [m, 0]);
  };
  go: {
    if ((g.call(FN.MOVE_STATE, chr, []).eax >>> 0) === 3000) break go;
    if (g.f32(m + MV.SUPPLY) < g.f32(typ + TR.LOW_MARK)) sendToCharacter(g, chr, 0x8c667fa8);
    if (!(g.f32(m + MV.SUPPLY) < K.EPS6)) {
      if (!(Math.fround(st0(g.call(FN.MOVE_FLOAT, chr, []))) < g.f32(typ + TR.GROUND_ARM))) break go;
      if (!(g.f32(m + MV.SUPPLY) < g.f32(typ + TR.LOW_MARK))) break go;
    }
    vcall(g, m, 0x6c, [0x7419667f, 0, 0, 0, 1, 0]);   // refused
    return;
  }
  g.setU8(m + MV.REQUESTED, 1);
  g.setU8(m + MV.HELD, 0);
  if (cur === ST.CLOSED) { request(ST.OPENING); return; }
  if (!(g.f32(m + MV.REACTION) > K.EPS6) && !(g.f32(chr + CH.REACTION_ALLOWED) > K.EPS4)) {
    request(ST.ACTIVE);
    return;
  }
  request(ST.HIT);
}

// ---- 0x0004FC30 ----

/** `E0`: esp at entry; the input is at E0 + 4 and the locals at E0 - 0x28 .. - 0x04,
 *  as the original lays them out (callees write through pointers into them). */
export function thrustStep(g: Guest, m: number, E0: number): void {
  const L_E = E0 - 0x28, L_TMP = E0 - 0x24, L_DT = E0 - 0x20, L_STR = E0 - 0x1c;
  const VEL = E0 - 0x18, DIR = E0 - 0x0c, A_IN = E0 + 4;
  const world = g.u32(WORLD_PTR_VA);
  let chr = g.u32(m + MV.CHARACTER);
  const typ = g.u32(chr + CH.TYPE);
  g.setU32(L_DT, g.u32(world + 0x10));

  // 1. E, the height above what is below
  let pos = vcall(g, chr + CH.POS_SUB, 0, []).eax;
  const h = st0(g.call(FN.STACK_POS, g.u32(m + MV.CHARACTER), []));
  g.setF32(L_TMP, sub(g.f32(pos + 8), h));
  const x = g.u32(g.u32(g.u32(world + 0x3050)) + 0x30);
  g.setU32(L_STR, x ? g.u32(x + 0x34) : FAR_BELOW);
  chr = g.u32(m + MV.CHARACTER);
  pos = vcall(g, chr + CH.POS_SUB, 0, []).eax;
  g.setF32(L_STR, sub(g.f32(pos + 8), g.f32(L_STR)));
  g.setF32(L_E, st0(g.call(FN.MOVE_FLOAT, g.u32(m + MV.CHARACTER), [])));
  {
    const a = g.f32(L_TMP), b = g.f32(L_STR), c = g.f32(L_E);
    const lo = a > b ? b : a;
    g.setF32(L_E, c > lo ? lo : c);
    if (g.f32(L_E) < K.ZERO) g.setU32(L_E, 0);
  }

  // 2. deployment, put-away and the ground timer
  if (!(vcall(g, m, 0x94, []).eax & 0xff)) {
    g.setU32(m + MV.GROUND_TIMER, 0);
  } else {
    if ((vcall(g, m, 0x98, []).eax & 0xff) && g.f32(A_IN) < K.EPS6) vcall(g, m, 0xa0, []);
    if (vcall(g, m, 0x98, []).eax & 0xff) {
      g.setU32(m + MV.GROUND_TIMER, 0);
    } else {
      const now = g.f32(world + 0x0c);
      if (g.f32(m + MV.GROUND_TIMER) < K.EPS6) {
        if (g.f32(L_E) < g.f32(typ + TR.GROUND_ARM)) g.setF32(m + MV.GROUND_TIMER, now);
      } else if (sub(now, g.f32(m + MV.GROUND_TIMER)) > K.HALF) {
        g.call(FN.REQ_CLOSING, m, []);
      }
    }
  }

  // 3. drain and impulse: thrusting, and +0x10C clear
  if (!(vcall(g, m, 0x98, []).eax & 0xff)) return;
  if (g.u8(m + MV.HELD)) return;
  if (!g.u8(g.u32(m + MV.CHARACTER) + CH.LOW_POWER)) {
    const s = Math.fround(sub(g.f32(m + MV.SUPPLY), mul(g.f32(L_DT), g.f32(typ + TR.DRAIN))));
    g.setF32(m + MV.SUPPLY, s);
    g.setF32(L_TMP, s);
    if (!(K.ZERO < s)) g.setF32(m + MV.SUPPLY, K.ZERO);
    else g.setF32(m + MV.SUPPLY, s > K.ONE ? K.ONE : s);
  }
  g.setF32(L_TMP, mul(g.f32(A_IN), g.f32(typ + TR.IMPULSE)));
  g.setU32(L_STR, g.u32(typ + TR.STRENGTH));
  {
    const h0 = sub(g.f32(typ + TR.RAMP), K.ONE);
    if (g.f32(L_E) > h0) {
      const q = div(sub(g.f32(L_E), h0), sub(g.f32(typ + TR.RAMP), h0));
      g.setF32(A_IN, sub(K.ONE, q));
      const kin = g.f32(A_IN);
      const k = !(K.ZERO < kin) ? K.ZERO : (kin > K.ONE ? K.ONE : kin);
      g.setF32(L_STR, mul(g.f32(L_STR), k));
      g.setF32(L_TMP, mul(k, g.f32(L_TMP)));
    }
  }

  // the stick, lifted into 3-D and normalised, added to the velocity
  const len = st0(g.call(FN.VEC2_LEN, m + MV.STICK_X, []));
  g.setU32(DIR, g.u32(m + MV.STICK_X));
  g.setU32(DIR + 4, g.u32(m + MV.STICK_Y));
  g.setF32(DIR + 8, mul(sub(K.ONE, len), K.V_HALF));
  g.call(FN.VEC3_NORM, DIR, []);
  g.call(FN.VEC3_SCALE, DIR, [bitsOf(mul(K.V_TEN, g.f32(L_DT)))]);
  chr = g.u32(m + MV.CHARACTER);
  vcall(g, chr + CH.VELOCITY, 0x18, [VEL]);
  g.call(FN.VEC3_ADD, VEL, [DIR]);

  // the vertical approaches the strength, faster while falling
  let fall = -mul(K.V_ONE_B, g.f32(VEL + 8));
  if (fall < K.ZERO) fall = K.ZERO;
  const step = Math.fround(mul(mul(add(K.V_ONE_A, fall), g.f32(L_TMP)), g.f32(L_DT)));
  const r = g.call(FN.APPROACH, 0, [g.u32(VEL + 8), g.u32(L_STR), bitsOf(step)]);
  g.setF32(VEL + 8, st0(r));
  chr = g.u32(m + MV.CHARACTER);
  vcall(g, chr + CH.VELOCITY, 0x1c, [VEL]);
}

// ---- 0x00054680 ----

const OW = { FLAGS: 0x4c, MODE: 0x48, CHARACTER: 0x6c, LOCK_TIMER: 0x80, MOVEMENT: 0xc4 } as const;
const MOVE_ENDS = new Set([0x6e, 0xc8, 0x104, 0x10e, 0x118, 0x140, 0x14a, 0xbb8]);

/** `E0`: esp at entry; arguments a0..a3 at E0 + 4 .. + 0x10, locals below. */
export function ownerMove(g: Guest, o: number, E0: number): void {
  const L_DT = E0 - 0x28, V = E0 - 0x24, S = E0 - 0x18, OUT = E0 - 0x0c;
  const A0 = E0 + 4, A2 = E0 + 0xc, A3 = E0 + 0x10;
  let world = g.u32(WORLD_PTR_VA);
  g.setU32(L_DT, g.u32(world + 0x10));

  // 1. the input lockout
  {
    const t = g.f32(o + OW.LOCK_TIMER);
    let lock = !(t < K.ZERO || t === K.ZERO);
    if (!lock) {
      const fo = g.u32(o + OW.FLAGS);
      lock = !((fo ? g.u32(fo + 8) : 0) & 0x200);
    }
    if (lock) {
      g.setU32(A0, 0); g.setU32(A2, 0); g.setU32(A3, 0);
      g.setF32(o + OW.LOCK_TIMER, sub(g.f32(o + OW.LOCK_TIMER), g.f32(L_DT)));
    }
  }

  // 2. frozen, or a move state that takes no steering
  const state = g.u32(g.u32(o + OW.FLAGS)) >>> 0;
  const mode = g.u32(o + OW.MODE) >>> 0;
  g.setU8(o + 0x291, 0);
  world = g.u32(WORLD_PTR_VA);
  if (g.u8(world + 0x303c) || MOVE_ENDS.has(state)) return;

  // 3. the body's vector, and the character's vertical push
  vcall(g, o, 0x1c, [V]);
  g.call(FN.OWNER_TICK, o, []);
  const character = g.u32(o + OW.CHARACTER);
  if (vcall(g, character, 0xdc, []).eax & 0xff) {
    const typ = g.u32(g.u32(o + OW.CHARACTER) + CH.TYPE);
    g.setF32(V + 8, add(mul(g.f32(L_DT), g.f32(typ + TR.UPLIFT)), g.f32(V + 8)));
  }
  if (mode === 0x136 || mode === 0x0a || mode === 0x82) { vcall(g, o, 0x20, [V]); return; }

  // 4. any input at all, then steering
  const over = (bits: number) => st0(g.call(FN.ABS, 0, [bits])) > K.DEADZONE;
  if (over(g.u32(A0)) || over(g.u32(A2)) || over(g.u32(A3))) g.setU8(o + 0x28d, 1);
  const thrust = g.u32(A3);
  g.setU32(o + 0x1e0, g.u32(o + 0x18));
  g.setU32(A3, 0);
  g.call(FN.MOVE_STEER, o, [g.u32(L_DT), g.u32(A0), g.u32(A2), S, A3, V]);
  g.call(FN.MOVE_APPLY, o, [g.u32(L_DT), S, g.u32(A3), V]);

  // 5. the character's +0x138 -> +0x58, when it is that class: a0
  {
    const sub58 = g.u32(g.u32(g.u32(o + OW.CHARACTER) + 0x138) + 0x58);
    const x = g.call(FN.CAST_F762918F, sub58, []).eax;
    if (x) g.setU32(x + 0x1b0, g.u32(A0));
  }

  // 6. the vector, the stick into the movement object, the thrust step
  {
    const r = g.call(FN.MOVE_FRAME, o, [OUT, g.u32(V), g.u32(V + 4), g.u32(V + 8)]).eax;
    const vx = g.u32(r), vy = g.u32(r + 4), vz = g.u32(r + 8);
    g.setU32(V, vx); g.setU32(V + 4, vy); g.setU32(V + 8, vz);
  }
  {
    const c = g.call(FN.CAST_38082939, g.u32(o + OW.MOVEMENT), []).eax;
    if (c) { g.setU32(c + 0xc4, g.u32(S)); g.setU32(c + 0xc8, g.u32(S + 4)); }
  }
  vcall(g, o, 0x20, [V]);
  vcall(g, g.u32(o + OW.MOVEMENT), 0xa4, [thrust]);
}

// ---- the owner's steering and per-frame update (src/readable/movement_owner.c) ----

const F = {
  STICK_DEADZONE: 0x228dc4, DIR_IDLE: 0x278bec, OUT_SPEED_GATE: 0x247644, OUT_LIMIT: 0x247b04,
  OUT_LIMIT_2: 0x247b08, CAP_MIN: 0x229e24, HEADING_OFFSET: 0x229e30, LIFT_RATE: 0x225c3c,
  LIFT: 0x228b00, RATE: 0x247af4, RATE_THRUST: 0x247b00, RATE_OUT: 0x247afc, RATE_OUT_2: 0x247af8,
  BOOST_DECAY: 0x24764c, MOVING: 0x229e20, FLIP: 0x229e28, TWO_PI: 0x22897c, SPEED_SCALE: 0x226304,
} as const;
const OF = {
  HEADING: 0x1118c0, CHAR_7E620: 0x7e620, CHAR_7E650: 0x7e650, ATAN2: 0xd4680, FACING_OF: 0xa0550,
  ANGLE_DIFF: 0x10ee10, TURN_TOWARD: 0x10ece0, FMOD: 0xd41b0, EASE: 0x53ff0, VEC3_MADD: 0xd4b10,
  CHANNEL_FEED: 0x5bf00, SQRT: 0xd4160, COS: 0xd4420, SIN: 0xd44d0, VEC3_LENGTH: 0xd4e40,
  VEC3_SCALE: 0xd4a10, PRE_TICK: 0x50b80, CHANNELS_TICK: 0x57f90, CHAR_ENABLE: 0x58ed0,
  CHAR_DISABLE: 0x58f50, STATE_A: 0x52d00, STATE_CHECK: 0x52950,
} as const;
const TWO_PI_BITS = 0x40c90fdb, TURN_LIMIT_SET = 0x3fb4f4ab, TURN_LIMIT_CLR = 0x3fdd2b0b;
/** `fld` + `fstp` of a float: a signalling NaN comes out quiet */
const fldFstp = (bits: number) => ((bits & 0x7f800000) === 0x7f800000 && (bits & 0x7fffff) ? (bits | 0x400000) : bits) >>> 0;
const al = (r: { eax: number }) => r.eax & 0xff;

/** 0x00050FC0: owner+0x10 = sqrt(x*x + y*y) of the body's velocity. */
export function ownerHorizSpeed(g: Guest, o: number, E0: number): void {
  const VEC = E0 - 0x0c;
  vcall(g, o, 0x1c, [VEC]);
  const x = g.f32(VEC), y = g.f32(VEC + 4);
  g.setF32(o + 0x10, st0(g.call(OF.SQRT, 0, [bitsOf(add(mul(x, x), mul(y, y)))])));
}

/** 0x00054060: the stick as a direction and a target speed. (dt, x, y, &dir, &speed, &v) */
export function ownerSteer(g: Guest, o: number, E0: number): void {
  const L_LIMIT = E0 - 4, A_X = E0 + 8, A_Y = E0 + 0xc, A_DIR = E0 + 0x10, A_SPEED = E0 + 0x14;
  const chr = g.u32(o + OW.CHARACTER), typ = g.u32(chr + CH.TYPE), dir = g.u32(A_DIR);
  const stickOver = (bits: number) => st0(g.call(FN.ABS, 0, [bits])) > g.f32(F.STICK_DEADZONE);
  if (!stickOver(g.u32(A_X)) && !stickOver(g.u32(A_Y))) {
    g.setU32(dir, fldFstp(g.u32(F.DIR_IDLE)));
    g.setU32(dir + 4, g.u32(F.DIR_IDLE + 4));
    g.setU32(dir + 8, g.u32(F.DIR_IDLE + 8));
    return;
  }
  g.setU32(L_LIMIT, g.u32(typ + 0x1d4));
  const mv = g.u32(o + 0x88);
  if (al(vcall(g, mv, 0x98, []))) {
    g.setU32(L_LIMIT, g.u32(typ + 0x250));
  } else {
    let other = true;
    if (al(vcall(g, mv, 0x94, [])) && g.f32(o + 0x20) > g.f32(F.OUT_SPEED_GATE)) {
      g.setU32(L_LIMIT, g.u32(F.OUT_LIMIT));
      other = false;
    }
    if (other && al(g.call(OF.CHAR_7E650, chr, [])) && g.f32(o + 0x20) > g.f32(F.OUT_SPEED_GATE))
      g.setU32(L_LIMIT, g.u32(F.OUT_LIMIT_2));
  }
  if (g.f32(o + 0x1ac) >= g.f32(F.CAP_MIN) && g.f32(L_LIMIT) > g.f32(o + 0x1ac))
    g.setU32(L_LIMIT, g.u32(o + 0x1ac));

  const heading = st0(g.call(OF.HEADING, g.u32(g.u32(g.u32(o + 4) + 0x30) + 0x134), []));
  const x = g.f32(A_X), y = g.f32(A_Y);
  let m = add(mul(x, x), mul(y, y));
  if (m > g.f32(K_VA.ONE)) m = g.f32(K_VA.ONE);
  g.setF32(g.u32(A_SPEED), mul(m, g.f32(L_LIMIT)));
  g.setF32(A_SPEED, sub(heading, g.f32(F.HEADING_OFFSET)));
  const angle = g.u32(A_SPEED);
  g.setF32(A_SPEED, st0(g.call(OF.COS, 0, [angle])));
  const s = st0(g.call(OF.SIN, 0, [angle]));
  const c = g.f32(A_SPEED);
  g.setU32(dir + 8, 0);
  g.setF32(dir, sub(mul(c, x), mul(s, y)));
  g.setF32(dir + 4, add(mul(s, x), mul(c, y)));
}

/** 0x00054590: the jetpack's lift as it comes out. (&out, v by value); returns &out. */
export function ownerLift(g: Guest, o: number, E0: number): number {
  const L_T = E0 - 0x10, L_B = E0 - 0x0c, A_OUT = E0 + 4, A_V = E0 + 8;
  const world = g.u32(WORLD_PTR_VA);
  const thrusting = al(vcall(g, g.u32(o + 0x88), 0x98, []));
  const out = al(vcall(g, g.u32(o + OW.MOVEMENT), 0x94, []));
  g.setF32(L_T, add(g.f32(world + 0x10), g.f32(o + 0x2cc)));
  g.setU32(o + 0x2cc, g.u32(L_T));
  if (thrusting === 1) {
    if (out === thrusting) g.setU32(o + 0x2cc, 0);
  } else if (thrusting === 0 && out === 1 && g.f32(o + 0x20) > g.f32(F.OUT_SPEED_GATE)) {
    const c = st0(g.call(FN.CLAMP, 0, [0, bitsOf(mul(g.f32(L_T), g.f32(F.LIFT_RATE))), 0x3f800000]));
    g.setU32(L_B, 0); g.setU32(L_B + 4, 0);
    g.setF32(L_B + 8, mul(sub(g.f32(K_VA.ONE), mul(mul(c, c), c)), g.f32(F.LIFT)));
    g.call(FN.VEC3_ADD, A_V, [L_B]);
  }
  const dst = g.u32(A_OUT);
  g.setU32(dst, fldFstp(g.u32(A_V)));
  g.setU32(dst + 4, g.u32(A_V + 4));
  g.setU32(dst + 8, g.u32(A_V + 8));
  return dst;
}

/** 0x00054200: the body turned toward the stick, its velocity eased there.
 *  (dt, &dir, speed, &v) */
export function ownerApply(g: Guest, o: number, E0: number): void {
  const L_RATE = E0 - 0x10, L_FACING = E0 - 0x0c, L_DIFF = E0 - 8, L_TYPE = E0 - 4;
  const A_DT = E0 + 4, A_DIR = E0 + 8, A_SPEED = E0 + 0xc, A_V = E0 + 0x10;
  const chr = g.u32(o + OW.CHARACTER), mv = g.u32(o + 0x88), v = g.u32(A_V);
  const gate = () => g.f32(o + 0x20) > g.f32(F.OUT_SPEED_GATE);
  const ease = (val: number, target: number) =>
    bitsOf(st0(g.call(OF.EASE, 0, [val, target, g.u32(L_RATE), g.u32(A_DT)])));

  g.setU32(L_TYPE, g.u32(chr + CH.TYPE));
  g.setU32(L_FACING, g.u32(o + 0x18));
  g.setU32(L_RATE, g.u32(F.RATE));
  if (al(vcall(g, mv, 0x98, []))) {
    g.setU32(L_RATE, g.u32(F.RATE_THRUST));
  } else {
    let done = false;
    if (!al(vcall(g, mv, 0x98, [])) && al(g.call(OF.CHAR_7E620, chr, [])) && gate()) {
      g.setU32(L_RATE, g.u32(F.RATE_OUT));
      done = true;
    }
    if (!done && al(g.call(OF.CHAR_7E650, chr, [])) && gate()) g.setU32(L_RATE, g.u32(F.RATE_OUT_2));
  }
  if (g.f32(o + 0x1dc) > g.f32(F.CAP_MIN)) {
    const d = sub(g.f32(A_SPEED), g.f32(o + 0x1dc));
    if (K.ZERO < d) g.setF32(A_SPEED, d); else g.setU32(A_SPEED, 0);
    const e = sub(g.f32(o + 0x1dc), mul(g.f32(F.BOOST_DECAY), g.f32(A_DT)));
    if (K.ZERO < e) g.setF32(o + 0x1dc, e); else g.setU32(o + 0x1dc, g.u32(K_VA.ZERO));
  }
  {
    const x = g.f32(v), y = g.f32(v + 4);
    g.setF32(A_V, st0(g.call(OF.SQRT, 0, [bitsOf(add(mul(x, x), mul(y, y)))])));
  }
  if (!(g.f32(A_SPEED) > g.f32(F.MOVING))) {
    g.setU32(v, ease(g.u32(v), 0));
    g.setU32(v + 4, ease(g.u32(v + 4), 0));
    g.call(OF.VEC3_MADD, v, [g.u32(o + 0x1dc)]);
    g.call(FN.OWNER_TICK, o, []);
    if (g.f32(A_V) < g.f32(K_VA.DEADZONE)) g.setU8(o + 0x28d, 0);
    g.setU32(o + 0x14, 0);
    g.setU32(o + 0x2b0, g.u32(L_FACING));
    g.call(OF.CHANNEL_FEED, o + 0x2ac, [g.u32(A_DT), 1, 1]);
    return;
  }
  {
    const dir = g.u32(A_DIR);
    g.setF32(A_DIR, st0(g.call(OF.ATAN2, 0, [g.u32(dir), g.u32(dir + 4)])));
  }
  let flip = 0;
  {
    const obj = g.u32(chr + 0x138), mode = g.u32(obj + 0x1bc) >>> 0;
    if (mode !== 0 && mode !== 5) {
      const h = g.u32(A_DIR);
      const facing = st0(g.call(OF.FACING_OF, obj, [h]));
      g.setF32(L_DIFF, st0(g.call(OF.ANGLE_DIFF, 0, [bitsOf(facing), h])));
      g.setU32(A_V, g.u8(o + 0x2c) ? TURN_LIMIT_SET : TURN_LIMIT_CLR);
      if (st0(g.call(FN.ABS, 0, [g.u32(L_DIFF)])) > g.f32(A_V)) flip = 1;
    }
  }
  g.setU32(o + 0x2b0, g.u32(A_DIR));
  g.call(OF.CHANNEL_FEED, o + 0x2ac, [g.u32(A_DT), 1, 1]);
  g.setU32(A_V, g.u32(o + 0x2ac));
  if (flip) g.setF32(A_V, add(g.f32(A_V), g.f32(F.FLIP)));

  g.setU32(A_DIR, g.u32(g.u32(L_TYPE) + 0x208));
  if (!al(vcall(g, mv, 0x98, [])) && !al(g.call(OF.CHAR_7E650, chr, []))) g.call(OF.CHAR_7E620, chr, []);
  {
    const r = st0(g.call(OF.TURN_TOWARD, 0, [g.u32(L_FACING), g.u32(A_V), bitsOf(mul(g.f32(A_DIR), g.f32(A_DT)))]));
    g.setF32(A_V, r);
    g.setF32(o + 0x14, div(sub(r, g.f32(L_FACING)), g.f32(A_DT)));
    const q = st0(g.call(OF.FMOD, 0, [g.u32(A_V), TWO_PI_BITS]));
    g.setF32(o + 0x18, q);
    if (q < K.ZERO) g.setF32(o + 0x18, add(q, g.f32(F.TWO_PI)));
  }
  {
    const h = g.u32(o + 0x2ac);
    g.setU32(o + 0x1e0, h);
    g.setU32(A_V, h);
    const c = st0(g.call(OF.COS, 0, [h]));
    g.setU32(v, ease(g.u32(v), bitsOf(mul(c, g.f32(A_SPEED)))));
  }
  {
    const h = g.u32(o + 0x2ac);
    g.setU32(A_V, h);
    const s = st0(g.call(OF.SIN, 0, [h]));
    g.setU32(v + 4, ease(g.u32(v + 4), bitsOf(mul(s, g.f32(A_SPEED)))));
  }
  g.call(OF.VEC3_MADD, v, [g.u32(o + 0x1dc)]);
  g.call(FN.OWNER_TICK, o, []);
  const changed = g.u8(o + 0x2c) !== flip ? 1 : 0;
  g.setU8(o + 0x2c, flip);
  g.setU8(o + 0x291, changed);
}

/** 0x00051270: the owner's per-frame update (the `simulate` message runs it). (dt) */
export function ownerUpdate(g: Guest, o: number, E0: number): void {
  const frame = E0 - 0x28, vec1 = frame + 0x10, vec2 = frame + 0x1c;
  const dtBits = g.u32(E0 + 4);
  if (g.u8(g.u32(WORLD_PTR_VA) + 0x303c)) return;
  const vt = g.u32(o), chr = g.u32(o + OW.CHARACTER), typ = g.u32(chr + CH.TYPE);
  const fo = g.u32(o + OW.FLAGS), flags = fo ? g.u32(fo + 8) : 0;

  // 1. the velocity's length, down to the limit
  g.call(g.u32(vt + 0x1c), o, [vec1]);
  const length = st0(g.call(OF.VEC3_LENGTH, vec1, []));
  const limit = mul(((flags >> 2) & 1) || (flags & 1) ? g.f32(typ + 0x250) : g.f32(typ + 0x1d4), g.f32(F.SPEED_SCALE));
  if (length > limit) {
    g.call(OF.VEC3_SCALE, vec1, [bitsOf(div(g.f32(K_VA.ONE), length))]);
    g.call(OF.VEC3_SCALE, vec1, [bitsOf(limit)]);
    g.call(g.u32(vt + 0x20), o, [vec1]);
  }
  // 2. the horizontal speed, from a second fetch
  g.call(g.u32(vt + 0x1c), o, [vec2]);
  const vy = g.f32(vec2 + 4), vx = g.f32(vec2);
  g.setF32(o + 0x10, st0(g.call(OF.SQRT, 0, [bitsOf(add(mul(vy, vy), mul(vx, vx)))])));
  // 3. the pair before the smoothing
  g.setU8(o + 0x28e, 0);
  g.call(OF.PRE_TICK, o, []);
  g.call(OF.CHANNELS_TICK, o, [dtBits]);
  // 4. the character's +0x274 enabled or disabled
  const subObj = chr + 0x18;
  const pos = g.call(g.u32(g.u32(subObj)), subObj, [0]).eax >>> 0;
  g.call(g.u32(vt + 0x40), o, [dtBits, pos, 0]);
  const f80 = g.f32(o + 0x80);
  let disable = !(f80 <= K.ZERO);
  if (!disable) {
    if (!(flags & 0x200)) disable = true;
    else if (g.u32(chr + 0x2fc)) disable = true;
    else {
      const m = g.u32(o + 0x88);
      if (al(vcall(g, m, 0x94, []))) disable = true;
      else {
        const mode = g.u32(o + OW.MODE) >>> 0;
        if (mode === 0x96) disable = false;
        else if (mode !== 0xa0) disable = true;
        else disable = !(g.f32(vec1 + 8) > g.f32(typ + 0x24c));
      }
    }
  }
  g.call(disable ? OF.CHAR_DISABLE : OF.CHAR_ENABLE, chr + 0x274, []);
  // 5. the accumulator
  const c1bc = g.u32(o + 0x1bc) >>> 0;
  const doAccum = c1bc === 1000 ? (flags & 4) !== 0 : (c1bc | 0) > 1 ? true : (flags & 4) !== 0;
  if (doAccum) {
    const acc = g.u32(chr + 0x134);
    const val = add(g.f32(typ + 0x3ec), g.f32(acc + 0x1b8));
    if (val < g.f32(acc + 0x1b4)) g.setF32(acc + 0x1b4, val);
  }
  // 6. the two state calls
  const m = g.u32(o + 0x88);
  if (al(vcall(g, m, 0x98, []))) g.call(OF.STATE_A, o, []);
  g.call(OF.STATE_CHECK, o, []);
  g.setU8(o + 0x28d, 0);
}

// ---- the state machine (src/readable/powers.c: state_request 0x4F6B0, state_tick 0x991A0) ----
//
// The machine is { states, count, previous, current, pending } plus a byte at +0x14;
// a state record is { crc, -, handler, this-adjust }, 16 bytes.

export function fsmRequest(g: Guest, fsm: number, crc: number): number {
  const states = g.u32(fsm), count = g.u32(fsm + 4);
  let i = 0;
  for (; i < count; i++)
    if (g.u32(states + 16 * i) >>> 0 === crc >>> 0) {
      const rec = (states + 16 * i) >>> 0;
      g.setU32(fsm + 0x10, rec);
      return ((rec & ~0xff) | 1) >>> 0;
    }
  return (i & ~0xff) >>> 0;
}

function fsmSend(g: Guest, rec: number, owner: number, msg: number, arg: number): void {
  g.call(g.u32(rec + 8), (g.u32(rec + 0xc) + owner) >>> 0, [msg, arg]);
}

export function fsmTick(g: Guest, fsm: number, owner: number, dtBits: number): void {
  if (g.u32(fsm + 0x10)) {
    const cur = g.u32(fsm + 0xc);
    if (cur && !g.u8(fsm + 0x14)) fsmSend(g, cur, owner, MSG.EXIT, 0);
    const next = g.u32(fsm + 0x10);         // read now: leaving may have changed it
    g.setU32(fsm + 8, g.u32(fsm + 0xc));
    g.setU32(fsm + 0xc, next);
    g.setU8(fsm + 0x14, 0);
    g.setU32(fsm + 0x10, 0);
    fsmSend(g, next, owner, MSG.ENTER, 0);
    if (g.u32(fsm + 0x10)) return;          // entering asked for another state
  }
  fsmSend(g, g.u32(fsm + 0xc), owner, MSG.PROCESS, dtBits);
}

// ---- the cluster: which VA runs which port, with the stack frame its C glue makes ----
//
// A guest that runs the cluster composed calls `runCluster` for a VA in it, after
// pushing the arguments and a return address exactly as guest_call does (E0 = esp at
// entry). `frame` is how far the C glue moves esp for its locals - callees' arguments
// land below it, and those addresses are compared, so it must be the glue's.

export interface ClusterRoutine { name: string; frame: number; run(g: Guest, ecx: number, E0: number): number | void }
const arg = (g: Guest, E0: number, i: number) => g.u32(E0 + 4 + 4 * i);
export const CLUSTER: ReadonlyMap<number, ClusterRoutine> = new Map<number, ClusterRoutine>([
  [0x54680, { name: "ownerMove", frame: 0x38, run: (g, c, E0) => ownerMove(g, c, E0) }],
  [0x4fc30, { name: "thrustStep", frame: 0x34, run: (g, c, E0) => thrustStep(g, c, E0) }],
  [0x4f800, { name: "messageHandler", frame: 0, run: (g, c, E0) => messageHandler(g, c, arg(g, E0, 0)) }],
  [0x4f9e0, { name: "jumpRequest", frame: 0, run: (g, c) => jumpRequest(g, c) }],
  [0x4f5c0, { name: "thrustBandUpdate", frame: 0, run: (g, c) => thrustBandUpdate(g, c) }],
  [0x4f7d0, { name: "stateClosed", frame: 0, run: (g, c, E0) => stateClosed(g, c, arg(g, E0, 0)) }],
  [0x4ffd0, { name: "stateOpening", frame: 0, run: (g, c, E0) => stateOpening(g, c, arg(g, E0, 0), arg(g, E0, 1)) }],
  [0x50120, { name: "stateActive", frame: 0, run: (g, c, E0) => stateActive(g, c, arg(g, E0, 0), E0 + 8) }],
  [0x50300, { name: "stateSputter", frame: 0, run: (g, c, E0) => stateSputter(g, c, arg(g, E0, 0)) }],
  [0x503d0, { name: "stateHit", frame: 0, run: (g, c, E0) => stateHit(g, c, arg(g, E0, 0)) }],
  [0x504e0, { name: "stateInactive", frame: 0, run: (g, c, E0) => stateInactive(g, c, arg(g, E0, 0)) }],
  [0x505e0, { name: "stateClosing", frame: 0, run: (g, c, E0) => stateClosing(g, c, arg(g, E0, 0)) }],
  [0x4fb50, { name: "putAway", frame: 0, run: (g, c) => putAway(g, c) }],
  [0x4fba0, { name: "shutdown", frame: 0, run: (g, c) => shutdown(g, c) }],
  [0x4fbf0, { name: "requestClosing", frame: 0, run: (g, c) => requestClosing(g, c) }],
  [0x4f6b0, { name: "fsmRequest", frame: 0, run: (g, c, E0) => fsmRequest(g, c, arg(g, E0, 0)) }],
  [0x991a0, { name: "fsmTick", frame: 0x10, run: (g, c, E0) => fsmTick(g, c, arg(g, E0, 0), arg(g, E0, 1)) }],
]);

/** The owner's steering and per-frame update: ported and checked routine by routine
 *  (tools/jetpack-replay.ts over DAH_READABLE_TRACE_LOG recordings), not part of the
 *  recorded jetpack session, whose leaf log answers them as calls out of the cluster. */
export const OWNER_ROUTINES: ReadonlyMap<number, ClusterRoutine> = new Map<number, ClusterRoutine>([
  [0x50fc0, { name: "ownerHorizSpeed", frame: 0x10, run: (g, c, E0) => ownerHorizSpeed(g, c, E0) }],
  [0x54060, { name: "ownerSteer", frame: 0x0c, run: (g, c, E0) => ownerSteer(g, c, E0) }],
  [0x54200, { name: "ownerApply", frame: 0x20, run: (g, c, E0) => ownerApply(g, c, E0) }],
  [0x54590, { name: "ownerLift", frame: 0x18, run: (g, c, E0) => ownerLift(g, c, E0) }],
  [0x51270, { name: "ownerUpdate", frame: 0x28, run: (g, c, E0) => ownerUpdate(g, c, E0) }],
]);
