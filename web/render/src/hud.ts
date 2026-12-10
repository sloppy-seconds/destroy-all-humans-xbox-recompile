// The HUD and menus: the headless engine's display tree (web/headless/src/systems/
// display.ts) drawn as a 2D overlay at the game's 640x480, from the level's own
// materials and fonts on the player's disc (docs/lua-api.md, "GUI display objects";
// docs/formats/assets.md, "Fonts").
//
// What is drawn, by class (the table's `type`):
//   Image            one quad (0x0F89A0): its source material cropped to the source
//                    rectangle (texels; w or h below 1 a fraction of the texture;
//                    0x100110), times a vertical gradient from the start colour (top)
//                    to the end colour (bottom), default 0.5, and the opacity; with
//                    no material, a solid quad of those colours
//   Text, TextWrap   SetText in its SetFont font ("#key": the string table's text,
//                    web/assets/src/strings.ts), coloured the same way; AlignText
//                    (0x101A00: 0 left, 1 centre (default), 2 right); vertical
//                    alignment by the same names SetPos uses (inferred); TextWrap
//                    wraps greedily at word breaks (the game's wrap rule not read)
//   Fullscreen       its SetSourceMaterial material over its box (0x104150), coloured
//                    and faded the same way (the title card)
//   Bar              its source, cropped to SetBarValue's fraction of the width
//   everything else  an outline of its box when "frames" is on (the classes that draw
//                    models are drawn underneath by hud3d.ts)

import type { Group } from "../../assets/src/group.ts";
import type { Entry } from "../../assets/src/dir.ts";
import { Materials } from "../../assets/src/material.ts";
import { readFont, type Font } from "../../assets/src/font.ts";
import type { StringTable } from "../../assets/src/strings.ts";
import { T } from "../../assets/src/types.ts";
import { stringCrc } from "../../assets/src/crc.ts";
import { pixelFormat, textureData, decodeLevel, levels } from "../../assets/src/texture.ts";
import type { DisplayObject, GuiDisplay } from "../../headless/src/systems/display.ts";
import { SCREEN_W, SCREEN_H } from "../../headless/src/systems/display.ts";


/** Where the game's 640 x 480 GUI lands on screen. A capture of the game (the farm,
 *  in play) has every HUD element inside 544 x 408 at (48, 36), the full layout
 *  scaled by 0.85 about the centre: the radar and the fear icons land within a couple
 *  of pixels of it this way. The code that does this is not found: the GUI's screen
 *  size (0xF8D40) is the full back buffer and its layout adds no margin. So it is
 *  applied here, as measured, to everything but Fullscreen (the title card). */
export const SAFE_AREA = { x: 48, y: 36, scale: 0.85 } as const;

/** What the radar shows, set by the page each frame: the player's position and the
 *  camera's look direction in the game's xy plane, and the radar lists' items that
 *  have a position (regions: their box centre). */
export interface RadarView {
  pos: readonly [number, number];
  forward: readonly [number, number];
  items: { pos: readonly [number, number]; kind: number; flag: boolean }[];
}

/** the icon at the radar's centre: see HudOverlay.radar */
const CENTRE_ICON: readonly [number, number] = [48, 80];

export class HudOverlay {
  readonly canvas: HTMLCanvasElement;
  private readonly ctx: CanvasRenderingContext2D;
  private readonly g: Group;
  private readonly mats: Materials;
  private readonly pages = new Map<number, HTMLCanvasElement | null>();   // material entry index
  private readonly fonts = new Map<number, Font | null>();                // font name CRC
  private readonly scratch = document.createElement("canvas");
  frames = false;
  radarView: RadarView | undefined;
  /** the string table (startup/<language>), for "#key" text */
  strings: StringTable | undefined;

  constructor(g: Group, mats?: Materials) {
    this.g = g;
    this.mats = mats ?? new Materials(g);
    this.canvas = document.createElement("canvas");
    this.canvas.width = SCREEN_W; this.canvas.height = SCREEN_H;
    Object.assign(this.canvas.style, { position: "fixed", pointerEvents: "none", imageRendering: "auto", zIndex: "1" });
    this.ctx = this.canvas.getContext("2d")!;
    document.body.appendChild(this.canvas);
  }

  /** cover `r` (the 3D view) with the game's 4:3 frame, centred */
  place(r: { left: number; top: number; width: number; height: number }): void {
    const sc = Math.min(r.width / SCREEN_W, r.height / SCREEN_H);
    const w = SCREEN_W * sc, h = SCREEN_H * sc;
    Object.assign(this.canvas.style, {
      left: `${r.left + (r.width - w) / 2}px`, top: `${r.top + (r.height - h) / 2}px`, width: `${w}px`, height: `${h}px`,
    });
  }

  dispose(): void { this.canvas.remove(); this.svg?.remove(); }

  private material(name: string): Entry | undefined { return this.g.find(T.material, stringCrc(name) >>> 0); }

  /** a material's stage-0 texture, top level, as a canvas */
  private page(m: Entry | undefined): HTMLCanvasElement | null {
    if (!m) return null;
    if (this.pages.has(m.index)) return this.pages.get(m.index)!;
    let c: HTMLCanvasElement | null = null;
    const slot = this.mats.stages(m)[0];
    const f = slot && pixelFormat(slot.format);
    const d = slot && textureData(this.g, slot);
    if (slot && f && d) {
      const l = levels(f, slot.width, slot.height, slot.levels)[0];
      const img = decodeLevel(f, d.bytes.subarray(l.offset, l.offset + l.size), l.width, l.height);
      c = document.createElement("canvas");
      c.width = img.width; c.height = img.height;
      c.getContext("2d")!.putImageData(new ImageData(new Uint8ClampedArray(img.rgba), img.width, img.height), 0, 0);
    }
    this.pages.set(m.index, c);
    return c;
  }

  private font(name: string): Font | null {
    const k = stringCrc(name) >>> 0;
    if (this.fonts.has(k)) return this.fonts.get(k)!;
    const e = this.g.find(T.font, k);
    const f = e ? readFont(this.g, e, this.mats) : null;
    this.fonts.set(k, f);
    return f;
  }

  /** draw `src` (sx, sy, sw, sh) to (dx, dy, dw, dh), multiplied by a vertical colour
   *  gradient (0..1, top -> bottom; 0x0F89A0) and alpha; no source: a solid quad */
  private quad(src: CanvasImageSource | null, sx: number, sy: number, sw: number, sh: number,
    dx: number, dy: number, dw: number, dh: number,
    top: readonly number[], bottom: readonly number[], alpha: number): void {
    if (dw <= 0 || dh <= 0 || alpha <= 0) return;
    const ctx = this.ctx;
    ctx.globalAlpha = Math.min(1, alpha);
    const css = (c: readonly number[]) =>
      `rgb(${Math.round(Math.min(1, c[0]) * 255)},${Math.round(Math.min(1, c[1]) * 255)},${Math.round(Math.min(1, c[2]) * 255)})`;
    const fill = (c: CanvasRenderingContext2D, y0: number, y1: number) => {
      if (top.every((v, i) => v === bottom[i])) return css(top);
      const g = c.createLinearGradient(0, y0, 0, y1);
      g.addColorStop(0, css(top)); g.addColorStop(1, css(bottom));
      return g;
    };
    if (!src) {
      ctx.fillStyle = fill(ctx, dy, dy + dh);
      ctx.fillRect(dx, dy, dw, dh);
      return;
    }
    if (sw <= 0 || sh <= 0) return;
    const t = this.scratch;
    const w = Math.max(1, Math.ceil(dw)), h = Math.max(1, Math.ceil(dh));
    if (t.width < w) t.width = w;
    if (t.height < h) t.height = h;
    const tc = t.getContext("2d")!;
    tc.clearRect(0, 0, w, h);
    tc.globalCompositeOperation = "source-over";
    tc.drawImage(src, sx, sy, sw, sh, 0, 0, w, h);
    tc.globalCompositeOperation = "multiply";
    tc.fillStyle = fill(tc, 0, h);
    tc.fillRect(0, 0, w, h);
    tc.globalCompositeOperation = "destination-in";
    tc.drawImage(src, sx, sy, sw, sh, 0, 0, w, h);
    tc.globalCompositeOperation = "source-over";
    ctx.drawImage(t, 0, 0, w, h, dx, dy, dw, dh);
  }

  private grade = "";
  private svg: SVGSVGElement | undefined;

  /** Effect::GreyScale (BuildGradiant(lo, hi, r0, g0, b0, a0, r1, g1, b1, a1), 0x104480):
   *  the view's brightness through a two-colour gradient (0x1A3400 builds a 256-entry
   *  table; drawn here as lo..hi linear between the colours, alphas not applied) */
  effects(d: GuiDisplay | undefined, view: HTMLElement): void {
    const fx = d?.visible().find((o) => o.type === "Effect::GreyScale");
    const g = fx?.props.get("BuildGradiant");
    const key = g ? g.join(",") : "";
    if (key === this.grade) return;
    this.grade = key;
    if (!g) { view.style.filter = ""; return; }
    const n = (i: number) => (typeof g[i] === "number" ? g[i] as number : 0);
    const lo = n(0) / 255, hi = Math.max(n(1) / 255, lo + 1e-3);
    const table = (c0: number, c1: number) => Array.from({ length: 33 }, (_, i) => {
      const t = Math.min(1, Math.max(0, (i / 32 - lo) / (hi - lo)));
      return ((c0 + (c1 - c0) * t) / 255).toFixed(4);
    }).join(" ");
    if (!this.svg) {
      this.svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
      Object.assign(this.svg.style, { position: "absolute", width: "0", height: "0" });
      document.body.appendChild(this.svg);
    }
    const L = "0.299 0.587 0.114 0 0";
    this.svg.innerHTML = `<filter id="dah-grade" color-interpolation-filters="sRGB">
      <feColorMatrix type="matrix" values="${L} ${L} ${L} 0 0 0 1 0"/>
      <feComponentTransfer>
        <feFuncR type="table" tableValues="${table(n(2), n(6))}"/>
        <feFuncG type="table" tableValues="${table(n(3), n(7))}"/>
        <feFuncB type="table" tableValues="${table(n(4), n(8))}"/>
      </feComponentTransfer></filter>`;
    view.style.filter = "url(#dah-grade)";
  }

  draw(d: GuiDisplay | undefined): void {
    const ctx = this.ctx;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.globalAlpha = 1;
    ctx.clearRect(0, 0, SCREEN_W, SCREEN_H);
    if (!d) return;
    const a = SAFE_AREA;
    for (const o of d.visible()) {
      if (!o.parent) continue;
      if (o.type === "Fullscreen") ctx.setTransform(1, 0, 0, 1, 0, 0);
      else ctx.setTransform(a.scale, 0, 0, a.scale, a.x, a.y);
      switch (o.type) {
        case "Image": case "Fullscreen": this.image(o, 1); break;
        case "Bar": this.image(o, Math.max(0, Math.min(1, o.barValue))); break;
        case "Text": case "TextWrap": this.text(o, o.type === "TextWrap"); break;
        case "HUD::Radar": this.radar(o); break;
        default:
          if (this.frames && o.extent[0] > 0 && o.extent[1] > 0) {
            ctx.globalAlpha = 0.6;
            ctx.strokeStyle = "#7fd0ff";
            ctx.lineWidth = 1;
            ctx.strokeRect(o.at[0] + 0.5, o.at[1] + 0.5, o.extent[0] - 1, o.extent[1] - 1);
          }
      }
    }
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.globalAlpha = 1;
  }

  private image(o: DisplayObject, frac: number): void {
    const [x, y] = o.at, [w, h] = o.extent;
    if (!o.material) {
      this.quad(null, 0, 0, 0, 0, x, y, w * frac, h, o.colourStart, o.colourEnd, o.opacity);
      return;
    }
    const pg = this.page(this.material(o.material));
    if (!pg) return;
    const src = o.source ?? [0, 0, undefined, undefined];
    let sw = src[2] ?? pg.width, sh = src[3] ?? pg.height;
    if (sw < 1) sw *= pg.width;
    if (sh < 1) sh *= pg.height;
    this.quad(pg, src[0], src[1], sw * frac, sh, x, y, w * frac, h, o.colourStart, o.colourEnd, o.opacity);
  }

  /** HUD::Radar (0x607E0; draw 0x61110, items 0x60CA0 and 0x60890). The radius is
   *  half the box's width times SetRadiusModifier, and SetRange world units span it.
   *  An item is placed by its offset from the player turned so that the camera's
   *  look direction points up; one past the radius is pinned to the rim and its icon
   *  scaled by SetOffScreenScale. Its icon is AddIcon's entry for its kind: a texel
   *  rectangle of SetSourceMaterial, centred on the point, tinted by the entry's
   *  colour (128 taken as the texture's own colour). Not drawn yet: the pulse of
   *  flagged items, the fade near SetItemRange's distance, and the items the game
   *  takes from its own object list (0x25AB54), which the engine does not model.
   *  The player's marker is one of those, and its kind is not read: the centre shows
   *  the icon at texels (48, 80), which a capture of the game shows there. */
  private radar(o: DisplayObject): void {
    const v = this.radarView;
    const mat = o.props.get("SetSourceMaterial")?.[0];
    const pg = typeof mat === "string" ? this.page(this.material(mat)) : null;
    if (!v || !pg) return;
    const n = (k: string, i: number, d: number) => { const a = o.props.get(k)?.[i]; return typeof a === "number" ? a : d; };
    const r = o.extent[0] * 0.5 * n("SetRadiusModifier", 0, 1);
    const scale = r / n("SetRange", 0, 100);
    const off = [n("SetOffScreenScale", 0, 0.5), n("SetOffScreenScale", 1, 0.5)];
    const cx = o.at[0] + o.extent[0] / 2, cy = o.at[1] + o.extent[1] / 2;
    const [fx, fy] = v.forward;
    const icon = (e: readonly unknown[] | undefined, px: number, py: number, sx: number, sy: number) => {
      if (!e) return;
      const q = (i: number, d: number) => (typeof e[i] === "number" ? e[i] as number : d);
      const w = q(3, 16), h = q(4, 16);
      const tint = [q(5, 128), q(6, 128), q(7, 128)].map((c) => Math.min(1, c / 128));
      const dw = w * sx, dh = h * sy;
      this.quad(pg, q(1, 0), q(2, 0), w, h, px - dw / 2, py - dh / 2, dw, dh, tint, tint, 1);
    };
    for (const it of v.items) {
      const e = o.icons?.get(it.kind);
      if (!e) continue;
      const dx = it.pos[0] - v.pos[0], dy = it.pos[1] - v.pos[1];
      let x = (dx * fy - dy * fx) * scale, y = -(dx * fx + dy * fy) * scale;
      let sx = 1, sy = 1;
      const d = Math.hypot(x, y);
      if (d > r) { x *= r / d; y *= r / d; sx = off[0]; sy = off[1]; }
      icon(e, cx + x, cy + y, sx, sy);
    }
    const centre = [...(o.icons?.values() ?? [])].find((e) => e[1] === CENTRE_ICON[0] && e[2] === CENTRE_ICON[1]);
    icon(centre, cx, cy, 1, 1);
  }

  private width(f: Font, line: string): number {
    let w = 0;
    for (const ch of line) w += f.glyphs.get(ch.codePointAt(0)!)?.advance ?? 0;
    return w;
  }

  /** greedy word wrap to `max` (TextWrap) */
  private wrap(f: Font, text: string, max: number): string[] {
    const out: string[] = [];
    for (const para of text.split(/\r?\n/)) {
      let line = "";
      for (const word of para.split(" ")) {
        const next = line ? line + " " + word : word;
        if (line && this.width(f, next) > max) { out.push(line); line = word; } else line = next;
      }
      out.push(line);
    }
    return out;
  }

  private text(o: DisplayObject, wrap: boolean): void {
    const raw = o.text;
    const str = raw?.startsWith("#") ? this.strings?.get(raw) ?? raw : raw;
    if (!str || !o.font) return;
    const f = this.font(o.font);
    if (!f) return;
    const lines = wrap && o.extent[0] > 0 ? this.wrap(f, str, o.extent[0]) : str.split(/\r?\n/);
    const total = lines.length * f.lineHeight;
    let y = o.at[1] + (o.valign === 1 ? (o.extent[1] - total) / 2 : o.valign === 2 ? o.extent[1] - total : 0);
    for (const line of lines) {
      const width = this.width(f, line);
      let x = o.at[0] + (o.align === 1 ? (o.extent[0] - width) / 2 : o.align === 2 ? o.extent[0] - width : 0);
      for (const ch of line) {
        const gl = f.glyphs.get(ch.codePointAt(0)!);
        if (!gl) continue;
        const pg = this.page(f.pages[gl.page]);
        const gw = gl.x1 - gl.x0, gh = gl.y1 - gl.y0;
        if (pg) this.quad(pg, gl.x0, gl.y0, gw, gh, x, y + gl.top, gw, gh, o.colourStart, o.colourEnd, o.opacity);
        x += gl.advance;
      }
      y += f.lineHeight;
    }
  }
}
