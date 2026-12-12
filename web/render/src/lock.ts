// The lock (LT) and the mind read (LT+A) in the page, on the headless engine's pad.
//
// The choosing is the game's own targeting update, ported exactly
// (web/headless/src/targeting.ts, checked bit for bit against a trace of the game by
// web/headless/tools/lockon-replay.ts). This file gives it what the game's world would:
//   - the camera and viewport, from the page's camera, in the game's conventions;
//   - the objects: placed objects whose type record has bit 0 of +0x14 set (the farm's
//     cows, smaller animals, a vehicle, some props), while they are shown;
//   - the configs: the lock's and the scan's type records, read from the disc.
// What the page cannot give exactly (each a checkbox under "Follow-ups" in docs/targeting-plan.md):
//   - line of sight: there is no collision world, so every object is in sight;
//   - an object's radius (its +0x6C, computed by the game at run time; not found on the
//     disc yet): here half its model's box diagonal, scaled; the TargetRef's radius is
//     0.8 of it, as in the game (0x225DCC);
//   - the abilities that own the targeting run as the game was seen to run them on the
//     farm route, not yet ported from their code: LT begins the lock once the body is
//     within 0.3 of the ground (0x09A6C0), A while locked starts the scan, whose first
//     state lasts 0.5 s and whose scan state 1.0 s (measured: 15 and 30 frames at 30 Hz).
//
// The marker, the beam and the text box are drawn here as plain shapes of our own, not
// the game's art. A scan plays the target type's thought (its cue, assets/src/thoughts.ts)
// through the page's audio, and shows its line (the disc's string table) while it plays.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { GameObject } from "../../assets/src/objects.ts";
import type { Thoughts, Thought } from "../../assets/src/thoughts.ts";
import { f } from "../../headless/src/fastmath.ts";
import {
  Targeting, ThoughtPicker, readTargetConfig, queryKeeps, queryCentre, LOCK_CONFIG_CRC, SCAN_CONFIG_CRC,
  type Frame, type TObject, type TargetConfig, type Vec3, type Viewport,
} from "../../headless/src/targeting.ts";

const g2t = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);
const t2g = (v: THREE.Vector3): Vec3 => [v.x, -v.z, v.y];

/** the engine's button slots (headless/src/systems/input.ts BUTTONS) */
const BUTTON_A = 0, BUTTON_LT = 14;
/** the lock waits for the body to be this near the ground (0x225C40) */
const LOCK_HEIGHT = f(0.3);
/** the scan's two states, as measured in the game (not yet ported), s */
const SCAN_WINDUP = 0.5, SCAN_TIME = 1.0;
/** the TargetRef's radius over the object's (0x012000: 0x225DCC) */
const REF_RADIUS = f(0.8);
const BLUE = 0x4fb4ff, RED = 0xff3b3b, GREY = 0xb0c4d0;
const T_TYPE = 0x1d9d48ec;

/** the type record's targetable bit (+0x14 bit 0) and its name CRC (+0x08) */
export function typeInfo(g: Group, ob: GameObject): { targetable: boolean; name: number } {
  const b = g.block(ob.type.block);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  return { targetable: (dv.getUint32(ob.type.offset + 0x14, true) & 1) !== 0, name: dv.getUint32(ob.type.offset + 8, true) >>> 0 };
}

/** the lock's and the scan's configs: their type records in the group, by name CRC */
export function readLockConfigs(g: Group): { lock: TargetConfig; scan: TargetConfig } | null {
  const read = (crc: number) => {
    const e = g.dir.entries.find((x) => x.type >>> 0 === T_TYPE && x.name >>> 0 === crc);
    if (!e) return null;
    const b = g.block(e.block);
    return readTargetConfig(new DataView(b.buffer, b.byteOffset, b.byteLength), e.offset);
  };
  const lock = read(LOCK_CONFIG_CRC), scan = read(SCAN_CONFIG_CRC);
  return lock && scan ? { lock, scan } : null;
}

interface Tracked {
  readonly id: number; readonly key: string; readonly obj: THREE.Object3D; readonly typeName: number;
  /** from the model's geometry, in the object's own space: the box's centre, and half its diagonal */
  readonly centre: THREE.Vector3; readonly halfDiagonal: number;
}

export interface Pad { readonly buttons: readonly { readonly pressed: boolean }[] }

/** what the page knows of the player */
export interface PlayerState {
  /** game space */
  readonly pos: Vec3;
  /** the body's facing, radians in the game's xy plane */
  readonly facing: number;
  /** over the ground below */
  readonly height: number;
}

type Owner = "lock" | "scan";

export class LockView {
  readonly group = new THREE.Group();          // in the scene (three.js space)
  private readonly tracked: Tracked[] = [];
  private readonly byId = new Map<number, Tracked>();
  private readonly targeting = new Targeting();
  private readonly picker: ThoughtPicker<Thought> | null;
  private readonly configs: { lock: TargetConfig; scan: TargetConfig } | null;
  private readonly marker: THREE.Group;
  private readonly markerMat = new THREE.LineBasicMaterial({ color: GREY, depthTest: false, transparent: true });
  private readonly beam: THREE.Line;
  /** the ability that owns the targeting (component +0x58), and each one's lock flag (+0x34) */
  private owner: Owner = "lock";
  private readonly locking = { lock: false, scan: false };
  private scanPhase: "none" | "windup" | "scan" = "none";
  private phaseAt = 0;
  private scanTarget: number | undefined;
  private lastA = false;
  /** the last scan, for the panel and test drivers: the thought's line CRC, or null */
  lastThought: number | null = null;
  /** start a cue by name CRC: a promise that settles when it ends, or null when it
   *  could not start (no audio, an unknown cue) */
  playCue: (crc: number) => Promise<void> | null = () => null;
  /** a thought line's text (the string table, by the line's CRC) */
  lineText: (crc: number) => string | undefined = () => undefined;
  /** the thought's text box over the canvas: our own plain box (attach()) */
  private textBox: HTMLDivElement | null = null;
  private canvas: HTMLElement | null = null;
  private textToken = 0;
  /** a scan read the target type's thought: the type's name CRC (what the scan keeps
   *  at +0x108 for mission.GetLastTypeThought) */
  onScan: (typeName: number) => void = () => {};
  /** scans whose thought's cue started */
  cuesPlayed = 0;

  constructor(thoughts: Thoughts | null, configs: { lock: TargetConfig; scan: TargetConfig } | null) {
    this.picker = thoughts ? new ThoughtPicker(thoughts.types) : null;
    this.configs = configs;
    // the marker: a unit ring with four ticks, scaled to the target's size each frame
    const pts: THREE.Vector3[] = [];
    for (let i = 0; i <= 48; i++) { const a = (i / 48) * Math.PI * 2; pts.push(new THREE.Vector3(Math.cos(a), Math.sin(a), 0)); }
    this.marker = new THREE.Group();
    this.marker.add(new THREE.Line(new THREE.BufferGeometry().setFromPoints(pts), this.markerMat));
    const ticks: THREE.Vector3[] = [];
    for (const [x, y] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) ticks.push(new THREE.Vector3(x * 0.8, y * 0.8, 0), new THREE.Vector3(x * 1.25, y * 1.25, 0));
    this.marker.add(new THREE.LineSegments(new THREE.BufferGeometry().setFromPoints(ticks), this.markerMat));
    this.marker.renderOrder = 999;
    this.marker.visible = false;
    this.beam = new THREE.Line(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(), new THREE.Vector3()]),
      new THREE.LineBasicMaterial({ color: RED, depthTest: false, transparent: true, opacity: 0.85 }));
    this.beam.renderOrder = 999;
    this.beam.visible = false;
    this.group.add(this.marker, this.beam);
  }

  /** a placed object that can be targeted (its type's bit is set) */
  add(key: string, obj: THREE.Object3D, typeName: number): void {
    // the geometry's boxes (bind pose for a skin), not Box3.setFromObject: a skinned
    // mesh's world box there comes out several times the model's size
    obj.updateMatrixWorld(true);
    const inv = obj.matrixWorld.clone().invert(), box = new THREE.Box3(), part = new THREE.Box3();
    obj.traverse((m) => {
      const geo = (m as THREE.Mesh).geometry;
      if (!geo) return;
      if (!geo.boundingBox) geo.computeBoundingBox();
      box.union(part.copy(geo.boundingBox!).applyMatrix4(m.matrixWorld).applyMatrix4(inv));
    });
    const ok = !box.isEmpty();
    const centre = ok ? box.getCenter(new THREE.Vector3()) : new THREE.Vector3();
    const halfDiagonal = ok ? box.getSize(new THREE.Vector3()).length() / 2 : 1;
    const t: Tracked = { id: this.tracked.length + 1, key, obj, typeName, centre, halfDiagonal };
    this.tracked.push(t);
    this.byId.set(t.id, t);
  }

  clear(): void {
    if (this.textBox) this.textBox.style.display = "none";
    this.textToken++;
    this.tracked.length = 0; this.byId.clear();
    this.targeting.sel.id = -1; this.targeting.cur.id = -1; this.targeting.mode = 0;
    this.owner = "lock"; this.locking.lock = this.locking.scan = false; this.scanPhase = "none";
    this.marker.visible = false; this.beam.visible = false;
  }

  get count(): number { return this.tracked.length; }

  private object(t: Tracked): TObject {
    const p = t.obj.getWorldPosition(new THREE.Vector3());
    const pos = t2g(p).map(f) as unknown as Vec3;
    const radius = f(t.halfDiagonal * t.obj.scale.x);
    return { id: t.id, pos, radius, refRadius: f(radius * REF_RADIUS), flags: 0, accept: true, kindOk: true };
  }

  /** the camera as the game's: the backward axis, the position, and a viewport whose
   *  matrix takes game space to a view with x left, y up and z ahead */
  private static view(camera: THREE.PerspectiveCamera, w: number, h: number): { back: Vec3; pos: Vec3; vp: Viewport } {
    camera.updateMatrixWorld();
    const dir = camera.getWorldDirection(new THREE.Vector3()).negate();
    const back = t2g(dir).map(f) as unknown as Vec3;
    const pos = t2g(camera.getWorldPosition(new THREE.Vector3())).map(f) as unknown as Vec3;
    const G = new THREE.Matrix4().set(1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1);   // game to three.js
    const S = new THREE.Matrix4().makeScale(-1, 1, -1);                                  // three.js camera to the game's view
    const M = S.multiply(camera.matrixWorldInverse.clone()).multiply(G);
    const sy = Math.tan((camera.fov * Math.PI) / 360);
    return { back, pos, vp: { m: M.elements.map(f), sx: f(sy * camera.aspect), sy: f(sy), near: f(camera.near), w: w | 0, h: h | 0 } };
  }

  /** one frame: the player, the camera, the pad; `now` in s */
  update(player: PlayerState, camera: THREE.PerspectiveCamera, pad: Pad, now: number, width: number, height: number,
    control = true): void {
    const cfgs = this.configs;
    if (!cfgs) return;
    const { back, pos: camPos, vp } = LockView.view(camera, width, height);
    const shown = this.tracked.filter((t) => isShown(t.obj)).map((t) => this.object(t));
    const shownById = new Map(shown.map((o) => [o.id, o] as const));
    const char: Vec3 = [f(player.pos[0]), f(player.pos[1]), f(player.pos[2])];
    const frame = (): Frame => {
      const config = cfgs[this.owner];
      const centre = queryCentre(char);
      return {
        now: f(now), canTarget: control, mayLock: control, samePose: false, moveState: 0, char,
        facing: [f(player.facing), 0], owner: { locking: this.locking[this.owner], config },
        camera: { flags: 0, back, pos: camPos }, viewport: vp,
        found: shown.filter((o) => queryKeeps(o, true, centre, config.setA.range)),
        resolve: (id) => shownById.get(id),
        lineOfSight: () => true,                    // no collision world (the stated gap)
      };
    };
    const t = this.targeting;
    // the abilities, as the game was seen to run them (see the head of this file)
    const lt = control && (pad.buttons[BUTTON_LT]?.pressed ?? false);
    const a = control && (pad.buttons[BUTTON_A]?.pressed ?? false);
    const begin = (o: Owner) => {
      this.owner = o;
      this.locking[o] = true;
      const c = cfgs[o];
      const req = c.lockAsks1 ? 1 : c.lockAsks2 ? 2 : 0;
      if (req) t.setMode(req, frame());
    };
    if (this.scanPhase === "windup" && now - this.phaseAt >= SCAN_WINDUP) {
      this.scanPhase = "scan"; this.phaseAt = now;
      this.read(t.selected(frame()));
      if (t.mode && !t.request) t.setMode(0, frame());          // 0x097D70
    } else if (this.scanPhase === "scan" && now - this.phaseAt >= SCAN_TIME) {
      this.scanPhase = "none"; this.scanTarget = undefined;
      t.setMode(0, frame());                                    // the scan ends (0x098050)
      this.locking.scan = false; this.owner = "lock"; this.locking.lock = false;
    }
    if (this.owner === "lock") {
      if (lt && !this.locking.lock && player.height <= LOCK_HEIGHT) begin("lock");
      else if (!lt && this.locking.lock) { this.locking.lock = false; t.setMode(0, frame()); }
      if (a && !this.lastA && t.mode && this.locking.lock) {
        this.scanTarget = t.sel.id;
        this.scanPhase = "windup"; this.phaseAt = now;
        begin("scan");
      }
    }
    this.lastA = a;
    t.update(frame());

    const sel = t.selected(frame());
    const scanning = this.scanPhase === "scan" && sel?.id === this.scanTarget;
    const tr = sel ? this.byId.get(sel.id) : undefined;
    if (!tr || !sel) { this.marker.visible = false; this.beam.visible = false; return; }
    const at = tr.obj.localToWorld(tr.centre.clone());
    this.marker.visible = true;
    this.marker.position.copy(at);
    this.marker.quaternion.copy(camera.quaternion);       // facing the camera
    this.marker.scale.setScalar(Math.max(0.5, sel.radius * 0.6));
    this.markerMat.color.setHex(scanning ? RED : t.mode ? BLUE : GREY);
    this.markerMat.opacity = t.mode || scanning ? 1 : 0.55;
    this.beam.visible = scanning;
    if (scanning) {
      const p = this.beam.geometry.getAttribute("position") as THREE.BufferAttribute;
      const head = g2t(player.pos[0], player.pos[1], player.pos[2] + 1.6);
      p.setXYZ(0, head.x, head.y, head.z);
      p.setXYZ(1, at.x, at.y, at.z);
      p.needsUpdate = true;
    }
  }

  /** the scan state's start: the target type's thought, its voice and its line */
  private read(target: TObject | undefined): void {
    const tr = target ? this.byId.get(target.id) : undefined;
    if (!tr) { this.lastThought = null; return; }
    const th = this.picker?.pick(tr.typeName);
    this.lastThought = th ? th.line : null;
    if (!th) return;
    this.onScan(tr.typeName);
    const voice = this.playCue(th.cue);
    if (voice) this.cuesPlayed++;
    this.showText(this.lineText(th.line), voice, SCAN_TIME);
  }

  /** put the thought's text box over `canvas` (the renderer's) */
  attach(canvas: HTMLElement): void {
    this.canvas = canvas;
    const b = document.createElement("div");
    b.style.cssText = "position: fixed; display: none; pointer-events: none; z-index: 5; max-width: 46%;"
      + " padding: 8px 16px; border-radius: 14px; border: 1px solid rgba(120, 200, 255, 0.55);"
      + " background: rgba(6, 18, 32, 0.62); color: #e8f4ff; font: 600 15px/1.35 system-ui, sans-serif;"
      + " text-align: center; transform: translate(-50%, -50%); white-space: pre-wrap;";
    document.body.appendChild(b);
    this.textBox = b;
  }

  detach(): void { this.textBox?.remove(); this.textBox = null; this.canvas = null; }

  /** show a thought's text until its voice ends (at least `min` seconds) */
  private showText(text: string | undefined, voice: Promise<void> | null, min: number): void {
    const b = this.textBox, c = this.canvas;
    if (!b || !c || !text) return;
    const token = ++this.textToken;
    const r = c.getBoundingClientRect();
    b.textContent = text;
    b.style.left = `${r.left + r.width / 2}px`;
    b.style.top = `${r.top + r.height * 0.76}px`;
    b.style.display = "block";
    const atLeast = new Promise<void>((res) => setTimeout(res, min * 1000));
    void Promise.all([atLeast, voice ?? Promise.resolve()]).then(() => {
      if (token === this.textToken) b.style.display = "none";
    });
  }

  /** for the panel */
  describe(): string {
    const t = this.targeting, sel = t.sel.id >= 0 ? this.byId.get(t.sel.id) : undefined;
    const state = this.scanPhase !== "none" ? `scanning (${this.scanPhase})` : t.mode ? `locked (mode ${t.mode})` : "on";
    return `targets ${this.tracked.length}; ${sel ? `${state} ${sel.key}` : "none"}`
      + (this.lastThought !== null ? `; last thought ${this.lastThought.toString(16)}, ${this.cuesPlayed} voiced` : "")
      + (this.configs ? "" : "; no lock config on this disc group");
  }
}

function isShown(o: THREE.Object3D): boolean {
  for (let x: THREE.Object3D | null = o; x; x = x.parent) if (!x.visible) return false;
  return true;
}
