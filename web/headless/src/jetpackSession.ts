// A jetpack session: the game's own inputs to the jetpack cluster, recorded, and the
// cluster (src/jetpackMovement.ts) run over them. This is how a page shows the jetpack
// without making anything up (AGENTS.md rule 13): every value the ported routines read
// that they did not write themselves comes from the recording - the character's
// height, the ground, the clock, the clips' answers, the body's velocity, the scripts'
// player.Move arguments - and everything the cluster decides (its state, the supply,
// the thrust band, the clips it starts, the velocity it hands back) is computed here.
//
// Made by tools/jetpack-session.ts from a DAH_READABLE_LEAFLOG recording, which also
// checks that running it reproduces the game's movement object after every entry.

import { CLUSTER, MV, type Guest, floatOf, bitsOf, thrustBandOf } from "./jetpackMovement.ts";

/** a call out of the cluster, as the game answered it */
export interface SessionLeaf {
  va: number;
  eax: number;
  /** the value it left in ST0, if it pushed one */
  st0?: number;
  /** what it wrote that the cluster later reads: [address, hex bytes] */
  w: [number, string][];
}

/** one call into the cluster from the game */
export interface SessionEntry {
  /** the routine (0x54680 the owner's Move, 0x4F800 a message, ...) */
  r: number;
  /** the world's clock when the game made the call: the f32 at world+0xC (world =
   *  [0x286768]), which advances by world+0x10 each frame, as recorded */
  t: number;
  ecx: number;
  esp: number;
  /** the game's bytes the cluster reads, where they differ from what the session's
   *  memory already holds: [address, hex bytes] */
  in: [number, string][];
  leaves: SessionLeaf[];
  /** the movement object's 0x114 bytes after the entry, as the game left them
   *  (present when exported with --expect) */
  expect?: string;
}

export interface Session {
  version: 1;
  /** the movement object's address */
  movement: number;
  /** the character's */
  character: number;
  /** read-only image bytes the cluster reads (vtable slots): [address, hex] */
  image: [number, string][];
  /** the state records the movement's +0xD8 points at, and the name crc each holds
   *  (their first dword), as the recording had them: [record, crc] */
  states: [number, number][];
  entries: SessionEntry[];
}

const hexBytes = (h: string) => Array.from({ length: h.length / 2 }, (_, i) => parseInt(h.slice(2 * i, 2 * i + 2), 16));

/** A sparse guest memory that runs the cluster and answers its calls out of it from
 *  a session entry. */
export class SessionGuest implements Guest {
  readonly mem = new Map<number, number>();
  esp = 0;
  private leaves: SessionLeaf[] = [];
  private k = 0;
  /** the clips the cluster started this entry: [name crc, channel] */
  readonly clipsStarted: [number, number][] = [];
  /** every call out of the cluster this entry, in order, with its arguments as pushed
   *  (what a page needs to drive the jetpack's model: 0x108EA0 clip starts, 0x4F4C0
   *  rates, 0x109CD0 the show / hide switch) */
  readonly leafCalls: { va: number; ecx: number; args: number[] }[] = [];

  constructor(session: Session) {
    for (const [a, h] of session.image) this.write(a, hexBytes(h));
    for (const [a, crc] of session.states ?? []) this.setU32(a, crc);
  }
  private write(a: number, bytes: number[]) { bytes.forEach((b, i) => this.mem.set((a + i) >>> 0, b)); }
  private rd(a: number): number {
    const b = this.mem.get(a >>> 0);
    if (b === undefined) throw new Error(`session: no byte at ${(a >>> 0).toString(16)}`);
    return b;
  }
  u8(a: number) { return this.rd(a); }
  u32(a: number) { return (this.rd(a) | this.rd(a + 1) << 8 | this.rd(a + 2) << 16 | this.rd(a + 3) << 24) >>> 0; }
  f32(a: number) { return floatOf(this.u32(a)); }
  setU8(a: number, v: number) { this.mem.set(a >>> 0, v & 0xff); }
  setU32(a: number, v: number) { for (let i = 0; i < 4; i++) this.mem.set((a + i) >>> 0, (v >>> (8 * i)) & 0xff); }
  setF32(a: number, v: number) { this.setU32(a, bitsOf(v)); }

  call(va: number, ecx: number, args: readonly number[]) {
    const routine = CLUSTER.get(va >>> 0);
    if (routine) {
      const esp0 = this.esp;
      for (let i = args.length; i-- > 0;) { this.esp -= 4; this.setU32(this.esp, args[i]); }
      this.esp -= 4; this.setU32(this.esp, 0xca11bac0);
      const E0 = this.esp;
      this.esp = E0 - routine.frame;
      const r = routine.run(this, ecx, E0);
      this.esp = esp0;
      return { eax: (r ?? 0) >>> 0 };
    }
    const leaf = this.leaves[this.k++];
    if (!leaf || leaf.va !== va >>> 0)
      throw new Error(`session: call ${this.k - 1} to ${(va >>> 0).toString(16)}, recorded ${leaf ? leaf.va.toString(16) : "nothing"}`);
    if (va === 0x108ea0) this.clipsStarted.push([args[0] >>> 0, args[2] >>> 0]);
    this.leafCalls.push({ va: va >>> 0, ecx: ecx >>> 0, args: args.map((a) => a >>> 0) });
    for (const [a, h] of leaf.w) this.write(a, hexBytes(h));
    return leaf.st0 === undefined ? { eax: leaf.eax } : { eax: leaf.eax, st0: leaf.st0 };
  }

  /** run one entry; throws if the cluster's calls do not follow the recording */
  run(e: SessionEntry, afterInputs?: (g: SessionGuest) => void): void {
    for (const [a, h] of e.in) this.write(a, hexBytes(h));
    afterInputs?.(this);
    this.leaves = e.leaves; this.k = 0;
    this.clipsStarted.length = 0;
    this.leafCalls.length = 0;
    const routine = CLUSTER.get(e.r);
    if (!routine) throw new Error(`session: ${e.r.toString(16)} is not in the cluster`);
    this.esp = e.esp - routine.frame;
    routine.run(this, e.ecx, e.esp);
    this.esp = e.esp;
    if (this.k !== e.leaves.length) throw new Error(`session: made ${this.k} of ${e.leaves.length} recorded calls`);
  }

  /** what the cluster decided, as the page shows it */
  readout(movement: number) {
    return {
      state: this.u32(this.u32(movement + MV.CURRENT)) >>> 0,
      supply: this.f32(movement + MV.SUPPLY),
      band: thrustBandOf(this.f32(movement + MV.SUPPLY)),
    };
  }

  bytes(a: number, n: number): number[] { return Array.from({ length: n }, (_, i) => this.rd(a + i)); }
}
