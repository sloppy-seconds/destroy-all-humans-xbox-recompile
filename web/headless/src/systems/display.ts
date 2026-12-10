// The GUI's display objects (`gui.display`): a tree built from the table `gui.Load`
// is given second. It holds what the HUD and menus show; the viewer draws it.
// docs/lua-api.md, "GUI display objects".
//
// Building (0x0FEE40 -> 0x0F9090): like the input tree, but a child must have a `type`
// (a class from the factories at 0x2583D0). Flags at +0x5C start 0xE1; a child of the
// root starts without 0x80 ("activate with the parent"). Then event 0 runs every
// object's Init(gui.display, self), parent first, and (0x0FEE80, after the input tree)
// event 1 activates the root.
//
// Events (0x0F93F0):
//   0 Init, then 0 to the children     1 activate, if the parent is active (or none):
//   active, layout (6), ACTIVATED 11   2 deactivate: DEACTIVATED 12, then 2 to children
//   3 / 4 set / clear flag 0x80        5 activate if flag 0x80 (sent to the children of
//   6 layout, then 13                    an object that becomes active)
//   7 layout this and active children  8 per frame: scale / translation animations, the
//                                        timer (TIMER 14)
// The handler runs as Handler(gui.display, self, type) on 11, 12, 14, and on 8 when
// flag 0x100 is set.
//
// Layout (event 6), in screen units: size = SetSize's (w, h), plus the parent's size
// where flagged (0x20 width, 0x40 height), negatives clamped to 0, times the scale
// (+0x80, +0x84). Position = parent position + SetPos's (x, y), then aligned in the
// parent: flag 8 centre / 2 right horizontally, 0x10 middle / 4 bottom vertically;
// then the translation (+0x88, +0x8C) is added. (The widescreen adjustment when the
// display mode is 2 is not modelled.)
//
// Base natives (0x0F99F0): Activate, Deactivate, Toggle (0x5A377534), SortFront,
// SortBack, SetSize, SetPos, SetScale / SetTranslation with no animation (reset to
// 1), SetFlag, SetTimerEvent, 0xCB1AE0F4 (clear the timer), and getters GetChild
// (0x7CE95EF3), GetSize (0x4DF21BEC), GetPos (0xCBF46A4B), the laid-out position
// (0x055450EC) and size (0x8352214B), GetActive. The classes' own natives (text,
// image source, colours, bars, ...) are kept as properties, the last arguments given
// by name, for the viewer: SUBCLASS_NATIVES.

import { stringCrc } from "../crc.ts";
import type { Table, Value } from "../vm.ts";
import { isFunc, isTable, lbool } from "../vm.ts";
import { num, str, type Host, type Impl, type System } from "../system.ts";

export const SCREEN_W = 640, SCREEN_H = 480;

/** natives of the display classes besides the base's, as seen in the game's trace */
export const SUBCLASS_NATIVES: ReadonlySet<string> = new Set([
  "SetOpacity", "SetColor", "SetColorStart", "SetColorEnd", "SetColorAnim", "SetFont", "SetText",
  "AlignText", "VerticalAlignText", "SetSource", "SetSourceMaterial", "SetBarValue", "SetGeometry",
  "SetLightDir", "SetLightColor", "SetLightAmbient", "SetProcessRotationAxis", "SetProcessRotation",
  "SetProcessAnim", "SetStats", "SetTypeWriter", "SetTypePageFeed", "SetTypeFadeIn", "SetTypeCR",
  "SetTypeSound", "SetTitle", "SetType", "AddIcon", "Deselect", "SetStorageSize", "SetMode",
  "SetIntensity", "BuildGradiant", "SetSubtractive", "SetStrengthMaximum", "SetSmoothness",
  "SetRotation", "SetRange", "SetRadiusModifier", "SetRadius", "SetOffset", "SetOffScreenScale",
  "SetMaterialBlips", "SetItemRange", "IsLoaded",
]);

export interface DisplayObject {
  name: string; crc: number; type: string; table: Table; handler: Value;
  parent?: DisplayObject; children: DisplayObject[];
  active: boolean; flags: number; timer: number;
  size: [number, number]; pos: [number, number];
  scale: [number, number]; translation: [number, number];
  /** laid out: screen position (+0x78) and size (+0x68) */
  at: [number, number]; extent: [number, number];
  /** the class natives' last arguments, by name */
  props: Map<string, Value[]>;
}

const F_ACTIVATE_WITH_PARENT = 0x80, F_PROCESS = 0x100;

export class GuiDisplay implements System {
  readonly name = "gui.display";
  root: DisplayObject | undefined;
  private readonly running: DisplayObject[] = [];
  private readonly queue: { o: DisplayObject; type: number }[] = [];
  private draining = false;
  private readonly host: Host;
  private readonly ms: () => number;
  constructor(host: Host, ms: () => number) { this.host = host; this.ms = ms; }

  bindings(): Record<string, Impl> {
    return {
      "gui.display.Call": (a) => {
        const top = this.running[this.running.length - 1];
        return top ? this.run(top, str(a[0]) ?? "", a.slice(1)) : this.callRemote(a);
      },
      "gui.display.CallRemote": (a) => this.callRemote(a),
      // 0x0FE7C0: the display settings ([0x250E60] +0x228, +0x22C), the back buffer
      "gui.display.GetScreenSize": () => [SCREEN_W, SCREEN_H],
    };
  }

  private gd(): Value {
    const g = this.host.vm.getGlobal("gui");
    return isTable(g) ? this.host.vm.get(g, "display") : undefined;
  }

  /** gui.Load's second table (called from the input side, which owns gui.Load) */
  load(t: Table): void {
    this.queue.length = 0;
    this.root = this.build("", t, undefined, "");
    this.post(this.root, 0);
    this.drain();
  }

  /** 0x0FEE80, after the input tree is built */
  activateRoot(): void { if (this.root) { this.post(this.root, 1); this.drain(); } }

  private build(name: string, t: Table, parent: DisplayObject | undefined, type: string): DisplayObject {
    const vm = this.host.vm;
    const o: DisplayObject = {
      name, crc: stringCrc(name), type, table: t, handler: vm.get(t, "Handler"), parent,
      children: [], active: false, flags: 0xE1, timer: 0,
      size: [0, 0], pos: [0, 0], scale: [1, 1], translation: [0, 0], at: [0, 0], extent: [0, 0],
      props: new Map(),
    };
    if (parent && !parent.parent) o.flags &= ~F_ACTIVATE_WITH_PARENT;
    if (!parent) { o.size = [SCREEN_W, SCREEN_H]; }
    for (let e = vm.next(t, undefined); e; e = vm.next(t, e[0])) {
      const [k, v] = e;
      if (typeof k !== "string" || !isTable(v)) continue;
      const ty = vm.get(v, "type");
      if (typeof ty === "string") o.children.push(this.build(k, v, o, ty));
    }
    return o;
  }

  find(path: string): DisplayObject | undefined {
    let o = this.running[this.running.length - 1] ?? this.root;
    if (!o) return undefined;
    let p = path;
    if (p.startsWith("|")) { while (o.parent) o = o.parent; p = p.slice(1); }
    while (p.startsWith("<")) { const up: DisplayObject | undefined = o.parent; if (!up) return undefined; o = up; p = p.slice(1); }
    for (const part of p.split(".").filter((s) => s.length)) {
      const c: DisplayObject | undefined = o.children.find((x) => x.crc === stringCrc(part));
      if (!c) return undefined;
      o = c;
    }
    return o;
  }

  private callRemote(a: Value[]): Value[] {
    const o = this.find(str(a[0]) ?? "");
    return o ? this.run(o, str(a[1]) ?? "", a.slice(2)) : [];
  }

  /** 0x0F8E50: the class's natives first, else self.table[func](gui.display, self, ...) */
  run(o: DisplayObject, func: string, args: Value[]): Value[] {
    const r = this.native(o, func, args);
    if (r !== undefined) { this.drain(); return r; }
    const f = this.host.vm.get(o.table, func);
    if (!isFunc(f)) return [];
    this.running.push(o);
    try { return this.host.callLua(f, [this.gd(), o.table, ...args], -1, func) ?? []; }
    finally { this.running.pop(); this.drain(); }
  }

  private native(o: DisplayObject, func: string, a: Value[]): Value[] | undefined {
    const n = (i: number) => num(a[i]) ?? 0;
    const names = (from: number) => a.slice(from).map((v) => stringCrc(str(v) ?? "") >>> 0);
    switch (stringCrc(func) >>> 0) {
      case 0x01E5156C: this.setActive(o, true); return [];                  // Activate
      case 0x7619BFA6: this.setActive(o, false); return [];                 // Deactivate
      case 0x5A377534: this.setActive(o, !o.active); return [];             // Toggle
      case 0x6F81F1: return [lbool(o.active)];                              // GetActive
      case 0x7CE95EF3: {                                                    // GetChild
        const c = o.children.find((x) => x.crc === stringCrc(str(a[0]) ?? ""));
        return c ? [c.table] : [];
      }
      case 0x4DF21BEC: return [...o.size];
      case 0xCBF46A4B: return [...o.pos];
      case 0x055450EC: return [...o.at];
      case 0x8352214B: return [...o.extent];
      case 0xA7539BFF: case 0x30182BF7: {                                   // SortFront / SortBack
        const p = o.parent;
        if (p) {
          p.children.splice(p.children.indexOf(o), 1);
          if ((stringCrc(func) >>> 0) === 0xA7539BFF) p.children.push(o); else p.children.unshift(o);
        }
        return [];
      }
      case 0x72CEDE23: {                                                    // SetSize
        o.flags &= ~0x60;
        o.size = [n(0), n(1)];
        for (const h of names(2)) o.flags |= h === 0x590AAD63 ? 0x40 : h === 0x5DCBB0D4 ? 0x20 : 0;
        if (o.active) this.post(o, 7);
        return [];
      }
      case 0x5B177088: {                                                    // SetPos
        o.pos = [n(0), n(1)];
        for (const h of names(2)) {
          if (h === 0xE2DDD72B) o.flags = (o.flags & ~8) | 2;
          else if (h === 0xFA2D489B) o.flags = (o.flags & ~2) | 8;
          else if (h === 0xBA190163) o.flags &= ~0x0A;
          else if (h === 0x5270B6BD) o.flags = (o.flags & ~0x10) | 4;
          else if (h === 0xFEEC552C) o.flags = (o.flags & ~4) | 0x10;
          else if (h === 0x239B3316) o.flags &= ~0x14;
        }
        if (o.active) this.post(o, 7);
        return [];
      }
      case 0xF562B583:                                                      // SetScale
        o.props.set("SetScale", a);
        if (a.length && typeof a[0] === "string") return [];                // animated: not modelled
        o.scale = [1, 1]; if (o.active) this.post(o, 7); return [];
      case 0xA5331C65:                                                      // SetTranslation
        o.props.set("SetTranslation", a);
        if (a.length && typeof a[0] === "string") return [];
        o.translation = [0, 0]; if (o.active) this.post(o, 7); return [];
      case 0xC2888755: {                                                    // SetFlag
        const h = stringCrc(str(a[0]) ?? "") >>> 0;
        const bit = h === 0x304B6C7C ? 0x100 : h === 0x2CA50047 ? 1 : h === 0x2F07D8C0 ? 0x400
          : h === 0x611DF502 ? 0x200 : h === 0xDD366B0D ? 0x80 : 0;
        if (a[1] === undefined) o.flags &= ~bit; else o.flags |= bit;
        return [];
      }
      case 0xCE90E478: o.timer = this.ms() + Math.trunc(Math.fround(n(0) * 1000)); return [];
      case 0xCB1AE0F4: o.timer = 0; return [];
    }
    if (SUBCLASS_NATIVES.has(func)) {
      if (func === "IsLoaded") return [1];
      o.props.set(func, a);
      return [];
    }
    return undefined;
  }

  /** 0x0F9350 */
  private setActive(o: DisplayObject, on: boolean): void {
    if (on) { this.post(o, 3); this.post(o, 1); }
    else { this.post(o, 4); if (o.active) this.post(o, 2); }
  }

  private post(o: DisplayObject, type: number): void { this.queue.push({ o, type }); }

  /** 0x0F9020: apply queued events until none are left */
  private drain(): void {
    if (this.draining) return;
    this.draining = true;
    try {
      for (let i = 0; this.queue.length && i < 100000; i++) { const q = this.queue.shift()!; this.event(q.o, q.type); }
    } finally { this.draining = false; }
  }

  private handler(o: DisplayObject, type: number): void {
    if (!isFunc(o.handler)) return;
    this.running.push(o);
    try { this.host.callLua(o.handler, [this.gd(), o.table, type], 0, "Handler"); }
    finally { this.running.pop(); }
  }

  private layout(o: DisplayObject): void {
    const p = o.parent;
    const pe = p ? p.extent : [SCREEN_W, SCREEN_H];
    const pa = p ? p.at : [0, 0];
    let w = o.size[0], h = o.size[1];
    if (!p) { w = SCREEN_W; h = SCREEN_H; }
    if (o.flags & 0x20) w += pe[0];
    if (o.flags & 0x40) h += pe[1];
    w = Math.max(0, w) * o.scale[0]; h = Math.max(0, h) * o.scale[1];
    let x = pa[0] + o.pos[0], y = pa[1] + o.pos[1];
    if (o.flags & 8) x += (pe[0] - w) * 0.5; else if (o.flags & 2) x += pe[0] - w;
    if (o.flags & 0x10) y += (pe[1] - h) * 0.5; else if (o.flags & 4) y += pe[1] - h;
    o.extent = [Math.fround(w), Math.fround(h)];
    o.at = [Math.fround(x + o.translation[0]), Math.fround(y + o.translation[1])];
  }

  /** 0x0F93F0 */
  private event(o: DisplayObject, type: number): void {
    switch (type) {
      case 0:
        this.runInit(o);
        for (const c of o.children) this.post(c, 0);
        return;
      case 1:
        if (!o.active && (!o.parent || o.parent.active)) {
          o.active = true;
          this.layout(o);
          this.handler(o, 11);
          for (const c of o.children) this.post(c, 5);
        }
        return;
      case 2:
        if (o.active) {
          o.active = false;
          this.handler(o, 12);
          for (const c of o.children) this.post(c, 2);
        }
        return;
      case 3: o.flags |= F_ACTIVATE_WITH_PARENT; return;
      case 4: o.flags &= ~F_ACTIVATE_WITH_PARENT; return;
      case 5: if (o.flags & F_ACTIVATE_WITH_PARENT) this.event(o, 1); return;
      case 6: this.layout(o); return;
      case 7: {
        const walk = (x: DisplayObject) => { this.layout(x); x.children.filter((c) => c.active).forEach(walk); };
        walk(o);
        return;
      }
      case 8:
        if (o.timer !== 0 && o.timer < this.ms()) { o.timer = 0; this.handler(o, 14); }
        if (o.flags & F_PROCESS) this.handler(o, 8);
        return;
    }
  }

  private runInit(o: DisplayObject): void {
    const f = this.host.vm.get(o.table, "Init");
    if (!isFunc(f)) return;
    this.running.push(o);
    try { this.host.callLua(f, [this.gd(), o.table], 0, "Init"); } finally { this.running.pop(); }
  }

  /** per frame, after the input objects: event 8 to every active object */
  tick(): void {
    const r = this.root;
    if (!r) return;
    const walk = (o: DisplayObject) => {
      if (!o.active) return;
      this.post(o, 8);
      o.children.forEach(walk);
    };
    walk(r);
    this.drain();
  }

  /** the active objects, front-to-back order as drawn (children after their parent) */
  visible(): DisplayObject[] {
    const out: DisplayObject[] = [];
    const walk = (o: DisplayObject) => { if (!o.active) return; out.push(o); o.children.forEach(walk); };
    if (this.root) walk(this.root);
    return out;
  }

  reset(): void { this.root = undefined; this.running.length = 0; this.queue.length = 0; }
}
