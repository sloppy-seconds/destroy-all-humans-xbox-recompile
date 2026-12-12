// The lock (LT) and the mind read (LT+A) in the page, on the headless engine's pad:
// web/headless/src/targeting.ts does the choosing, docs/targeting-plan.md has the game's
// side. What can be targeted: placed objects whose type record has bit 0 of +0x14 set
// (the farm's cows, smaller animals, a vehicle, some props), while they are shown (a
// layer that has not started hides its objects).
//
// The marker and the beam are drawn here as plain shapes of our own -- a thin ring with
// four ticks, a line, a plain text box -- not the game's art. A scan plays the target
// type's thought (its cue, assets/src/thoughts.ts) through the page's audio, and shows
// its line (the disc's string table) while the voice plays.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { GameObject } from "../../assets/src/objects.ts";
import type { Thoughts, Thought } from "../../assets/src/thoughts.ts";
import { Targeting, ThoughtPicker, type Candidate, type View, type Vec3 } from "../../headless/src/targeting.ts";

const g2t = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);
const t2g = (v: THREE.Vector3): Vec3 => [v.x, -v.z, v.y];

/** the engine's button slots (headless/src/systems/input.ts BUTTONS) */
const BUTTON_A = 0, BUTTON_LT = 14;
/** how long a scan shows when its sound's length is not known, s */
const SCAN_SECONDS = 2.5;
const BLUE = 0x4fb4ff, RED = 0xff3b3b, GREY = 0xb0c4d0;

/** the type record's targetable bit (+0x14 bit 0) and its name CRC (+0x08) */
export function typeInfo(g: Group, ob: GameObject): { targetable: boolean; name: number } {
  const b = g.block(ob.type.block);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  return { targetable: (dv.getUint32(ob.type.offset + 0x14, true) & 1) !== 0, name: dv.getUint32(ob.type.offset + 8, true) >>> 0 };
}

interface Tracked {
  readonly key: string; readonly obj: THREE.Object3D; readonly typeName: number;
  /** from the model's geometry, in the object's own space: the box's centre, and half its diagonal (scaled) */
  readonly centre: THREE.Vector3; readonly radius: number;
}

export interface Pad { readonly buttons: readonly { readonly pressed: boolean }[] }

export class LockView {
  readonly group = new THREE.Group();          // in the scene (three.js space)
  private readonly tracked: Tracked[] = [];
  private readonly targeting = new Targeting();
  private readonly picker: ThoughtPicker<Thought> | null;
  private readonly marker: THREE.Group;
  private readonly markerMat = new THREE.LineBasicMaterial({ color: GREY, depthTest: false, transparent: true });
  private readonly beam: THREE.Line;
  private scanUntil = 0;
  private scanTarget: string | undefined;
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

  constructor(thoughts: Thoughts | null) {
    this.picker = thoughts ? new ThoughtPicker(thoughts.types) : null;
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
    const radius = ok ? (box.getSize(new THREE.Vector3()).length() / 2) * obj.scale.x : 1;
    this.tracked.push({ key, obj, typeName, centre, radius });
  }

  clear(): void { if (this.textBox) this.textBox.style.display = "none"; this.textToken++; this.tracked.length = 0; this.targeting.target = undefined; this.targeting.locked = false; this.marker.visible = false; this.beam.visible = false; }

  get count(): number { return this.tracked.length; }

  /** one frame: the player's position (game space), the camera, the pad; `now` in s */
  update(player: Vec3, camera: THREE.PerspectiveCamera, pad: Pad, now: number, width: number, height: number,
    control = true): void {
    const fwd = camera.getWorldDirection(new THREE.Vector3());
    const view: View = {
      player, forward: t2g(fwd), width, height,
      project: (p) => {
        const v = g2t(p[0], p[1], p[2]).project(camera);
        if (v.z > 1) return null;
        return [(v.x + 1) / 2 * width, (1 - v.y) / 2 * height];
      },
    };
    const cands: Candidate[] = [];
    const centres = new Map<string, THREE.Vector3>();
    for (const t of this.tracked) {
      if (!isShown(t.obj)) continue;
      const p = t.obj.getWorldPosition(new THREE.Vector3());
      cands.push({ key: t.key, pos: t2g(p), radius: t.radius, typeName: t.typeName });
      centres.set(t.key, t.obj.localToWorld(t.centre.clone()));
    }
    // no lock and no scan while the player has no control (a popup has the GUI's focus)
    const lt = control && (pad.buttons[BUTTON_LT]?.pressed ?? false), a = control && (pad.buttons[BUTTON_A]?.pressed ?? false);
    const st = this.targeting.update(view, cands, lt, now);
    const target = st.target;

    // A while locked: a scan of the target
    if (a && !this.lastA && st.locked && target && now >= this.scanUntil) {
      const th = this.picker?.pick(target.typeName);
      this.lastThought = th ? th.line : null;
      if (th) {
        this.onScan(target.typeName);
        const voice = this.playCue(th.cue);
        if (voice) this.cuesPlayed++;
        this.showText(this.lineText(th.line), voice, SCAN_SECONDS);
      }
      this.scanUntil = now + SCAN_SECONDS;
      this.scanTarget = target.key;
    }
    this.lastA = a;
    const scanning = now < this.scanUntil && target?.key === this.scanTarget;
    if (!scanning && now >= this.scanUntil) this.scanTarget = undefined;

    if (!target) { this.marker.visible = false; this.beam.visible = false; return; }
    const at = centres.get(target.key) ?? g2t(target.pos[0], target.pos[1], target.pos[2]);
    this.marker.visible = true;
    this.marker.position.copy(at);
    this.marker.quaternion.copy(camera.quaternion);       // facing the camera
    this.marker.scale.setScalar(Math.max(0.5, target.radius * 0.6));
    this.markerMat.color.setHex(scanning ? RED : st.locked ? BLUE : GREY);
    this.markerMat.opacity = st.locked || scanning ? 1 : 0.55;
    this.beam.visible = scanning;
    if (scanning) {
      const pos = this.beam.geometry.getAttribute("position") as THREE.BufferAttribute;
      const head = g2t(player[0], player[1], player[2] + 1.6);
      pos.setXYZ(0, head.x, head.y, head.z);
      pos.setXYZ(1, at.x, at.y, at.z);
      pos.needsUpdate = true;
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
    const t = this.targeting.target;
    return `targets ${this.tracked.length}; ${t ? `${this.targeting.locked ? "locked" : "on"} ${t.key}` : "none"}`
      + (this.lastThought !== null ? `; last thought ${this.lastThought.toString(16)}, ${this.cuesPlayed} voiced` : "");
  }
}

function isShown(o: THREE.Object3D): boolean {
  for (let x: THREE.Object3D | null = o; x; x = x.parent) if (!x.visible) return false;
  return true;
}
