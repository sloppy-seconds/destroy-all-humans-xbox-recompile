// The HUD's 3D display objects (the `3D` class, 0xFB060, and the classes built on it,
// such as HUD::HealthAndConcentration3D): a model from the level's data drawn into the
// object's laid-out rectangle, on a transparent layer between the 3D view and the 2D
// HUD (hud.ts).
//
// SetGeometry names the model (0xFAD20 looks the CRC up across lod, skin, model and
// mesh). Only rigid `model` and `mesh` records are drawn here; a `skin` or `lod`
// stays an outline frame (hud.ts).
// What is the game's and what is this viewer's. The game draws through a camera of its
// own (0x1A0270; set up per draw by 0x1A02D0, from 0xFA940 event 9): view x' = x,
// y' = z, depth = -y (0x1A0090), perspective x * -16 and y * 21.33 over depth with the
// object's rectangle as the viewport (0x19FE80, [0x2288F4] = 8). The HUD models sit
// about their own origin (depth about 0), so something not yet found moves them in
// front of that camera; until it is found each model is fitted to its rectangle by
// its bounding box, seen along the game's y axis with z up, turned by
// SetProcessRotation about SetProcessRotationAxis and lit by SetLightAmbient, Dir and
// Color. Positions are therefore right to the rectangle, sizes approximate.
import * as THREE from "three";
import type { GuiDisplay, DisplayObject } from "../../headless/src/systems/display.ts";
import { SCREEN_W, SCREEN_H } from "../../headless/src/systems/display.ts";
import type { Group } from "../../assets/src/group.ts";
import type { Materials } from "../../assets/src/material.ts";
import { modelParts } from "../../assets/src/objects.ts";
import { T } from "../../assets/src/types.ts";
import { stringCrc } from "../../headless/src/crc.ts";
import { mesh, type TextureCache } from "./build.ts";

const MODEL_CLASSES = new Set(["3D", "HUD::HealthAndConcentration3D"]);
const num = (v: unknown, d = 0) => (typeof v === "number" ? v : typeof v === "string" && v.trim() !== "" && Number.isFinite(Number(v)) ? Number(v) : d);

export class Hud3D {
  readonly canvas: HTMLCanvasElement;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly g: Group;
  private readonly mats: Materials;
  private readonly tex: TextureCache;
  private readonly built = new Map<number, THREE.Object3D | null>();
  private readonly scene = new THREE.Scene();
  private readonly camera = new THREE.OrthographicCamera(-1, 1, 1, -1, -1000, 1000);
  private readonly ambient = new THREE.AmbientLight(0xffffff, 0.12);
  private readonly sun = new THREE.DirectionalLight(0xffffff, 1);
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

  place(style: CSSStyleDeclaration): void {
    Object.assign(this.canvas.style, { left: style.left, top: style.top, width: style.width, height: style.height });
    const w = Math.max(1, Math.round(parseFloat(style.width) * devicePixelRatio));
    const h = Math.max(1, Math.round(parseFloat(style.height) * devicePixelRatio));
    if (this.canvas.width !== w || this.canvas.height !== h) this.renderer.setSize(w, h, false);
  }

  dispose(): void { this.renderer.dispose(); this.canvas.remove(); }

  /** the model a SetGeometry name stands for, built once */
  private model(name: string): THREE.Object3D | null {
    const crc = stringCrc(name) >>> 0;
    if (this.built.has(crc)) return this.built.get(crc)!;
    let out: THREE.Object3D | null = null;
    const me = this.g.find(T.model, crc);
    if (me) {
      const grp = new THREE.Group();
      for (const part of modelParts(this.g, this.mats.ptr, me)) {
        const o = mesh(this.g, part.mesh, this.mats, this.tex);
        if (!o) continue;
        o.matrixAutoUpdate = false;
        o.matrix.set(...(part.pose as unknown as [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number]));
        grp.add(o);
      }
      out = grp.children.length ? grp : null;
    } else {
      const ms = this.g.find(T.mesh, crc);
      out = ms ? mesh(this.g, ms, this.mats, this.tex) : null;
    }
    this.built.set(crc, out);
    return out;
  }

  /** draw every visible 3D object of `d` */
  draw(d: GuiDisplay | undefined): void {
    const r = this.renderer;
    r.setScissorTest(false);
    r.clear();
    if (!d) return;
    const W = this.canvas.width, H = this.canvas.height;
    const sx = W / SCREEN_W, sy = H / SCREEN_H;
    for (const o of d.visible()) {
      if (!MODEL_CLASSES.has(o.type)) continue;
      const geo = o.props.get("SetGeometry")?.[0];
      if (typeof geo !== "string") continue;
      const m = this.model(geo);
      if (!m) continue;
      this.one(o, m, sx, sy, H);
    }
    r.setScissorTest(false);
  }

  private one(o: DisplayObject, m: THREE.Object3D, sx: number, sy: number, H: number): void {
    const [x, y] = o.at, [w, h] = o.extent;
    if (w <= 0 || h <= 0) return;
    const axis = o.props.get("SetProcessRotationAxis");
    const deg = num(o.props.get("SetProcessRotation")?.[0]);
    const turn = new THREE.Matrix4();
    if (axis && deg) {
      const ax = new THREE.Vector3(num(axis[0]), num(axis[1]), num(axis[2]));
      if (ax.lengthSq() > 0) turn.makeRotationAxis(ax.normalize(), (deg * Math.PI) / 180);
    }
    // game (x, y, z) -> view (x, z, y): looking along the game's +y with z up, as the
    // game's view matrix does (depth = -y after its x-mirroring projection)
    const toView = new THREE.Matrix4().set(-1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1);
    m.matrixAutoUpdate = false;
    m.matrix.copy(toView).multiply(turn);
    this.scene.add(m);
    m.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(m);
    if (box.isEmpty()) { this.scene.remove(m); return; }
    const c = this.camera;
    c.left = box.min.x; c.right = box.max.x; c.bottom = box.min.y; c.top = box.max.y;
    c.position.set(0, 0, box.max.z + 10); c.near = 0; c.far = box.max.z - box.min.z + 20;
    c.updateProjectionMatrix(); c.updateMatrixWorld();
    const amb = o.props.get("SetLightAmbient");
    this.ambient.intensity = amb ? num(amb[0]) / 255 : 0.12;
    const ld = o.props.get("SetLightDir");
    const dir = new THREE.Vector3(ld ? num(ld[0]) : 1, ld ? num(ld[1]) : 1, ld ? num(ld[2]) : 1).applyMatrix4(toView);
    this.sun.position.copy(dir);
    const lc = o.props.get("SetLightColor");
    this.sun.color.setRGB(lc ? num(lc[0]) / 255 : 1, lc ? num(lc[1]) / 255 : 1, lc ? num(lc[2]) / 255 : 1);
    const vx = Math.round(x * sx), vy = Math.round(H - (y + h) * sy), vw = Math.round(w * sx), vh = Math.round(h * sy);
    this.renderer.setViewport(vx, vy, vw, vh);
    this.renderer.setScissor(vx, vy, vw, vh);
    this.renderer.setScissorTest(true);
    this.renderer.render(this.scene, c);
    this.scene.remove(m);
  }
}
