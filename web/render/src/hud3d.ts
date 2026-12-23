// The HUD's 3D display objects (the `3D` class, 0xFB060, and the classes built on it,
// such as HUD::HealthAndConcentration3D): a model from the level's data drawn into the
// object's laid-out rectangle, on a transparent layer between the 3D view and the 2D
// HUD (hud.ts).
//
// SetGeometry names the model (0xFAD20 looks the CRC up across lod, skin, model and
// mesh). Only rigid `model` and `mesh` records are drawn here; a `skin` or `lod`
// stays an outline frame (hud.ts).
//
// The camera, as read. Each object has a camera of its own (0x1A0270; per draw
// 0x1A02D0, from 0xFA940 event 9). Its viewport is the object's rectangle (0xFA940
// copies the laid-out position and size, over the screen size, into the camera;
// 0x19FE80 scales them back). The view looks along the game's +y with z up: x' = x,
// y' = z, depth = -y (0x1A0090, a fixed matrix). The projection is x * -16 and
// y * 16 * (screen width / screen height) over depth (0x19FE80, [0x2288F4] = 8; the
// zoom factors at camera +0x14 and +0x18 stay 1 in the scripts read). So a unit
// covers (w / 2) * 16 / depth pixels across and (h / 2) * 21.33 / depth down: in a
// wide, short rectangle the model is squashed vertically by (4/3) * h / w, and the
// bar frames are authored tall to allow for it.
//
// What is the viewer's. The depth that puts a model in front of the camera is not
// found (the models sit about their own origin). The scale across is therefore
// measured: 48 screen units per model unit. Fitting each model's widest x to half its
// box gave 48.2 for the radar (a 120-wide box) and 47.8 for the bar frames (574
// wide), both matching a capture of the game; the same 48 puts the objective help
// screen's panel (a 640 x 480 box) round its title and text boxes, and its dimming
// backdrop past every screen edge. Models are not cut at their boxes: at this scale
// the weapon panel reaches 53 units left of its 135-wide box, and cutting it there
// (as a viewport would) cut it in half, while the radar, uncut, keeps the round
// outline a capture shows. The vertical scale follows the game's rule above,
// but never under 0.56 of the across scale. That floor is measured from a capture of the game (the bar frames: 4.56
// units across by 0.45 down show as about 190 by 12 pixels); for the bars' 574 x 25
// box the rule as read gives 0.05, which the capture rules out, so some part of the
// read is wrong or missing. The origin is the rectangle's centre, as in the game,
// except that a model with the bar attach point is centred on it vertically (also
// from the capture). Sizes are approximate.
//
// The health bar (HUD::HealthAndConcentration3D, 0x5F920; draw 0x5FBD0): three rows
// of 20 blips laid over each other along the frame model's attach point 0x0EA3461B
// (0x5FF10, 0x5FE50; web/assets/src/objects.ts, locators). Blip i of a row starts
// at -width/2 + i * width * 0.05 along the attach point's x axis, is width * 0.8 / 19
// wide, and is height * fill tall about its y axis; a fill at or under 0.01 is not
// drawn. Each blip is the whole of the SetMaterialBlips texture in its row's colour.
// The colours: the constructor (0x5F920) sets all three rows white (+0x538, +0x548,
// +0x558, RGBA floats); the handler 0x5FF90 sets them from the natives
// SetColourBlipsBackground (0x448F0F38, row 0), SetColourBlipsNormal (0xEFAB49D9,
// row 1) and SetColourBlipsOvercharged (0x932F6913, row 2) through 0xF8800: r, g, b
// times 1/255 ([0x2342B4]), alpha as given. The farm's script
// (gui_site_display_main_alien_health_and_concentration.lua) sets (40, 72, 126),
// (101, 188, 241) and (230, 124, 30). The draw (0x5FBD0) walks the rows' colours
// from +0x538 in steps of 0x10 alongside the fills. Row 0 is always full; rows 1 and
// 2 ease (by 0.2 a frame, native 0xB0C82F05) toward a value of 0..40 blips (0x5FA40):
// 0x600B0 reads it as the local player character's [+0x370] / [+0x368] (the energy
// meter the scripts call concentration: player.SetConcentrationMax, docs/
// mind-read-fidelity-plan.md row 5), clamped to [0, 40]. Its producer is not ported,
// so it is drawn here at 20, one full row - a placeholder, not the game's value. The
// frame model has a second attach point, on the right-hand bar, that no code reads.
import * as THREE from "three";
import type { GuiDisplay, DisplayObject } from "../../headless/src/systems/display.ts";
import { SCREEN_W, SCREEN_H } from "../../headless/src/systems/display.ts";
import type { Group } from "../../assets/src/group.ts";
import type { Entry } from "../../assets/src/dir.ts";
import type { Materials } from "../../assets/src/material.ts";
import { modelParts, locators, hierarchy, poses } from "../../assets/src/objects.ts";
import { T } from "../../assets/src/types.ts";
import { stringCrc } from "../../headless/src/crc.ts";
import { mesh, applyBlend, type TextureCache } from "./build.ts";

const MODEL_CLASSES = new Set(["3D", "HUD::HealthAndConcentration3D"]);
const num = (v: unknown, d = 0) => (typeof v === "number" ? v : typeof v === "string" && v.trim() !== "" && Number.isFinite(Number(v)) ? Number(v) : d);
type M16 = [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number];

/** the bar's attach point (0x5FF10) */
const BAR_LOCATOR = 0x0EA3461B;
const BLIPS = 20;
/** the value rows 1 and 2 show, in blips (0..40); see the header */
const BAR_VALUE = 20;
const BAR_RATE = 0.2;
/** screen units (of 640 x 480) per model unit, across (see the header) */
const ACROSS = 48;
/** the least vertical scale, as a fraction of the across one (see the header) */
const MIN_DOWN = 0.56;

interface Bar { base: THREE.Vector3; ax: THREE.Vector3; ay: THREE.Vector3; w: number; h: number }
interface Built { obj: THREE.Object3D; bar?: Bar }

export class Hud3D {
  readonly canvas: HTMLCanvasElement;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly g: Group;
  private readonly mats: Materials;
  private readonly tex: TextureCache;
  private readonly built = new Map<number, Built | null>();
  private readonly blipMats = new Map<number, THREE.Material | null>();
  private matNames: Map<number, Entry> | undefined;
  private readonly scene = new THREE.Scene();
  private readonly camera = new THREE.OrthographicCamera(-1, 1, 1, -1, -1000, 1000);
  private readonly ambient = new THREE.AmbientLight(0xffffff, 0.12);
  private readonly sun = new THREE.DirectionalLight(0xffffff, 1);
  /** per object: the bar rows' eased fills (+0x40C, 3 x 20) */
  private readonly fills = new WeakMap<DisplayObject, Float32Array>();
  /** the classes this layer draws: hud.ts leaves them to it */
  static readonly classes = MODEL_CLASSES;

  constructor(g: Group, mats: Materials, tex: TextureCache) {
    this.g = g; this.mats = mats; this.tex = tex;
    this.canvas = document.createElement("canvas");
    Object.assign(this.canvas.style, { position: "fixed", pointerEvents: "none", zIndex: "1" });
    this.renderer = new THREE.WebGLRenderer({ canvas: this.canvas, alpha: true, antialias: true });
    this.renderer.setClearColor(0x000000, 0);
    this.renderer.autoClear = false;
    this.scene.add(this.ambient, this.sun);
    document.body.appendChild(this.canvas);
  }

  /** where the game's 640 x 480 screen is, in canvas pixels: its corner and scale */
  private frame = { x: 0, y: 0, k: 1 };

  /** cover `view` (the 3D view) and put the game's screen where `frame` (the 2D
   *  HUD's 4:3 canvas) is. Models are not cut at their boxes' edges (see the header),
   *  so one past the screen's edge reaches the view's, as it would a TV's */
  place(frame: CSSStyleDeclaration, view: { left: number; top: number; width: number; height: number }): void {
    Object.assign(this.canvas.style, { left: `${view.left}px`, top: `${view.top}px`, width: `${view.width}px`, height: `${view.height}px` });
    const w = Math.max(1, Math.round(view.width * devicePixelRatio));
    const h = Math.max(1, Math.round(view.height * devicePixelRatio));
    if (this.canvas.width !== w || this.canvas.height !== h) this.renderer.setSize(w, h, false);
    this.frame = {
      x: (parseFloat(frame.left) - view.left) * devicePixelRatio,
      y: (parseFloat(frame.top) - view.top) * devicePixelRatio,
      k: (parseFloat(frame.width) * devicePixelRatio) / SCREEN_W,
    };
  }

  dispose(): void { this.renderer.dispose(); this.canvas.remove(); }

  /** the model a SetGeometry name stands for, built once, with its bar attach point */
  private model(name: string): Built | null {
    const crc = stringCrc(name) >>> 0;
    if (this.built.has(crc)) return this.built.get(crc)!;
    let out: Built | null = null;
    const me = this.g.find(T.model, crc);
    if (me) {
      const grp = new THREE.Group();
      for (const part of modelParts(this.g, this.mats.ptr, me)) {
        const o = mesh(this.g, part.mesh, this.mats, this.tex);
        if (!o) continue;
        o.matrixAutoUpdate = false;
        o.matrix.set(...(part.pose as M16));
        grp.add(o);
      }
      if (grp.children.length) {
        out = { obj: grp };
        const loc = locators(this.g, this.mats.ptr, me).find((l) => l.name === BAR_LOCATOR);
        const ps = poses(hierarchy(this.g, this.mats.ptr, me));
        if (loc && ps[loc.node]) {
          // 0x5F840: the attach point's frame, its x and y axes, and its start
          const L = new THREE.Matrix4().set(...(ps[loc.node] as M16)).multiply(new THREE.Matrix4().set(...(loc.matrix as M16)));
          const ax = new THREE.Vector3(1, 0, 0).transformDirection(L);
          const ay = new THREE.Vector3(0, 1, 0).transformDirection(L);
          const [w, h] = loc.size;
          out.bar = { base: new THREE.Vector3().setFromMatrixPosition(L).addScaledVector(ax, -0.5 * w), ax, ay, w, h };
        }
      }
    } else {
      const ms = this.g.find(T.mesh, crc);
      const o = ms ? mesh(this.g, ms, this.mats, this.tex) : null;
      out = o ? { obj: o } : null;
    }
    this.built.set(crc, out);
    return out;
  }

  /** the SetMaterialBlips material, textured, blended as the game blends it */
  private blipMaterial(name: string): THREE.Material | null {
    const crc = stringCrc(name) >>> 0;
    if (this.blipMats.has(crc)) return this.blipMats.get(crc)!;
    // 0x5FF10 matches the name against the model's materials' own names (record +4),
    // not their directory keys
    if (!this.matNames) {
      this.matNames = new Map();
      for (const e of this.g.dir.entries) {
        if (e.type !== T.material) continue;
        const b = this.g.bytes(e);
        if (b.length >= 8) this.matNames.set(new DataView(b.buffer, b.byteOffset, 8).getUint32(4, true), e);
      }
    }
    const me = this.matNames.get(crc);
    const slot = me && this.mats.stages(me)[0];
    const map = slot ? this.tex.get(slot) : null;
    let m: THREE.Material | null = null;
    if (me) {
      m = new THREE.MeshBasicMaterial({ map, vertexColors: true, side: THREE.DoubleSide, transparent: true, depthWrite: false, depthTest: false });
      applyBlend(m, this.mats, me);
    }
    this.blipMats.set(crc, m);
    return m;
  }

  /** the blips of a HealthAndConcentration3D, in the model's space (0x5FBD0) */
  private blips(o: DisplayObject, bar: Bar): THREE.Mesh | null {
    const name = o.props.get("SetMaterialBlips")?.[0];
    const mat = typeof name === "string" ? this.blipMaterial(name) : null;
    if (!mat) return null;
    let f = this.fills.get(o);
    if (!f) { f = new Float32Array(3 * BLIPS).fill(1); this.fills.set(o, f); }
    // 0x5FA40: rows 1 and 2 ease toward on (index < value + 20) or off
    for (let i = BLIPS; i < 3 * BLIPS; i++) f[i] += ((i < BAR_VALUE + BLIPS ? 1 : 0) - f[i]) * BAR_RATE;
    const pos: number[] = [], uv: number[] = [], col: number[] = [], idx: number[] = [];
    const { base, ax, ay, w, h } = bar;
    const step = w * 0.05, bw = w * (0.8 / 19);
    const p = new THREE.Vector3();
    // the rows' colours (+0x538 + 0x10 x row); unset, the constructor's white
    const ROW_NATIVES = ["SetColourBlipsBackground", "SetColourBlipsNormal", "SetColourBlipsOvercharged"];
    const rgba = ROW_NATIVES.map((n) => {
      const a = o.props.get(n);
      return a ? [num(a[0]) / 255, num(a[1]) / 255, num(a[2]) / 255, num(a[3], 1)] : [1, 1, 1, 1];
    });
    for (let row = 0; row < 3; row++) {
      const [cr, cg, cb, ca] = rgba[row];
      for (let i = 0; i < BLIPS; i++) {
        const v = f[row * BLIPS + i];
        if (v <= 0.01) continue;
        const half = h * 0.5 * v;
        const n = pos.length / 3;
        for (const [dx, dy, u, t] of [[0, -1, 0, 1], [0, 1, 0, 0], [1, -1, 1, 1], [1, 1, 1, 0]]) {
          p.copy(base).addScaledVector(ax, step * i + bw * dx).addScaledVector(ay, half * dy);
          pos.push(p.x, p.y, p.z); uv.push(u, t); col.push(cr, cg, cb, ca);
        }
        idx.push(n, n + 1, n + 2, n + 2, n + 1, n + 3);
      }
    }
    if (!idx.length) return null;
    const geo = new THREE.BufferGeometry();
    geo.setAttribute("position", new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute("uv", new THREE.Float32BufferAttribute(uv, 2));
    geo.setAttribute("color", new THREE.Float32BufferAttribute(col, 4));
    geo.setIndex(idx);
    const m = new THREE.Mesh(geo, mat);
    m.renderOrder = 1;
    return m;
  }

  /** draw every visible 3D object of `d` */
  draw(d: GuiDisplay | undefined): void {
    const r = this.renderer;
    r.setScissorTest(false);
    r.clear();
    if (!d) return;
    for (const o of d.visible()) {
      if (!MODEL_CLASSES.has(o.type)) continue;
      const geo = o.props.get("SetGeometry")?.[0];
      if (typeof geo !== "string") continue;
      const m = this.model(geo);
      if (!m) continue;
      this.one(o, m);
    }
    r.setScissorTest(false);
  }

  private one(o: DisplayObject, b: Built): void {
    const [x, y] = o.at, [w, h] = o.extent;
    if (w <= 0 || h <= 0) return;
    const axis = o.props.get("SetProcessRotationAxis");
    const deg = num(o.props.get("SetProcessRotation")?.[0]);
    const turn = new THREE.Matrix4();
    if (axis && deg) {
      const ax = new THREE.Vector3(num(axis[0]), num(axis[1]), num(axis[2]));
      if (ax.lengthSq() > 0) turn.makeRotationAxis(ax.normalize(), (deg * Math.PI) / 180);
    }
    // game (x, y, z) -> view (-x, z, y): the game's view matrix (0x1A0090) and its
    // x-mirroring projection (-16), as a three.js camera looking down -z
    const toView = new THREE.Matrix4().set(-1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1);
    const root = new THREE.Group();
    root.matrixAutoUpdate = false;
    root.matrix.copy(toView).multiply(turn);
    root.add(b.obj);
    const bl = b.bar && o.type === "HUD::HealthAndConcentration3D" ? this.blips(o, b.bar) : null;
    if (bl) root.add(bl);
    this.scene.add(root);
    root.updateMatrixWorld(true);
    // the whole root, not the frame model alone: the blips sit at the bar locator,
    // which after toView lands outside the frame's z range, so a frame-only box put
    // them past near / far and they were clipped (depthTest off does not stop that)
    const box = new THREE.Box3().setFromObject(root);
    if (!box.isEmpty()) {
      // a fixed scale across (see the header); down by the game's aspect rule
      const down = ACROSS * Math.max((4 / 3) * (h / w), MIN_DOWN);
      const mid = b.bar ? new THREE.Vector3().copy(b.bar.base).applyMatrix4(root.matrix).y : 0;
      // the box's centre in canvas pixels; the camera spans the whole canvas
      const { x: fx, y: fy, k } = this.frame;
      const CW = this.canvas.width, CH = this.canvas.height;
      const cx = fx + (x + w / 2) * k, cy = fy + (y + h / 2) * k;
      const c = this.camera;
      c.left = -cx / (k * ACROSS); c.right = (CW - cx) / (k * ACROSS);
      c.top = mid + cy / (k * down); c.bottom = mid - (CH - cy) / (k * down);
      c.position.set(0, 0, box.max.z + 10); c.near = 0; c.far = box.max.z - box.min.z + 20;
      c.updateProjectionMatrix(); c.updateMatrixWorld();
      const amb = o.props.get("SetLightAmbient");
      this.ambient.intensity = amb ? num(amb[0]) / 255 : 0.12;
      const ld = o.props.get("SetLightDir");
      const dir = new THREE.Vector3(ld ? num(ld[0]) : 1, ld ? num(ld[1]) : 1, ld ? num(ld[2]) : 1).applyMatrix4(toView);
      this.sun.position.copy(dir);
      const lc = o.props.get("SetLightColor");
      this.sun.color.setRGB(lc ? num(lc[0]) / 255 : 1, lc ? num(lc[1]) / 255 : 1, lc ? num(lc[2]) / 255 : 1);
      this.renderer.setViewport(0, 0, CW, CH);
      this.renderer.setScissorTest(false);
      this.renderer.render(this.scene, c);
    }
    this.scene.remove(root);
    root.remove(b.obj);
    if (bl) bl.geometry.dispose();
  }
}
