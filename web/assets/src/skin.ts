// Skinned geometry (docs/formats/assets.md, "Skins"). A `skin` record names, at
// +0xC8, a record of kind 0x72C7D314 at the start of its own block; +0xCC is its
// section count. Each section is a 32-byte header there, its pointers relocated:
//
//   +0x00 vertices   +0x04 indices (u16, one triangle strip)   +0x08 a second stream
//   (some sections; not read)   +0x10 vertex count   +0x14 index count
//   +0x18 stride (u16, 40)   +0x1A batch count (u16)   +0x1C the batches
//
// Vertex, 40 bytes: position 3 f32, normal 3 f32, 4 weight bytes (/255), 4 bone
// bytes (matrix-register offsets into the batch's palette, not yet read), uv 2 f32.
// Batch, 142 bytes: a bone count, up to 32 (node, palette slot) u16 pairs, then six
// u16: vertex start, vertex count, index start, index count, primitives, material
// (an index into the skin's material list, the hierarchy's +0x30 list).
//
// Positions are the rest pose in the object's space; this reader does not pose them.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Pointers, Target } from "./reloc.ts";

export const SKIN_GEOMETRY = 0x72c7d314;

export interface SkinBatch {
  readonly bones: [node: number, slot: number][];
  readonly vertexStart: number;
  readonly vertexCount: number;
  readonly indexStart: number;
  readonly indexCount: number;
  readonly material: number;
}

export interface SkinSection {
  readonly position: Float32Array;
  readonly normal: Float32Array;
  readonly uv: Float32Array;
  readonly weights: Uint8Array;
  readonly bones: Uint8Array;
  readonly indices: Uint16Array;
  readonly batches: SkinBatch[];
}

const view = (g: Group, block: number) => { const b = g.block(block); return new DataView(b.buffer, b.byteOffset, b.byteLength); };

/** The skin's geometry, or null where it names none in this group (some skins carry
 *  0xFFFFFFFF there and a name of another kind at +0xD0, not yet read). */
export function skinSections(g: Group, p: Pointers, skin: Entry): SkinSection[] | null {
  const sv = view(g, skin.block);
  const name = sv.getUint32(skin.offset + 0xc8, true), n = sv.getUint32(skin.offset + 0xcc, true);
  const rec = g.dir.entries.find((e) => e.type === SKIN_GEOMETRY && e.name === name);
  if (!rec || n < 1 || n > 16) return null;
  const out: SkinSection[] = [];
  for (let s = 0; s < n; s++) {
    const h = rec.offset + 32 * s;
    const hv = view(g, rec.block);
    const vx = p.at(rec.block, h), ix = p.at(rec.block, h + 4), bx = p.at(rec.block, h + 0x1c);
    const nv = hv.getUint32(h + 0x10, true), ni = hv.getUint32(h + 0x14, true);
    const stride = hv.getUint16(h + 0x18, true), nb = hv.getUint16(h + 0x1a, true);
    if (!vx || !ix || !bx || stride !== 40) return null;
    out.push(section(g, vx, ix, bx, nv, ni, nb));
  }
  return out;
}

function section(g: Group, vx: Target, ix: Target, bx: Target, nv: number, ni: number, nb: number): SkinSection {
  const vv = view(g, vx.block), iv = view(g, ix.block), bv = view(g, bx.block);
  const position = new Float32Array(3 * nv), normal = new Float32Array(3 * nv), uv = new Float32Array(2 * nv);
  const weights = new Uint8Array(4 * nv), bones = new Uint8Array(4 * nv);
  for (let i = 0; i < nv; i++) {
    const o = vx.offset + 40 * i;
    for (let k = 0; k < 3; k++) {
      position[3 * i + k] = vv.getFloat32(o + 4 * k, true);
      normal[3 * i + k] = vv.getFloat32(o + 12 + 4 * k, true);
    }
    for (let k = 0; k < 4; k++) { weights[4 * i + k] = vv.getUint8(o + 24 + k); bones[4 * i + k] = vv.getUint8(o + 28 + k); }
    uv[2 * i] = vv.getFloat32(o + 32, true); uv[2 * i + 1] = vv.getFloat32(o + 36, true);
  }
  const indices = Uint16Array.from({ length: ni }, (_, i) => iv.getUint16(ix.offset + 2 * i, true));
  const batches: SkinBatch[] = [];
  for (let k = 0; k < nb; k++) {
    const o = bx.offset + 142 * k;
    const u = (i: number) => bv.getUint16(o + 2 * i, true);
    const nbones = Math.min(u(0), 32);
    batches.push({
      bones: Array.from({ length: nbones }, (_, i) => [u(1 + 2 * i), u(2 + 2 * i)] as [number, number]),
      vertexStart: u(65), vertexCount: u(66), indexStart: u(67), indexCount: u(68), material: u(70),
    });
  }
  return { position, normal, uv, weights, bones, indices, batches };
}

/** The skin's (or model's) material list: the hierarchy record's +0x30 list, count +0x34. */
export function hierarchyMaterials(g: Group, p: Pointers, rec: Entry): (Target | undefined)[] {
  const h = p.at(rec.block, rec.offset + 0xc0);
  if (!h) return [];
  const n = view(g, h.block).getUint32(h.offset + 0x34, true);
  const l = p.at(h.block, h.offset + 0x30);
  if (!l || n > 64) return [];
  return p.array(l.block, l.offset, n).map((t) => t ?? undefined);
}
