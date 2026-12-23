// Makes a jetpack session (src/jetpackSession.ts) from a DAH_READABLE_LEAFLOG
// recording, and checks it: every entry is run by the session runner itself and the
// movement object must come out as the game left it.
//
//   node tools/jetpack-session.ts <leaf.log> <out.json> [--expect] [--xbe <default.xbe>]
//
// Per entry, the inputs are the bytes the cluster reads and did not write itself in
// that entry, where they differ from what the runner's memory already holds; per call
// out of the cluster, the bytes it wrote that the cluster read afterwards. Reads come
// from the recording's snapshot, else from the XBE's read-only sections; a read from
// neither is an error, not a guess.
import { createReadStream, readFileSync, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";
import * as J from "../src/jetpackMovement.ts";
import { SessionGuest, type Session, type SessionEntry, type SessionLeaf } from "../src/jetpackSession.ts";

type Range = { base: number; len: number; bytes: Uint8Array };
type Call = { va: number; ecx: number; args: number[]; eax: number; pushed: boolean; st0: number; delta: [number, Uint8Array][] };
type Rec = { routine: number; ecx: number; esp: number; args: number[]; ranges: Range[]; calls: Call[]; post: Uint8Array };

const u = (s: string) => parseInt(s, 16) >>> 0;
const hex = (s: string) => Uint8Array.from(s.match(/../g) ?? [], (h) => parseInt(h, 16));
const toHex = (b: number[]) => b.map((x) => x.toString(16).padStart(2, "0")).join("");

async function* parse(path: string): AsyncGenerator<Rec> {
  let r: Rec | null = null;
  const rl = createInterface({ input: createReadStream(path), crlfDelay: Infinity });
  for await (const line of rl) {
    const t = line.split(" ");
    switch (t[0]) {
      case "T": r = { routine: u(t[1]), ecx: u(t[2]), esp: u(t[3]), args: t.slice(4, 12).map(u), ranges: [], calls: [], post: new Uint8Array() }; break;
      case "G": r!.ranges.push({ base: u(t[1]), len: u(t[2]), bytes: hex(t[3] ?? "") }); break;
      case "C": {
        const st = new DataView(new ArrayBuffer(8));
        st.setBigUint64(0, BigInt("0x" + t[13]), true);
        r!.calls.push({
          va: u(t[1]), ecx: u(t[2]), args: t.slice(3, 11).map(u), eax: u(t[11]), pushed: t[12] === "1", st0: st.getFloat64(0, true),
          delta: t.slice(14).filter(Boolean).map((d) => { const [o, b] = d.split(":"); return [u(o), hex(b)] as [number, Uint8Array]; }),
        });
        break;
      }
      case "P": r!.post = hex(t[1] ?? ""); break;
      case "E": if (r) yield r; r = null; break;
    }
  }
}

class Image {
  private d: Uint8Array;
  private s: { va: number; vs: number; ra: number; rs: number; w: boolean }[] = [];
  constructor(path: string) {
    this.d = new Uint8Array(readFileSync(path));
    const v = new DataView(this.d.buffer, this.d.byteOffset);
    const base = v.getUint32(0x104, true), cnt = v.getUint32(0x11c, true), sh = v.getUint32(0x120, true) - base;
    for (let i = 0; i < cnt; i++) {
      const o = sh + i * 56;
      this.s.push({ va: v.getUint32(o + 4, true), vs: v.getUint32(o + 8, true), ra: v.getUint32(o + 12, true), rs: v.getUint32(o + 16, true), w: (v.getUint32(o, true) & 1) !== 0 });
    }
  }
  byte(va: number): number | undefined {
    for (const s of this.s)
      if (!s.w && va >= s.va && va < s.va + s.vs) return va - s.va < s.rs ? this.d[s.ra + va - s.va] : 0;
    return undefined;
  }
}

/** pass 1: run the cluster over the recording, noting what it reads */
class Harvest implements J.Guest {
  esp: number;
  k = 0;
  readonly local = new Map<number, number>();        // written this entry
  readonly by = new Map<number, number>();           // address -> the leaf that wrote it (-1: the cluster)
  readonly inputs = new Map<number, number>();
  readonly needed: Set<number>[];
  private rec: Rec; private image: Image; private runner: Map<number, number>;
  constructor(rec: Rec, image: Image, runner: Map<number, number>) {
    this.rec = rec; this.image = image; this.runner = runner;
    this.esp = rec.esp;
    this.needed = rec.calls.map(() => new Set<number>());
  }
  private snapshot(a: number): number | undefined {
    for (const r of this.rec.ranges) if (a >= r.base && a < r.base + r.len) return r.bytes[a - r.base];
    return this.image.byte(a);
  }
  private rd(a: number): number {
    a >>>= 0;
    const w = this.local.get(a);
    if (w !== undefined) {
      const j = this.by.get(a)!;
      if (j >= 0) this.needed[j].add(a);
      return w;
    }
    const v = this.snapshot(a);
    if (v === undefined) throw new Error(`read outside the recording and the image: ${a.toString(16)} (routine ${this.rec.routine.toString(16)})`);
    if (this.runner.get(a) !== v) this.inputs.set(a, v);
    return v;
  }
  private wr(a: number, v: number, who: number) { a >>>= 0; this.local.set(a, v & 0xff); this.by.set(a, who); }
  u8(a: number) { return this.rd(a); }
  u32(a: number) { return (this.rd(a) | this.rd(a + 1) << 8 | this.rd(a + 2) << 16 | this.rd(a + 3) << 24) >>> 0; }
  f32(a: number) { return J.floatOf(this.u32(a)); }
  setU8(a: number, v: number) { this.wr(a, v, -1); }
  setU32(a: number, v: number) { for (let i = 0; i < 4; i++) this.wr(a + i, (v >>> (8 * i)) & 0xff, -1); }
  setF32(a: number, v: number) { this.setU32(a, J.bitsOf(v)); }
  call(va: number, ecx: number, args: readonly number[]) {
    const routine = J.CLUSTER.get(va >>> 0);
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
    const j = this.k++, c = this.rec.calls[j];
    const at = `routine ${this.rec.routine.toString(16)} call ${j} to ${(va >>> 0).toString(16)}`;
    if (!c || c.va !== va >>> 0) throw new Error(`${at}: recorded ${c ? c.va.toString(16) : "nothing"}`);
    if (ecx !== 0 && c.ecx !== ecx >>> 0) throw new Error(`${at}: ecx recorded ${c.ecx.toString(16)} ours ${(ecx >>> 0).toString(16)}`);
    args.forEach((x, i) => { if (i < 8 && c.args[i] !== x >>> 0) throw new Error(`${at}: argument ${i} recorded ${c.args[i].toString(16)} ours ${(x >>> 0).toString(16)}`); });
    for (const [off, bytes] of c.delta) {
      let o = off;
      for (const b of bytes) { const a = this.addrOf(o++); if (a !== undefined) this.wr(a, b, j); }
    }
    return c.pushed ? { eax: c.eax, st0: c.st0 } : { eax: c.eax };
  }
  private addrOf(o: number): number | undefined {
    for (const r of this.rec.ranges) { if (o < r.len) return (r.base + o) >>> 0; o -= r.len; }
    return undefined;
  }
}

function runs(m: Map<number, number>): [number, string][] {
  const keys = [...m.keys()].sort((a, b) => a - b);
  const out: [number, string][] = [];
  let i = 0;
  while (i < keys.length) {
    const start = keys[i], bytes = [m.get(start)!];
    while (i + 1 < keys.length && keys[i + 1] === keys[i] + 1) { i++; bytes.push(m.get(keys[i])!); }
    out.push([start, toHex(bytes)]);
    i++;
  }
  return out;
}

const argv = process.argv.slice(2);
/** negative control: the supply nudged by one ulp before every entry - the check must see it */
const BREAK = argv.includes("--break");
if (BREAK) argv.splice(argv.indexOf("--break"), 1);
const EXPECT = argv.includes("--expect");
if (EXPECT) argv.splice(argv.indexOf("--expect"), 1);
const xi = argv.indexOf("--xbe");
const image = new Image(xi >= 0 ? argv.splice(xi, 2)[1] : "../../game_files/default.xbe");
const [inPath, outPath] = argv;

const JETPACK_VTABLE = 0x229a50;
const session: Session = { version: 1, movement: 0, character: 0, image: [], states: [], entries: [] };
const states = new Map<number, number>();
let runner: SessionGuest | null = null;
let ok = 0, bad = 0, firstBad = "";
const byRoutine = new Map<number, number>();
for await (const rec of parse(inPath)) {
  const subject = rec.ranges[0];
  if (!runner) runner = new SessionGuest(session);
  // the jetpack movement is the object with its vtable (0x229A50); the owner's current
  // movement (+0xC4) is it only while the jetpack is out
  const sdv = new DataView(subject.bytes.buffer, subject.bytes.byteOffset);
  if (!session.movement && sdv.getUint32(0, true) === JETPACK_VTABLE) {
    session.movement = subject.base;
    session.character = sdv.getUint32(J.MV.CHARACTER, true);
  }
  const h = new Harvest(rec, image, runner.mem);
  // the movement object as the game holds it on entry: whatever changed outside the
  // cluster since the last entry (the damage handler's +0xE8, ...) is an input too
  for (let i = 0; i < subject.len; i++) {
    const a = (subject.base + i) >>> 0;
    if (runner.mem.get(a) !== subject.bytes[i]) h.inputs.set(a, subject.bytes[i]);
  }
  const routine = J.CLUSTER.get(rec.routine)!;
  h.esp = rec.esp - routine.frame;
  routine.run(h, rec.ecx, rec.esp);
  if (h.k !== rec.calls.length) throw new Error(`routine ${rec.routine.toString(16)}: ${h.k} of ${rec.calls.length} recorded calls`);
  const leaves: SessionLeaf[] = rec.calls.map((c, j) => {
    const w = new Map<number, number>();
    for (const a of h.needed[j]) if (h.by.get(a) === j) w.set(a, h.local.get(a)!);
    // a byte a later leaf overwrote before it was read is not needed from this one;
    // a byte this leaf wrote and a later one rewrote is still needed if read between,
    // which `needed` only records against the last writer: keep every read byte this
    // leaf wrote, from the delta itself
    for (const [off, bytes] of c.delta) {
      let o = off;
      for (const b of bytes) {
        let q = o++, addr: number | undefined;
        for (const r of rec.ranges) { if (q < r.len) { addr = (r.base + q) >>> 0; break; } q -= r.len; }
        // kept: what the cluster reads later, and anything the call changed in the
        // movement object itself (a state change made by the game inside the call is
        // the game's answer, and the page shows the movement object)
        const inSubject = addr !== undefined && addr >= subject.base && addr < subject.base + subject.len;
        if (addr !== undefined && (inSubject || h.needed.some((s, k) => k >= j && s.has(addr!)))) w.set(addr, b);
      }
    }
    const leaf: SessionLeaf = { va: c.va, eax: c.eax, w: runs(w) };
    if (c.pushed) leaf.st0 = c.st0;
    return leaf;
  });
  const wp = rec.ranges.find((r) => r.base === 0x286768 && r.len === 4);
  const world = wp && new DataView(wp.bytes.buffer, wp.bytes.byteOffset).getUint32(0, true);
  const wr = rec.ranges.find((r) => r.base === world && r.len >= 0x10);
  if (!wr) throw new Error(`entry ${session.entries.length}: the world's clock is not in the recording (range @0x286768/0:0x14)`);
  const t = new DataView(wr.bytes.buffer, wr.bytes.byteOffset).getFloat32(0xc, true);
  const entry: SessionEntry = { r: rec.routine, t, ecx: rec.ecx, esp: rec.esp, in: runs(h.inputs), leaves };
  // pass 2: the runner itself, and the game's movement object after it
  let diverged = "";
  try {
    runner.run(entry, BREAK && subject.base === session.movement
      ? (g) => g.setU32(session.movement + J.MV.SUPPLY, g.u32(session.movement + J.MV.SUPPLY) ^ 1)
      : undefined);
  } catch (e) {
    diverged = String((e as Error).message ?? e);
  }
  const got = diverged ? "" : toHex(runner.bytes(subject.base, subject.len));
  const want = toHex(Array.from(rec.post.slice(0, subject.len)));
  if (got === want) ok++; else {
    bad++; firstBad ||= `entry ${session.entries.length} (${rec.routine.toString(16)})`;
    if (bad <= 3) {
      const d: string[] = [];
      for (let i = 0; i < got.length; i += 2) if (got.slice(i, i + 2) !== want.slice(i, i + 2)) d.push(`+${(i / 2).toString(16)}:${got.slice(i, i + 2)}/${want.slice(i, i + 2)}`);
      console.log(`entry ${session.entries.length} ${rec.routine.toString(16)} ecx ${rec.ecx.toString(16)} subject ${subject.base.toString(16)} ${diverged || `ours/game ${d.join(" ")}`}`);
    }
  }
  if (EXPECT) entry.expect = want;
  session.entries.push(entry);
  // the state record the movement points at now, and its crc where the recording has it
  if (session.movement && runner.mem.has(session.movement + J.MV.CURRENT)) {
    const recp = runner.u32(session.movement + J.MV.CURRENT);
    if (!states.has(recp))
      for (const r of rec.ranges)
        if (recp >= r.base && recp + 4 <= r.base + r.len) {
          states.set(recp, new DataView(r.bytes.buffer, r.bytes.byteOffset).getUint32(recp - r.base, true));
          break;
        }
  }
  byRoutine.set(rec.routine, (byRoutine.get(rec.routine) ?? 0) + 1);
}
session.states = [...states];
writeFileSync(outPath, JSON.stringify(session));
console.log(`state records: ${session.states.map(([a, c]) => `${a.toString(16)}=${c.toString(16)}`).join(" ")}`);
console.log(`${session.entries.length} entries (${[...byRoutine].map(([r, n]) => `${J.CLUSTER.get(r)?.name}:${n}`).join(" ")})`);
console.log(`movement object after each entry: ${ok} as the game left it, ${bad} not${firstBad ? ` (first: ${firstBad})` : ""}`);
process.exit(bad ? 1 : 0);
