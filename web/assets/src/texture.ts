// Textures (docs/formats/assets.md). A texture is two records:
//   * a 44-byte slot, in the run of slots that follows a material (or a mesh) in
//     the block: format, mip levels, width, height, two words not yet read, the
//     texturedata's name, then its size;
//   * the texturedata entry: the pixels, all mip levels, as the GPU reads them.
// The engine's format number indexes a table in the executable whose entries are
// NV2A colour formats (checked against what the game uploads: tools/verify-gpu.ts).

import { T } from "./types.ts";
import type { Entry } from "./dir.ts";
import type { Group } from "./group.ts";

/** engine format -> NV2A NV097_SET_TEXTURE_FORMAT_COLOR (xemu nv2a_regs.h) */
export const NV2A_FORMAT: readonly number[] = [
  0x06, 0x04, 0x02, 0x05, 0x12, 0x1d, 0x10, 0x11, 0x0c, 0x0f, 0x00, 0x1a, 0x13, 0x20, 0x28, 0x27,
];

export interface PixelFormat {
  readonly nv2a: number;
  readonly name: string;
  /** bits per pixel */
  readonly bpp: number;
  readonly swizzled: boolean;
  /** 4x4 block compression */
  readonly block: boolean;
}

const PF: Record<number, PixelFormat> = {};
function pf(nv2a: number, name: string, bpp: number, swizzled: boolean, block = false) {
  PF[nv2a] = { nv2a, name, bpp, swizzled, block };
}
pf(0x00, "Y8", 8, true);
pf(0x02, "A1R5G5B5", 16, true);
pf(0x04, "A4R4G4B4", 16, true);
pf(0x05, "R5G6B5", 16, true);
pf(0x06, "A8R8G8B8", 32, true);
pf(0x0c, "DXT1", 4, false, true);
pf(0x0f, "DXT5", 8, false, true);
pf(0x10, "LIN_A1R5G5B5", 16, false);
pf(0x11, "LIN_R5G6B5", 16, false);
pf(0x12, "LIN_A8R8G8B8", 32, false);
pf(0x13, "LIN_Y8", 8, false);
pf(0x1a, "A8Y8", 16, true);
pf(0x1d, "LIN_A4R4G4B4", 16, false);

export function pixelFormat(engineFormat: number): PixelFormat | undefined {
  const nv = NV2A_FORMAT[engineFormat];
  return nv === undefined ? undefined : PF[nv];
}

export interface TextureSlot {
  /** where the slot is: block and offset */
  readonly block: number;
  readonly offset: number;
  readonly format: number;
  readonly levels: number;
  readonly width: number;
  readonly height: number;
  /** words 4 and 5, not yet read */
  readonly word4: number;
  readonly word5: number;
  /** the texturedata entry's name */
  readonly data: number;
  readonly size: number;
}

export const SLOT_SIZE = 44;

/** Bytes a mip chain takes. */
export function chainSize(f: PixelFormat, w: number, h: number, levels: number): number {
  let s = 0;
  for (let i = 0; i < levels; i++) {
    let ww = Math.max(w >> i, 1), hh = Math.max(h >> i, 1);
    if (f.block) { ww = Math.max(ww, 4); hh = Math.max(hh, 4); }
    s += (ww * hh * f.bpp) / 8;
  }
  return s;
}

/** The slot at `o` in block `block` (bytes `b`), if one is there and names an entry of `data`. */
export function readSlot(g: Group, block: number, b: Uint8Array, o: number, data: Set<number>): TextureSlot | null {
  if (o + SLOT_SIZE > b.length) return null;
  const dv = new DataView(b.buffer, b.byteOffset + o, SLOT_SIZE);
  const w = (i: number) => dv.getUint32(4 * i, true);
  const format = w(0), levels = w(1), width = w(2), height = w(3);
  const f = pixelFormat(format);
  if (!f || levels < 1 || levels > 13 || !width || !height || width > 4096 || height > 4096) return null;
  // swizzled and DXT textures are powers of two; linear ones need not be
  if ((f.swizzled || f.block) && !(pow2(width) && pow2(height))) return null;
  if (!f.swizzled && !f.block && levels !== 1) return null;
  if (!data.has(w(6))) return null;
  void g;
  return { block, offset: o, format, levels, width, height, word4: w(4), word5: w(5), data: w(6), size: w(10) };
}

const pow2 = (v: number) => v > 0 && v <= 0x10000 && (v & (v - 1)) === 0;

/** Every texture slot in the group, keyed by the texturedata name. Slots sit in the
 *  space after a record and before the next one: straight after a material, or after
 *  other data that follows a mesh, so the whole space is searched, 4 bytes at a time,
 *  for a slot that parses and names a texturedata entry. */
export function textureSlots(g: Group): Map<number, TextureSlot> {
  const data = new Set(g.ofType(T.texturedata).map((e) => e.name));
  const out = new Map<number, TextureSlot>();
  const blocks = new Set(g.dir.entries.filter((e) => e.type !== T.texturedata).map((e) => e.block));
  for (const bi of blocks) {
    const es = g.sortedIn(bi);
    const b = g.block(bi);
    for (let i = 0; i < es.length; i++) {
      const end = i + 1 < es.length ? es[i + 1].offset : b.length;
      for (let o = es[i].offset + es[i].size; o + SLOT_SIZE <= end; ) {
        const s = readSlot(g, bi, b, o, data);
        if (!s) { o += 4; continue; }
        out.set(s.data, s);
        o += SLOT_SIZE;
      }
    }
  }
  return out;
}

/** The pixels of a slot's texture, all levels, as stored. */
export function textureData(g: Group, s: TextureSlot): { entry: Entry; bytes: Uint8Array } | undefined {
  const e = g.find(T.texturedata, s.data);
  return e ? { entry: e, bytes: g.bytes(e) } : undefined;
}

export interface Image {
  readonly width: number;
  readonly height: number;
  /** RGBA, 8 bits per channel, row-major, top row first */
  readonly rgba: Uint8Array;
}

/** Decode one mip level to RGBA8. */
export function decodeLevel(f: PixelFormat, src: Uint8Array, width: number, height: number): Image {
  const rgba = new Uint8Array(width * height * 4);
  if (f.block) {
    decodeDxt(f.nv2a === 0x0c, src, width, height, rgba);
    return { width, height, rgba };
  }
  const bytes = f.bpp / 8;
  const index = f.swizzled ? swizzleIndex(width, height) : null;
  const dv = new DataView(src.buffer, src.byteOffset, src.byteLength);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const t = y * width + x;
      const s = (index ? index(x, y) : t) * bytes;
      const d = t * 4;
      switch (f.nv2a) {
        case 0x06: case 0x12: {
          rgba[d] = src[s + 2]; rgba[d + 1] = src[s + 1]; rgba[d + 2] = src[s]; rgba[d + 3] = src[s + 3];
          break;
        }
        case 0x04: case 0x1d: {
          const v = dv.getUint16(s, true);
          rgba[d] = ((v >> 8) & 15) * 17; rgba[d + 1] = ((v >> 4) & 15) * 17;
          rgba[d + 2] = (v & 15) * 17; rgba[d + 3] = (v >> 12) * 17;
          break;
        }
        case 0x02: case 0x10: {
          const v = dv.getUint16(s, true);
          rgba[d] = x5((v >> 10) & 31); rgba[d + 1] = x5((v >> 5) & 31); rgba[d + 2] = x5(v & 31);
          rgba[d + 3] = v & 0x8000 ? 255 : 0;
          break;
        }
        case 0x05: case 0x11: {
          const v = dv.getUint16(s, true);
          rgba[d] = x5(v >> 11); rgba[d + 1] = x6((v >> 5) & 63); rgba[d + 2] = x5(v & 31); rgba[d + 3] = 255;
          break;
        }
        case 0x00: case 0x13: {
          rgba[d] = rgba[d + 1] = rgba[d + 2] = src[s]; rgba[d + 3] = 255;
          break;
        }
        case 0x1a: {
          rgba[d] = rgba[d + 1] = rgba[d + 2] = src[s]; rgba[d + 3] = src[s + 1];
          break;
        }
        default:
          throw new Error(`format ${f.name} not decoded`);
      }
    }
  }
  return { width, height, rgba };
}

const x5 = (v: number) => (v << 3) | (v >> 2);
const x6 = (v: number) => (v << 2) | (v >> 4);

/** NV2A swizzle (xemu pgraph/swizzle.c): the bits of x and y interleaved, x first,
 *  for as long as both dimensions have bits left. */
export function swizzleIndex(width: number, height: number): (x: number, y: number) => number {
  let mx = 0, my = 0, bit = 1, mbit = 1;
  for (;;) {
    let done = true;
    if (bit < width) { mx |= mbit; mbit <<= 1; done = false; }
    if (bit < height) { my |= mbit; mbit <<= 1; done = false; }
    bit <<= 1;
    if (done) break;
  }
  const spread = (v: number, mask: number) => {
    let r = 0;
    for (let m = 1, b = 1; m <= mask; m <<= 1) {
      if (mask & m) { if (v & b) r |= m; b <<= 1; }
    }
    return r;
  };
  const xs = Array.from({ length: width }, (_, x) => spread(x, mx));
  const ys = Array.from({ length: height }, (_, y) => spread(y, my));
  return (x, y) => xs[x] | ys[y];
}

function decodeDxt(dxt1: boolean, src: Uint8Array, width: number, height: number, out: Uint8Array): void {
  const bw = Math.max(1, Math.ceil(width / 4)), bh = Math.max(1, Math.ceil(height / 4));
  const bsize = dxt1 ? 8 : 16;
  const c = new Uint8Array(16);
  const a = new Uint8Array(8);
  for (let by = 0; by < bh; by++) {
    for (let bx = 0; bx < bw; bx++) {
      const o = (by * bw + bx) * bsize;
      const co = dxt1 ? o : o + 8;
      const c0 = src[co] | (src[co + 1] << 8), c1 = src[co + 2] | (src[co + 3] << 8);
      rgb565(c0, c, 0); rgb565(c1, c, 4);
      c[3] = c[7] = c[11] = c[15] = 255;
      if (!dxt1 || c0 > c1) {
        for (let k = 0; k < 3; k++) {
          c[8 + k] = ((2 * c[k] + c[4 + k] + 1) / 3) | 0;
          c[12 + k] = ((c[k] + 2 * c[4 + k] + 1) / 3) | 0;
        }
      } else {
        for (let k = 0; k < 3; k++) { c[8 + k] = (c[k] + c[4 + k]) >> 1; c[12 + k] = 0; }
        c[15] = 0;
      }
      if (!dxt1) {
        a[0] = src[o]; a[1] = src[o + 1];
        if (a[0] > a[1]) for (let k = 1; k < 7; k++) a[k + 1] = (((7 - k) * a[0] + k * a[1] + 3) / 7) | 0;
        else { for (let k = 1; k < 5; k++) a[k + 1] = (((5 - k) * a[0] + k * a[1] + 2) / 5) | 0; a[6] = 0; a[7] = 255; }
      }
      const bits = (src[co + 4] | (src[co + 5] << 8) | (src[co + 6] << 16) | (src[co + 7] << 24)) >>> 0;
      // 48 bits of 3-bit alpha indices
      let alo = 0, ahi = 0;
      if (!dxt1) {
        alo = (src[o + 2] | (src[o + 3] << 8) | (src[o + 4] << 16)) >>> 0;
        ahi = (src[o + 5] | (src[o + 6] << 8) | (src[o + 7] << 16)) >>> 0;
      }
      for (let py = 0; py < 4; py++) {
        for (let px = 0; px < 4; px++) {
          const x = bx * 4 + px, y = by * 4 + py;
          if (x >= width || y >= height) continue;
          const i = py * 4 + px;
          const ci = (bits >>> (2 * i)) & 3;
          const d = (y * width + x) * 4;
          out[d] = c[ci * 4]; out[d + 1] = c[ci * 4 + 1]; out[d + 2] = c[ci * 4 + 2];
          if (dxt1) out[d + 3] = c[ci * 4 + 3];
          else {
            const ai = i < 8 ? (alo >>> (3 * i)) & 7 : (ahi >>> (3 * (i - 8))) & 7;
            out[d + 3] = a[ai];
          }
        }
      }
    }
  }
}

function rgb565(v: number, c: Uint8Array, o: number): void {
  c[o] = x5(v >> 11); c[o + 1] = x6((v >> 5) & 63); c[o + 2] = x5(v & 31);
}

/** Byte offset and size of each mip level in a chain. */
export function levels(f: PixelFormat, w: number, h: number, n: number): { offset: number; size: number; width: number; height: number }[] {
  const out = [];
  let o = 0;
  for (let i = 0; i < n; i++) {
    const width = Math.max(w >> i, 1), height = Math.max(h >> i, 1);
    const size = chainSize(f, width, height, 1);
    out.push({ offset: o, size, width, height });
    o += size;
  }
  return out;
}
