// The HUD and menus: the headless engine's display tree (web/headless/src/systems/
// display.ts) drawn as a 2D overlay at the game's 640x480, from the level's own
// materials and fonts on the player's disc (docs/lua-api.md, "GUI display objects";
// docs/formats/assets.md, "Fonts").
//
// What is drawn, by class (the table's `type`):
//   Image            its SetSource material, cropped to the source rectangle
//                    (x, y, w, h in texels; w or h below 1 a fraction of the texture;
//                    0x100110), tinted by its colour (0..255, 0x0F87A0) and opacity
//   Text, TextWrap   SetText in its SetFont font ("#key": the string table's text,
//                    web/assets/src/strings.ts), aligned by AlignText (0x101A00:
//                    0 left, 1 centre, 2 right); vertical alignment is not yet read
//                    (drawn from the top); TextWrap is not wrapped yet
//   Bar              its source, cropped to SetBarValue's fraction of the width
//   everything else  an outline of its box when "frames" is on: the classes that draw
//                    models (3D, the HUD's 3D read-outs) stay empty frames by design
// Defaults not read from the game: colour white, opacity 1.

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

const ALIGN: Record<number, number> = { 0xBA190163: 0, 0xC67BE434: 1, 0xE2DDD72B: 2 };

type Value = unknown;
const num = (v: Value, d: number) => (typeof v === "number" ? v : d);
const s = (v: Value) => (typeof v === "string" ? v : undefined);

export class HudOverlay {
  readonly canvas: HTMLCanvasElement;
  private readonly ctx: CanvasRenderingContext2D;
  private readonly g: Group;
  private readonly mats: Materials;
  private readonly pages = new Map<number, HTMLCanvasElement | null>();   // material entry index
  private readonly fonts = new Map<number, Font | null>();                // font name CRC
  private readonly scratch = document.createElement("canvas");
  frames = false;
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

  dispose(): void { this.canvas.remove(); }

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

  /** draw `src` (sx, sy, sw, sh) to (dx, dy, dw, dh), multiplied by rgb and alpha */
  private blit(src: CanvasImageSource, sx: number, sy: number, sw: number, sh: number,
    dx: number, dy: number, dw: number, dh: number, rgb: [number, number, number], alpha: number): void {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || alpha <= 0) return;
    const ctx = this.ctx;
    ctx.globalAlpha = Math.min(1, alpha);
    if (rgb[0] >= 255 && rgb[1] >= 255 && rgb[2] >= 255) {
      ctx.drawImage(src, sx, sy, sw, sh, dx, dy, dw, dh);
      return;
    }
    const t = this.scratch;
    const w = Math.max(1, Math.ceil(sw)), h = Math.max(1, Math.ceil(sh));
    if (t.width < w) t.width = w;
    if (t.height < h) t.height = h;
    const tc = t.getContext("2d")!;
    tc.clearRect(0, 0, w, h);
    tc.globalCompositeOperation = "source-over";
    tc.drawImage(src, sx, sy, sw, sh, 0, 0, w, h);
    tc.globalCompositeOperation = "multiply";
    tc.fillStyle = `rgb(${rgb[0]},${rgb[1]},${rgb[2]})`;
    tc.fillRect(0, 0, w, h);
    tc.globalCompositeOperation = "destination-in";
    tc.drawImage(src, sx, sy, sw, sh, 0, 0, w, h);
    tc.globalCompositeOperation = "source-over";
    ctx.drawImage(t, 0, 0, w, h, dx, dy, dw, dh);
  }

  private colour(o: DisplayObject): [number, number, number] {
    const c = o.props.get("SetColor") ?? o.props.get("SetColorStart");
    return c ? [num(c[0], 255), num(c[1], 255), num(c[2], 255)] : [255, 255, 255];
  }

  private opacity(o: DisplayObject): number {
    const v = o.props.get("SetOpacity");
    return v ? num(v[0], 1) : 1;
  }

  draw(d: GuiDisplay | undefined): void {
    const ctx = this.ctx;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.globalAlpha = 1;
    ctx.clearRect(0, 0, SCREEN_W, SCREEN_H);
    if (!d) return;
    for (const o of d.visible()) {
      if (!o.parent) continue;
      switch (o.type) {
        case "Image": this.image(o, 1); break;
        case "Bar": {
          const v = o.props.get("SetBarValue");
          this.image(o, v ? Math.max(0, Math.min(1, num(v[0], 1))) : 1);
          break;
        }
        case "Text": case "TextWrap": this.text(o); break;
        default:
          if (this.frames && o.extent[0] > 0 && o.extent[1] > 0) {
            ctx.globalAlpha = 0.6;
            ctx.strokeStyle = "#7fd0ff";
            ctx.lineWidth = 1;
            ctx.strokeRect(o.at[0] + 0.5, o.at[1] + 0.5, o.extent[0] - 1, o.extent[1] - 1);
          }
      }
    }
    ctx.globalAlpha = 1;
  }

  private image(o: DisplayObject, frac: number): void {
    const a = o.props.get("SetSource");
    const name = a && s(a[0]);
    if (!name) return;
    const pg = this.page(this.material(name));
    if (!pg) return;
    const sx = num(a![1], 0), sy = num(a![2], 0);
    let sw = num(a![3], pg.width), sh = num(a![4], pg.height);
    if (sw < 1) sw *= pg.width;
    if (sh < 1) sh *= pg.height;
    const [x, y] = o.at, [w, h] = o.extent;
    this.blit(pg, sx, sy, sw * frac, sh, x, y, w * frac, h, this.colour(o), this.opacity(o));
  }

  private text(o: DisplayObject): void {
    const t = o.props.get("SetText"), fa = o.props.get("SetFont");
    const raw = t && (typeof t[0] === "number" ? String(t[0]) : s(t[0]));
    const str = raw?.startsWith("#") ? this.strings?.get(raw) ?? raw : raw;
    const fname = fa && s(fa[0]);
    if (!str || !fname) return;
    const f = this.font(fname);
    if (!f) return;
    const al = o.props.get("AlignText");
    const align = al ? ALIGN[stringCrc(s(al[0]) ?? "") >>> 0] ?? 0 : 0;
    const rgb = this.colour(o), alpha = this.opacity(o);
    const lines = str.split(/\r?\n/);
    let y = o.at[1];
    for (const line of lines) {
      const cps = [...line].map((ch) => ch.codePointAt(0)!);
      const width = cps.reduce((w, c) => w + (f.glyphs.get(c)?.advance ?? 0), 0);
      let x = o.at[0] + (align === 1 ? (o.extent[0] - width) / 2 : align === 2 ? o.extent[0] - width : 0);
      for (const c of cps) {
        const gl = f.glyphs.get(c);
        if (!gl) continue;
        const pg = this.page(f.pages[gl.page]);
        if (pg) this.blit(pg, gl.x0, gl.y0, gl.x1 - gl.x0, gl.y1 - gl.y0, x, y + gl.top, gl.x1 - gl.x0, gl.y1 - gl.y0, rgb, alpha);
        x += gl.advance;
      }
      y += f.lineHeight;
    }
  }
}
