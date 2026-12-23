// Replays a DAH_READABLE_TRACE_LOG recording (src/readable/registry.c) against the
// TypeScript ports in src/jetpackMovement.ts: for every record, the routine runs over
// the logged memory with its calls answered from the recording, and must make the same
// calls with the same arguments and leave the same bytes and argument area - the check
// DAH_READABLE=trace made of the C, made of the TS.
//
//   node tools/jetpack-replay.ts <log> [<log>...] [--xbe game_files/default.xbe]
//
// Reads that fall outside the logged ranges come from the XBE image (vtables and
// constants live there); a read outside both is reported, never guessed. The image also
// checks src/jetpackMovement.ts's constants against the bytes they were copied from.
import { createReadStream, readFileSync } from "node:fs";
import { createInterface } from "node:readline";
import * as J from "../src/jetpackMovement.ts";

type Range = { base: number; len: number; bytes: Uint8Array };
type Call = { va: number; ecx: number; args: number[]; eax: number; pushed: boolean; st0: number; delta: [number, Uint8Array][] };
type Rec = { routine: number; ecx: number; esp: number; args: number[]; mismatch: boolean; ranges: Range[]; calls: Call[]; post: Uint8Array; argsPost: Uint8Array };

const hex = (s: string) => Uint8Array.from(s.match(/../g) ?? [], (h) => parseInt(h, 16));
const u = (s: string) => parseInt(s, 16) >>> 0;

async function* parse(path: string): AsyncGenerator<Rec> {
  let r: Rec | null = null;
  const rl = createInterface({ input: createReadStream(path), crlfDelay: Infinity });
  for await (const line of rl) {
    const t = line.split(" ");
    switch (t[0]) {
      case "T":
        r = { routine: u(t[1]), ecx: u(t[2]), esp: u(t[3]), args: t.slice(4, 12).map(u), mismatch: t[12] === "1", ranges: [], calls: [], post: new Uint8Array(), argsPost: new Uint8Array() };
        break;
      case "G": r!.ranges.push({ base: u(t[1]), len: u(t[2]), bytes: hex(t[3] ?? "") }); break;
      case "C": {
        const st = new DataView(new ArrayBuffer(8));
        st.setBigUint64(0, BigInt("0x" + t[13]), true);
        r!.calls.push({
          va: u(t[1]), ecx: u(t[2]), args: t.slice(3, 11).map(u), eax: u(t[11]), pushed: t[12] === "1",
          st0: st.getFloat64(0, true),
          delta: t.slice(14).filter(Boolean).map((d) => { const [o, b] = d.split(":"); return [u(o), hex(b)] as [number, Uint8Array]; }),
        });
        break;
      }
      case "P": r!.post = hex(t[1] ?? ""); break;
      case "Q": r!.argsPost = hex(t[1] ?? ""); break;
      case "E": if (r) yield r; r = null; break;
    }
  }
}

class Image {
  private d: Uint8Array;
  private sections: { va: number; vs: number; ra: number; rs: number; writable: boolean }[] = [];
  /** only the read-only sections: a writable one holds the value it had on the disc,
   *  not the value the game had at the time of the record */
  constructor(path: string) {
    this.d = new Uint8Array(readFileSync(path));
    const v = new DataView(this.d.buffer, this.d.byteOffset);
    const base = v.getUint32(0x104, true), cnt = v.getUint32(0x11c, true), sh = v.getUint32(0x120, true) - base;
    for (let i = 0; i < cnt; i++) {
      const o = sh + i * 56;
      this.sections.push({ va: v.getUint32(o + 4, true), vs: v.getUint32(o + 8, true), ra: v.getUint32(o + 12, true), rs: v.getUint32(o + 16, true),
                           writable: (v.getUint32(o, true) & 1) !== 0 });   // XBE section flag 1

    }
  }
  /** `disc`: also the writable sections, as they are on the disc (for constants) */
  byte(va: number, disc = false): number | undefined {
    for (const s of this.sections)
      if ((disc || !s.writable) && va >= s.va && va < s.va + s.vs) return va - s.va < s.rs ? this.d[s.ra + va - s.va] : 0;
    return undefined;
  }
}

class Mismatch extends Error {}

class ReplayGuest implements J.Guest {
  k = 0;
  private rec: Rec;
  private image: Image;
  constructor(rec: Rec, image: Image) {
    this.rec = rec; this.image = image;
    for (const r of rec.ranges) r.bytes = r.bytes.slice();   // the run's own copy
  }
  private where(va: number): [Range, number] | null {
    va >>>= 0;
    for (const r of this.rec.ranges) if (va >= r.base && va < r.base + r.len) return [r, va - r.base];
    return null;
  }
  private rd(va: number): number {
    const w = this.where(va);
    if (w) return w[0].bytes[w[1]];
    const b = this.image.byte(va >>> 0);
    if (b === undefined) throw new Error(`read outside the logged ranges and the image: ${(va >>> 0).toString(16)}`);
    return b;
  }
  private wr(va: number, b: number): void {
    va >>>= 0;
    let logged = false;                      // every copy: one logged range may lie inside another
    for (const r of this.rec.ranges)
      if (va >= r.base && va < r.base + r.len) { r.bytes[va - r.base] = b & 0xff; logged = true; }
    if (!logged) throw new Mismatch(`write outside the logged ranges: ${va.toString(16)}`);
  }
  u8(va: number) { return this.rd(va); }
  u32(va: number) { return (this.rd(va) | this.rd(va + 1) << 8 | this.rd(va + 2) << 16 | this.rd(va + 3) << 24) >>> 0; }
  f32(va: number) { return J.floatOf(this.u32(va)); }
  setU8(va: number, v: number) { this.wr(va, v); }
  setU32(va: number, v: number) { for (let i = 0; i < 4; i++) this.wr(va + i, (v >>> (8 * i)) & 0xff); }
  setF32(va: number, v: number) { this.setU32(va, J.bitsOf(v)); }
  call(va: number, ecx: number, args: readonly number[]) {
    const k = this.k++;
    const c = this.rec.calls[k];
    const at = `call ${k} to ${(va >>> 0).toString(16)}`;
    if (!c) throw new Mismatch(`${at}: the original made only ${this.rec.calls.length} calls`);
    if (c.va !== va >>> 0) throw new Mismatch(`call ${k}: original called ${c.va.toString(16)}, ours ${(va >>> 0).toString(16)}`);
    if (ecx !== 0 && c.ecx !== ecx >>> 0) throw new Mismatch(`${at}: ecx original ${c.ecx.toString(16)} ours ${(ecx >>> 0).toString(16)}`);
    args.forEach((a, i) => {
      if (i < 8 && c.args[i] !== a >>> 0) throw new Mismatch(`${at}: argument ${i} original ${c.args[i].toString(16)} ours ${(a >>> 0).toString(16)}`);
    });
    for (const [off, bytes] of c.delta) {
      let o = off;
      for (const b of bytes) { this.setPacked(o++, b); }
    }
    return c.pushed ? { eax: c.eax, st0: c.st0 } : { eax: c.eax };
  }
  setPacked(o: number, b: number) {
    for (const r of this.rec.ranges) { if (o < r.len) { r.bytes[o] = b; return; } o -= r.len; }
  }
  packed(): Uint8Array {
    const out = new Uint8Array(this.rec.ranges.reduce((n, r) => n + r.len, 0));
    let o = 0;
    for (const r of this.rec.ranges) { out.set(r.bytes, o); o += r.len; }
    return out;
  }
}

const ROUTINES: Record<number, [string, (g: J.Guest, r: Rec) => void]> = {
  0x4f800: ["messageHandler", (g, r) => J.messageHandler(g, r.ecx, r.args[0])],
  0x4f9e0: ["jumpRequest", (g, r) => J.jumpRequest(g, r.ecx)],
  0x4fc30: ["thrustStep", (g, r) => J.thrustStep(g, r.ecx, r.esp)],
  0x54680: ["ownerMove", (g, r) => J.ownerMove(g, r.ecx, r.esp)],
  0x4f5c0: ["thrustBandUpdate", (g, r) => J.thrustBandUpdate(g, r.ecx)],
  0x4f7d0: ["stateClosed", (g, r) => J.stateClosed(g, r.ecx, r.args[0])],
  0x4ffd0: ["stateOpening", (g, r) => J.stateOpening(g, r.ecx, r.args[0], r.args[1])],
  0x50120: ["stateActive", (g, r) => J.stateActive(g, r.ecx, r.args[0], r.esp + 8)],
  0x50300: ["stateSputter", (g, r) => J.stateSputter(g, r.ecx, r.args[0])],
  0x503d0: ["stateHit", (g, r) => J.stateHit(g, r.ecx, r.args[0])],
  0x504e0: ["stateInactive", (g, r) => J.stateInactive(g, r.ecx, r.args[0])],
  0x505e0: ["stateClosing", (g, r) => J.stateClosing(g, r.ecx, r.args[0])],
  0x4fb50: ["putAway", (g, r) => J.putAway(g, r.ecx)],
  0x4fba0: ["shutdown", (g, r) => J.shutdown(g, r.ecx)],
  0x50fc0: ["ownerHorizSpeed", (g, r) => J.ownerHorizSpeed(g, r.ecx, r.esp)],
  0x54060: ["ownerSteer", (g, r) => J.ownerSteer(g, r.ecx, r.esp)],
  0x54200: ["ownerApply", (g, r) => J.ownerApply(g, r.ecx, r.esp)],
  0x54590: ["ownerLift", (g, r) => { J.ownerLift(g, r.ecx, r.esp); }],
  0x51270: ["ownerUpdate", (g, r) => J.ownerUpdate(g, r.ecx, r.esp)],
  0x991a0: ["fsmTick", (g, r) => J.fsmTick(g, r.ecx, r.args[0], r.args[1])],
};

function check(rec: Rec, image: Image): string | null {
  const entry = ROUTINES[rec.routine];
  if (!entry) return `no TS port registered for ${rec.routine.toString(16)}`;
  const g = new ReplayGuest(rec, image);
  try {
    entry[1](g, rec);
  } catch (e) {
    if (e instanceof Mismatch) return e.message;
    throw new Error(`${entry[0]} (ecx ${rec.ecx.toString(16)}, esp ${rec.esp.toString(16)}, ranges ${rec.ranges.map((r) => `${r.base.toString(16)}+${r.len.toString(16)}`).join(" ")}) after ${g.k} calls: ${(e as Error).message}`);
  }
  if (g.k !== rec.calls.length) return `ours made ${g.k} of the original's ${rec.calls.length} calls`;
  // the frame range (it holds esp) is replayed, not compared; the argument area is
  const got = g.packed();
  if (BREAK) got[0x10] ^= 1;                        // negative control
  let o = 0;
  for (const r of rec.ranges) {
    const isFrame = rec.esp >= r.base && rec.esp < r.base + r.len;
    if (!isFrame)
      for (let i = 0; i < r.len; i++)
        if (got[o + i] !== rec.post[o + i])
          return `range ${r.base.toString(16)} +0x${i.toString(16)}: original ${rec.post[o + i].toString(16)} ours ${got[o + i].toString(16)}`;
    o += r.len;
  }
  for (let i = 0; i < rec.argsPost.length; i++)
    if (g.u8(rec.esp + 4 + i) !== rec.argsPost[i])
      return `argument area +0x${i.toString(16)}: original ${rec.argsPost[i].toString(16)} ours ${g.u8(rec.esp + 4 + i).toString(16)}`;
  return null;
}

/** The composed run: the whole cluster in TS, only calls out of it answered from the
 *  log (a DAH_READABLE_LEAFLOG recording). Arguments are pushed and frames made as the
 *  C does, because callees are handed stack addresses and those are compared. */
class ComposedGuest extends ReplayGuest {
  esp: number;
  constructor(rec: Rec, image: Image) { super(rec, image); this.esp = rec.esp; }
  override call(va: number, ecx: number, args: readonly number[]) {
    const routine = J.CLUSTER.get(va >>> 0);
    if (!routine) return super.call(va, ecx, args);
    const esp0 = this.esp;
    for (let i = args.length; i-- > 0;) { this.esp -= 4; this.setU32(this.esp, args[i]); }
    this.esp -= 4; this.setU32(this.esp, 0xca11bac0);
    const r = this.enter(routine, ecx);
    this.esp = esp0;
    return { eax: (r ?? 0) >>> 0 };
  }
  enter(routine: J.ClusterRoutine, ecx: number): number | void {
    const E0 = this.esp;
    this.esp = E0 - routine.frame;
    const r = routine.run(this, ecx, E0);
    this.esp = E0;
    return r;
  }
}

/** carried movement-object bytes between entries, by base address */
const carried = new Map<number, Uint8Array>();
const external = new Map<number, number>();   // offset -> times changed outside the cluster

function checkComposed(rec: Rec, image: Image): string | null {
  const routine = J.CLUSTER.get(rec.routine);
  if (!routine) return `${rec.routine.toString(16)} is not in the TS cluster`;
  const subject = rec.ranges[0];
  const prev = carried.get(subject.base);
  if (prev) for (let i = 0; i < subject.len; i++) if (prev[i] !== subject.bytes[i]) external.set(i, (external.get(i) ?? 0) + 1);
  const g = new ComposedGuest(rec, image);
  try {
    g.enter(routine, rec.ecx);
  } catch (e) {
    if (e instanceof Mismatch) return e.message;
    throw new Error(`${routine.name} (ecx ${rec.ecx.toString(16)}, esp ${rec.esp.toString(16)}) after ${g.k} recorded calls: ${(e as Error).message}\n${(e as Error).stack}`);
  }
  if (g.k !== rec.calls.length) return `ours made ${g.k} of the recorded ${rec.calls.length} calls out of the cluster`;
  const got = g.packed();
  if (BREAK) got[0x10] ^= 1;
  carried.set(subject.base, got.slice(0, subject.len));
  let o = 0;
  for (let r = 0; r < rec.ranges.length - 1; r++) {        // the last range is the stack window
    const R = rec.ranges[r];
    for (let i = 0; i < R.len; i++)
      if (got[o + i] !== rec.post[o + i])
        return `range ${R.base.toString(16)} +0x${i.toString(16)}: game ${rec.post[o + i].toString(16)} ours ${got[o + i].toString(16)}`;
    o += R.len;
  }
  for (let i = 0; i < rec.argsPost.length; i++)
    if (g.u8(rec.esp + 4 + i) !== rec.argsPost[i])
      return `argument area +0x${i.toString(16)}: game ${rec.argsPost[i].toString(16)} ours ${g.u8(rec.esp + 4 + i).toString(16)}`;
  return null;
}

function checkConstants(image: Image): string[] {
  const bad: string[] = [];
  const dv = new DataView(new ArrayBuffer(4));
  for (const [name, va] of Object.entries(J.K_VA)) {
    for (let i = 0; i < 4; i++) dv.setUint8(i, image.byte(va + i, true) ?? 0);
    const v = dv.getFloat32(0, true), want = J.K[name as keyof typeof J.K];
    if (v !== want) bad.push(`${name} at ${va.toString(16)}: image ${v}, jetpackMovement.ts ${want}`);
  }
  return bad;
}

const argv = process.argv.slice(2);
const BREAK = argv.includes("--break");
if (BREAK) argv.splice(argv.indexOf("--break"), 1);
const COMPOSED = argv.includes("--composed");
if (COMPOSED) argv.splice(argv.indexOf("--composed"), 1);
const xi = argv.indexOf("--xbe");
const xbe = xi >= 0 ? argv.splice(xi, 2)[1] : "../../game_files/default.xbe";
const image = new Image(xbe);
const bad = checkConstants(image);
for (const b of bad) console.log(`CONSTANT ${b}`);

const stats = new Map<number, { calls: number; mismatches: number; skipped: number; first?: string }>();
for (const path of argv) {
  for await (const rec of parse(path)) {
    const s = stats.get(rec.routine) ?? { calls: 0, mismatches: 0, skipped: 0 };
    stats.set(rec.routine, s);
    if (rec.mismatch) { s.skipped++; continue; }   // the C itself disagreed: nothing to hold TS to
    s.calls++;
    const why = COMPOSED ? checkComposed(rec, image) : check(rec, image);
    if (why) { s.mismatches++; s.first ??= why; }
  }
}
let failed = bad.length > 0;
for (const [va, s] of [...stats].sort((a, b) => a[0] - b[0])) {
  const name = ROUTINES[va]?.[0] ?? J.CLUSTER.get(va)?.name ?? "?";
  console.log(`${va.toString(16).padStart(8, "0")} ${name.padEnd(18)} records=${s.calls} mismatches=${s.mismatches}${s.skipped ? ` skipped=${s.skipped}` : ""}${s.first ? `  first: ${s.first}` : ""}`);
  if (s.mismatches) failed = true;
}
if (COMPOSED && external.size)
  console.log("changed outside the cluster between entries (movement object offset: times): " +
    [...external].sort((a, b) => a[0] - b[0]).map(([o, n]) => `+0x${o.toString(16)}:${n}`).join(" "));
process.exit(failed ? 1 : 0);
