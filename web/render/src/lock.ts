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
//   - the abilities that own the targeting (LT's lock, LT+A's scan) are the game's,
//     ported from their readable C (web/headless/src/powers.ts), with their timing from
//     the disc; the page answers for them that every target is a creature that does not
//     refuse, that the energy meter is full, and that LT's release ends the owner.
//
// The marker, the beam and the text box are drawn here as plain shapes of our own, not
// the game's art. A scan plays the target type's thought (its cue, assets/src/thoughts.ts)
// through the page's audio, and shows its line (the disc's string table) while it plays.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { GameObject } from "../../assets/src/objects.ts";
import type { Thoughts, Thought } from "../../assets/src/thoughts.ts";
import { f } from "../../headless/src/fastmath.ts";
import { Powers, readScanTiming, type Component, type ScanTarget } from "../../headless/src/powers.ts";
import {
  Targeting, ThoughtPicker, readTargetConfig, queryKeeps, queryCentre, LOCK_CONFIG_CRC, SCAN_CONFIG_CRC,
  type Frame, type TObject, type TargetConfig, type Vec3, type Viewport,
} from "../../headless/src/targeting.ts";

const g2t = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);
const t2g = (v: THREE.Vector3): Vec3 => [v.x, -v.z, v.y];

/** the engine's button slots (headless/src/systems/input.ts BUTTONS) */
const BUTTON_A = 0, BUTTON_LT = 14;
/** the TargetRef's radius over the object's (0x012000: 0x225DCC) */
const REF_RADIUS = f(0.8);
const BLUE = 0x4fb4ff, RED = 0xff3b3b, GREY = 0xb0c4d0;
const T_TYPE = 0x1d9d48ec;

/** the type record's targetable bit (+0x14 bit 0), its name CRC (+0x08), and what a
 *  mind read takes (+0x508: how many pulses' worth; 0xA16C0) */
export function typeInfo(g: Group, ob: GameObject): { targetable: boolean; name: number; resistance: number } {
  const b = g.block(ob.type.block);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const o = ob.type.offset;
  return {
    targetable: (dv.getUint32(o + 0x14, true) & 1) !== 0, name: dv.getUint32(o + 8, true) >>> 0,
    resistance: o + 0x50c <= dv.byteLength ? f(dv.getFloat32(o + 0x508, true)) : 0,
  };
}

export interface LockConfigs { readonly lock: TargetConfig; readonly scan: TargetConfig; readonly timing: ReturnType<typeof readScanTiming> & object }

/** the lock's and the scan's configs (their type records in the group, by name CRC), and
 *  the scan's timing: its config's and the two effect records' it names (their +0x74) */
/** a type record (type 0x1D9D48EC) in the group by name CRC */
export function typeRecord(g: Group, crc: number): { dv: DataView; at: number } | null {
  const e = g.dir.entries.find((x) => x.type >>> 0 === T_TYPE && x.name >>> 0 === crc);
  if (!e) return null;
  const b = g.block(e.block);
  return { dv: new DataView(b.buffer, b.byteOffset, b.byteLength), at: e.offset };
}

export function readLockConfigs(g: Group): LockConfigs | null {
  const record = (crc: number) => typeRecord(g, crc);
  const l = record(LOCK_CONFIG_CRC), sc = record(SCAN_CONFIG_CRC);
  if (!l || !sc) return null;
  const timing = readScanTiming(sc.dv, sc.at, (crc) => {
    const r = record(crc);
    return r && r.at + 0x78 <= r.dv.byteLength ? r.dv.getFloat32(r.at + 0x74, true) : undefined;
  });
  if (!timing) return null;
  return { lock: readTargetConfig(l.dv, l.at), scan: readTargetConfig(sc.dv, sc.at), timing };
}

interface Tracked {
  readonly id: number; readonly key: string; readonly obj: THREE.Object3D; readonly typeName: number;
  /** its type's +0x508 */ readonly resistance: number;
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

export class LockView {
  readonly group = new THREE.Group();          // in the scene (three.js space)
  private readonly tracked: Tracked[] = [];
  private readonly byId = new Map<number, Tracked>();
  private readonly targeting = new Targeting();
  private readonly picker: ThoughtPicker<Thought> | null;
  private readonly configs: LockConfigs | null;
  private powers: Powers | null;
  private lastNow: number | undefined;
  /** the camera last passed to update(); test drivers project the marker with it */
  lastCamera: THREE.PerspectiveCamera | null = null;
  private readonly marker: THREE.Group;
  private readonly markerMat = new THREE.LineBasicMaterial({ color: GREY, depthTest: false, transparent: true });
  private readonly beam: THREE.Line;
  /** the last scan, for the panel and test drivers: the thought's line CRC, or null */
  lastThought: number | null = null;
  /** start a cue by name CRC: a promise that settles when it ends, or null when it
   *  could not start (no audio, an unknown cue) */
  playCue: (crc: number) => Promise<void> | null = () => null;
  /** a thought line's text (the string table, by the line's CRC) */
  lineText: (crc: number) => string | undefined = () => undefined;
  /**
   * The game's own thought display: called with the thought's text (and the voice
   * duration the typewriter should pace by) when a read completes, and with null
   * when it should clear. Return true when the game's display took it - the
   * `Hud::WeaponCortex` Changed path through the display tree - and the plain
   * HTML box is skipped.
   */
  onThought: (text: string | null, voDuration: number | undefined) => boolean = () => false;
  /** the thought's text box over the canvas: our own plain box (attach()) */
  private textBox: HTMLDivElement | null = null;
  private canvas: HTMLElement | null = null;
  private textToken = 0;
  /** a scan read the target type's thought: the type's name CRC (what the scan keeps
   *  at +0x108 for mission.GetLastTypeThought) */
  onScan: (typeName: number) => void = () => {};
  /** scans whose thought's cue started */
  cuesPlayed = 0;

  constructor(thoughts: Thoughts | null, configs: LockConfigs | null) {
    this.picker = thoughts ? new ThoughtPicker(thoughts.types) : null;
    this.configs = configs;
    this.powers = configs ? new Powers(configs.timing, configs, { read: (t) => this.read(t.id) }) : null;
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

  /**
   * Replace the placeholder ring with the game's own reticle model
   * (`gui_target_reticle`, the geometry `HUD::TargetReticle` draws). The model is
   * normalised to the placeholder's unit size, so the per-frame placement, camera
   * facing, and radius scaling are unchanged; it is drawn over the world like the
   * game's HUD-space reticle (no depth test).
   */
  setReticle(obj: THREE.Object3D): void {
    // the model is authored for the HUD camera (x across, z up, depth -y, see
    // hud3d.ts): stand its plane up into the marker's XY so the camera-facing
    // billboard shows it face-on.
    const wrap = new THREE.Group();
    wrap.rotation.x = -Math.PI / 2;
    wrap.add(obj);
    const box = new THREE.Box3().setFromObject(wrap);
    const size = box.getSize(new THREE.Vector3());
    const k = 2 / Math.max(size.x, size.y, 1e-6);   // the unit ring spans 2 across
    const c = box.getCenter(new THREE.Vector3());
    wrap.scale.setScalar(k);
    wrap.position.set(-c.x * k, -c.y * k, -c.z * k);
    wrap.traverse((x) => {
      const m = (x as THREE.Mesh).material as THREE.Material | THREE.Material[] | undefined;
      for (const mm of Array.isArray(m) ? m : m ? [m] : []) {
        mm.depthTest = false; mm.depthWrite = false; mm.transparent = true;
      }
    });
    this.marker.clear();
    this.marker.add(wrap);
    this.marker.renderOrder = 999;
  }

  /** a placed object that can be targeted (its type's bit is set) */
  add(key: string, obj: THREE.Object3D, typeName: number, resistance: number): void {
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
    const t: Tracked = { id: this.tracked.length + 1, key, obj, typeName, resistance, centre, halfDiagonal };
    this.tracked.push(t);
    this.byId.set(t.id, t);
  }

  clear(): void {
    if (this.textBox) this.textBox.style.display = "none";
    this.textToken++;
    this.tracked.length = 0; this.byId.clear();
    this.targeting.sel.id = -1; this.targeting.cur.id = -1; this.targeting.mode = 0;
    if (this.configs) this.powers =
      new Powers(this.configs.timing, this.configs, { read: (t) => this.read(t.id) });
    this.lastNow = undefined;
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
    this.lastCamera = camera;
    const cfgs = this.configs, pw = this.powers;
    if (!cfgs || !pw) return;
    const dt = this.lastNow === undefined ? 0 : Math.min(0.1, Math.max(0, now - this.lastNow));
    this.lastNow = now;
    const { back, pos: camPos, vp } = LockView.view(camera, width, height);
    const shown = this.tracked.filter((t) => isShown(t.obj)).map((t) => this.object(t));
    const shownById = new Map(shown.map((o) => [o.id, o] as const));
    const char: Vec3 = [f(player.pos[0]), f(player.pos[1]), f(player.pos[2])];
    const frame = (): Frame => {
      const config = cfgs[pw.owner];
      const centre = queryCentre(char);
      return {
        now: f(now), canTarget: control, mayLock: control, samePose: false, moveState: 0, char,
        facing: [f(player.facing), 0], owner: { locking: pw.locking[pw.owner], config },
        camera: { flags: 0, back, pos: camPos }, viewport: vp,
        found: shown.filter((o) => queryKeeps(o, true, centre, config.setA.range)),
        resolve: (id) => shownById.get(id),
        lineOfSight: () => true,                    // no collision world (the stated gap)
      };
    };
    const t = this.targeting;
    const comp: Component = {
      get mode() { return t.mode; }, get request() { return t.request; },
      setMode: (req) => t.setMode(req, frame()),
    };
    const lt = control && (pad.buttons[BUTTON_LT]?.pressed ?? false);
    const a = control && (pad.buttons[BUTTON_A]?.pressed ?? false);
    const selNow = t.mode ? t.selected(frame()) : undefined;
    const target: ScanTarget | undefined = selNow
      ? { id: selNow.id, resistance: this.byId.get(selNow.id)?.resistance ?? 0, creature: true, refuses: false }
      : undefined;
    pw.frame({ dt, lt, a, height: player.height, target }, comp);
    t.update(frame());

    const sel = t.selected(frame());
    const scanning = pw.reading && sel?.id === pw.scanTarget?.id;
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

  /** the read's start (0xA1AF0's enter): the target type's thought, its voice and its line */
  private read(id: number): void {
    const tr = this.byId.get(id);
    if (!tr) { this.lastThought = null; return; }
    const th = this.picker?.pick(tr.typeName);
    this.lastThought = th ? th.line : null;
    if (!th) return;
    this.onScan(tr.typeName);
    const voice = this.playCue(th.cue);
    if (voice) this.cuesPlayed++;
    const text = this.lineText(th.line);
    const vo = this.configs ? 1 / this.configs.timing.beamRate : 1;
    if (text && this.onThought(text, vo)) {
      // the game's bubble shows it; clear it when the voice ends, as the box does
      const token = ++this.textToken;
      void Promise.all([new Promise<void>((res) => setTimeout(res, vo * 1000)), voice ?? Promise.resolve()])
        .then(() => { if (token === this.textToken) this.onThought(null, undefined); });
    } else {
      this.showText(text, voice, vo);
    }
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
    const pw = this.powers;
    const phase = pw?.owner === "scan" ? ({ [0x12067e39]: "windup", [0xf159a33f]: "read", [0xe626bbfa]: "end" } as Record<number, string>)[pw.scanState] : undefined;
    const state = phase ? `scanning (${phase})` : t.mode ? `locked (mode ${t.mode})` : "on";
    return `targets ${this.tracked.length}; ${sel ? `${state} ${sel.key}` : "none"}`
      + (this.lastThought !== null ? `; last thought ${this.lastThought.toString(16)}, ${this.cuesPlayed} voiced` : "")
      + (this.configs ? "" : "; no lock config on this disc group");
  }
}

function isShown(o: THREE.Object3D): boolean {
  for (let x: THREE.Object3D | null = o; x; x = x.parent) if (!x.visible) return false;
  return true;
}
