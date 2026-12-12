// node tools/lockon-replay.ts <trace.jsonl> [<group dir>]
//
// Checks web/headless/src/targeting.ts against the game, bit for bit. The trace comes
// from the game with the readable target update in predict mode:
//   DAH_READABLE=on DAH_READABLE_ONLY=0xA0AB0,0x9FFF0,0x9FF70,0x9FED0
//   DAH_LOCKON_PREDICT=1 DAH_LOCKON_TRACE=<file>
// (src/readable/lockon.c). Each line is one frame: what the update was given (the
// component's fields before, the camera, the viewport, the character, the objects the
// query found, line of sight) and what the original left (the fields after, both
// candidate lists). Each frame starts from the game's fields, runs the port, and every
// field and list entry is compared. The first line holds the game's trig tables, which
// are compared with fastmath.ts's.
//
// The configs are read from the player's disc: the owner's type record, by the name
// CRC in the trace, in the group (default game_files/blocks/sites/farm).
// Runtime state only, nothing from the disc, is in the trace; it is not to be committed.

import { readFileSync } from "node:fs";
import { openGroup } from "../../assets/src/node.ts";
import { ACOS_TABLE, COS_TABLE, bitsOf, floatOf } from "../src/fastmath.ts";
import {
  Targeting, readTargetConfig, queryKeeps, queryCentre, type Frame, type TObject, type TargetConfig, type TargetRef,
} from "../src/targeting.ts";

const T_TYPE = 0x1d9d48ec;
const [tracePath, groupDir = new URL("../../../game_files/blocks/sites/farm", import.meta.url).pathname] = process.argv.slice(2);
if (!tracePath) { console.error("usage: node tools/lockon-replay.ts <trace.jsonl> [<group dir>]"); process.exit(2); }

const g = openGroup(groupDir);
const configs = new Map<number, TargetConfig>();
function config(crc: number): TargetConfig {
  let c = configs.get(crc);
  if (!c) {
    const e = g.dir.entries.find((x) => x.type >>> 0 === T_TYPE && x.name >>> 0 === crc);
    if (!e) throw new Error(`no type record ${crc.toString(16)} in ${groupDir}`);
    const b = g.block(e.block);
    c = readTargetConfig(new DataView(b.buffer, b.byteOffset, b.byteLength), e.offset);
    configs.set(crc, c);
  }
  return c;
}

const F = floatOf;
const v3 = (a: number[]) => [F(a[0]), F(a[1]), F(a[2])] as const;
interface RawObj { id: number; pos: number[]; r28: number; r2c: number; flags?: number; accept?: number; kind?: number; los?: number }
const obj = (r: RawObj): TObject => ({
  id: r.id >>> 0, pos: v3(r.pos), radius: F(r.r28), refRadius: F(r.r2c), flags: r.flags ?? 0,
  accept: !!r.accept, kindOk: r.kind === undefined ? true : !!r.kind,
});

// field offsets from +0xF4, as words
const W0 = 0xf4, wi = (o: number) => (o - W0) / 4;
function load(t: Targeting, w: number[]): void {
  t.camPos = [F(w[wi(0xf4)]), F(w[wi(0xf8)]), F(w[wi(0xfc)])];
  t.yaw = F(w[wi(0x100)]); t.pitch = F(w[wi(0x104)]);
  const ref = (o: number): TargetRef => ({ x: F(w[wi(o)]), y: F(w[wi(o + 4)]), z: F(w[wi(o + 8)]), radius: F(w[wi(o + 12)]), id: w[wi(o + 16)] >>> 0 });
  t.sel = ref(0x108); t.cur = ref(0x11c);
  t.selTime = F(w[wi(0x1a4)]); t.lostTime = F(w[wi(0x1a8)]);
  t.f1ac = w[wi(0x1ac)] & 0xff; t.f1ad = (w[wi(0x1ac)] >>> 8) & 0xff;
  t.flicked = w[wi(0x1b0)] & 0xff;
  t.stickX = F(w[wi(0x1b4)]); t.stickY = F(w[wi(0x1b8)]);
  t.mode = w[wi(0x1bc)] >>> 0;
  t.request = w[wi(0x1c0)] & 0xff;
}
function store(t: Targeting, before: number[]): number[] {
  const w = before.slice(), B = bitsOf;
  const put = (o: number, u: number) => { w[wi(o)] = u >>> 0; };
  put(0xf4, B(t.camPos[0])); put(0xf8, B(t.camPos[1])); put(0xfc, B(t.camPos[2]));
  put(0x100, B(t.yaw)); put(0x104, B(t.pitch));
  const ref = (o: number, r: TargetRef) => { put(o, B(r.x)); put(o + 4, B(r.y)); put(o + 8, B(r.z)); put(o + 12, B(r.radius)); put(o + 16, r.id); };
  ref(0x108, t.sel); ref(0x11c, t.cur);
  put(0x1a4, B(t.selTime)); put(0x1a8, B(t.lostTime));
  put(0x1ac, (before[wi(0x1ac)] & 0xffff0000) | (t.f1ad << 8) | t.f1ac);
  put(0x1b0, (before[wi(0x1b0)] & 0xffffff00) | t.flicked);
  put(0x1b4, B(t.stickX)); put(0x1b8, B(t.stickY));
  put(0x1bc, t.mode);
  put(0x1c0, (before[wi(0x1c0)] & 0xffffff00) | t.request);
  return w;
}

const lines = readFileSync(tracePath, "utf8").split("\n").filter((l) => l.length);
const head = JSON.parse(lines[0]) as { cos: number[]; acos: number[]; clearedRef: number[] };
let tableBad = 0;
head.cos.forEach((u, i) => { if (bitsOf(COS_TABLE[i]) !== u >>> 0) tableBad++; });
head.acos.forEach((u, i) => { if (bitsOf(ACOS_TABLE[i]) !== u >>> 0) tableBad++; });
console.log(`tables: ${head.cos.length + head.acos.length} entries, ${tableBad} differ; cleared ref ${head.clearedRef.join(",")}`);

let frames = 0, bad = 0, skipped = 0, entries = 0, locked = 0, selected = 0, notesBad = 0, unkept = 0, partial = 0;
const shown = new Set<string>();
for (const line of lines.slice(1)) {
  let r: any;
  try { r = JSON.parse(line); } catch { partial++; continue; }
  if (r.skip) { skipped++; continue; }
  const cands: TObject[] = (r.cands ?? []).map(obj);
  const los = new Map<number, boolean>();
  for (const c of r.cands ?? []) los.set(c.id >>> 0, !!c.los);
  const byId = new Map<number, TObject>();
  if (r.refs[0]) { const o = obj(r.refs[0]); byId.set(o.id, o); los.set(o.id, !!r.refs[0].los); }
  if (r.refs[1]) { const o = obj({ ...r.refs[1], accept: 1 }); if (!byId.has(o.id)) byId.set(o.id, o); }
  for (const c of cands) byId.set(c.id, c);
  const owner = r.owner ? { locking: !!r.owner.locking, config: config(r.owner.config >>> 0) } : null;
  const fr: Frame = {
    now: F(r.now), canTarget: !!r.canTarget, mayLock: !!r.mayLock, samePose: !!r.samePose, moveState: r.move >>> 0,
    char: v3(r.char), facing: [F(r.facing[0]), F(r.facing[1])], owner,
    camera: r.camera === "none" ? "none" : r.camera === null ? null : { flags: r.camera.flags, back: v3(r.camera.fwd), pos: v3(r.camera.pos) },
    viewport: { m: r.viewport.m.map(F), sx: F(r.viewport.sx), sy: F(r.viewport.sy), near: F(r.viewport.near), w: r.viewport.w, h: r.viewport.h },
    found: cands,
    resolve: (id) => byId.get(id >>> 0),
    lineOfSight: (o) => los.get(o.id) ?? false,
  };
  // the query's own test must keep every object the game's query returned
  if (owner) for (const c of cands) if (!queryKeeps(c, true, queryCentre(fr.char), owner.config.setA.range)) unkept++;

  const t = new Targeting();
  let notes = 0;
  t.notify = { highlight: () => notes++, ownerSelected: () => notes++, ownerCleared: () => notes++, mode: () => notes++ };
  load(t, r.before);
  t.update(fr);
  frames++;
  const got = store(t, r.before);
  const diffs: string[] = [];
  got.forEach((u, i) => { if (u !== r.after[i] >>> 0) diffs.push(`+${(W0 + 4 * i).toString(16)} ${u.toString(16)} want ${(r.after[i] >>> 0).toString(16)}`); });
  for (let k = 0; k < 2; k++) {
    const want: number[][] = r.lists[k], have = t.lists[k];
    entries += have.length;
    if (want.length !== have.length) { diffs.push(`list ${k}: ${have.length} entries, want ${want.length}`); continue; }
    want.forEach((e, i) => {
      const h = have[i], hv = [bitsOf(h.score), bitsOf(h.a), bitsOf(h.b), h.obj.id];
      hv.forEach((x, j) => { if (x >>> 0 !== e[j] >>> 0) diffs.push(`list ${k}[${i}].${j} ${(x >>> 0).toString(16)} want ${(e[j] >>> 0).toString(16)}`); });
    });
  }
  if (notes !== r.notes) notesBad++;
  if (t.mode) locked++;
  if (t.sel.id >>> 0 !== 0xffffffff && t.sel.id !== 0) selected++;
  if (diffs.length) {
    bad++;
    const k = diffs.map((d) => d.split(" ")[0]).join(",");
    if (!shown.has(k) && shown.size < 12) { shown.add(k); console.log(`loop ${r.loop}: ${diffs.slice(0, 6).join("; ")}`); }
  }
}
console.log(`frames ${frames}, mismatched ${bad}, skipped ${skipped}, partial lines ${partial}; list entries ${entries}; `
  + `selected ${selected}, locked ${locked}; notification counts differing ${notesBad}; query-kept failures ${unkept}`);
process.exit(bad || tableBad || unkept ? 1 : 0);
