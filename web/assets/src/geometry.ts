// Geometry buffers (docs/formats/assets.md): a 32-byte header, then 16-bit indices
// at the next 128-byte boundary in the block, then the vertices at the next
// 128-byte boundary after them. The indices are one triangle strip, runs joined by
// degenerate triangles. The vertex layout below is the one checked against the
// inputs the game's draws fetch (tools/verify-gpu.ts).

import type { Entry } from "./dir.ts";
import { T } from "./types.ts";
import type { Group } from "./group.ts";

export interface GeometryBuffer {
  readonly entry: Entry;
  readonly vertexCount: number;
  readonly indexCount: number;
  readonly stride: number;
  /** high half of header word 5, not yet read (0 or 3 seen) */
  readonly flags: number;
  /** header word 6, low half: draw groups (the draw code reads it as a short) */
  readonly groups: number;
  /** offsets in the block */
  readonly indexOffset: number;
  readonly vertexOffset: number;
  readonly indices: Uint16Array;
  readonly vertices: Uint8Array;
  /** the draw groups, or null where the items were not found where expected */
  readonly drawGroups: readonly DrawGroup[] | null;
}

/** One draw: a run of the strip, drawn with one material. Read from the 12-byte
 *  items after the vertices (six u16); the draw code reads the material index at
 *  +8 (0x0E6E20) and indexes the list of materials the drawing node supplies. */
export interface DrawGroup {
  readonly vertexStart: number;
  readonly vertexCount: number;
  /** a run of `indices`; the indices in it are absolute */
  readonly indexStart: number;
  readonly indexCount: number;
  readonly material: number;
  readonly primitives: number;
}

/** Group items: right after the vertices, or at the first alignment where the
 *  items' index runs tile the strip exactly and their vertex ranges lie in the
 *  buffer. */
function readGroups(b: Uint8Array, end: number, n: number, nv: number, ni: number): DrawGroup[] | null {
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  for (const a of [4, 16, 32, 64, 128]) {
    const o = align(end, a);
    if (o + 12 * n > b.length) continue;
    const out: DrawGroup[] = [];
    let vs = 0, is = 0;
    for (let k = 0; k < n; k++) {
      const h = (i: number) => dv.getUint16(o + 12 * k + 2 * i, true);
      const gr = { vertexStart: h(0), vertexCount: h(1), indexStart: h(2), indexCount: h(3), material: h(4), primitives: h(5) };
      // index runs tile the strip; vertex ranges lie in the buffer (groups may share)
      if (gr.indexStart !== is || gr.vertexStart + gr.vertexCount > nv) break;
      vs = Math.max(vs, gr.vertexStart + gr.vertexCount); is += gr.indexCount;
      out.push(gr);
    }
    if (out.length === n && is === ni && vs <= nv) return out;
  }
  return null;
}

const align = (v: number, a: number) => Math.ceil(v / a) * a;

/** A geometry buffer (T.geometry, 32-byte header: 3 zero words, vertices, indices,
 *  stride | flags << 16, groups, 0) or a terrain patch's (T.terrainGeometry, 24-byte
 *  header: 2 zero words, vertices, indices, groups, 0; stride 24). */
export function geometryBuffer(g: Group, e: Entry): GeometryBuffer {
  const b = g.block(e.block);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const o = e.offset;
  const terrain = e.type === T.terrainGeometry;
  const w = (i: number) => dv.getUint32(o + 4 * i, true);
  const vertexCount = terrain ? w(2) : w(3), indexCount = terrain ? w(3) : w(4);
  const stride = terrain ? 24 : w(5) & 0xffff, flags = terrain ? 0 : w(5) >>> 16;
  const groups = (terrain ? w(4) : w(6)) & 0xffff;   // a short: the draw code reads +0x18 as one
  const indexOffset = align(o + (terrain ? 24 : 32), 128);
  const vertexOffset = align(indexOffset + 2 * indexCount, 128);
  if (vertexOffset + vertexCount * stride > b.length) throw new Error(`geometry ${e.name.toString(16)} runs past its block`);
  const indices = new Uint16Array(indexCount);
  for (let i = 0; i < indexCount; i++) indices[i] = dv.getUint16(indexOffset + 2 * i, true);
  const end = vertexOffset + vertexCount * stride;
  return { entry: e, vertexCount, indexCount, stride, flags, groups, indexOffset, vertexOffset, indices,
           vertices: b.subarray(vertexOffset, end), drawGroups: readGroups(b, end, groups, vertexCount, indexCount) };
}

export interface Attributes {
  readonly position: Float32Array; // xyz
  readonly uv?: Float32Array;      // uv
  readonly normal?: Float32Array;  // xyz
  /** RGBA 0..1 (terrain) */
  readonly color?: Float32Array;
}

/** The vertex attributes, for the layouts known:
 *  stride 28: position (3 f32), uv (2 f32), normal (3 s16, normalised), 2 bytes unread;
 *  terrain, stride 24: position (3 f32), uv (2 f32), colour (ARGB8).
 *  Both checked against the inputs the game's draws fetch (tools/verify-gpu.ts). */
export function attributes(gb: GeometryBuffer): Attributes {
  const n = gb.vertexCount, s = gb.stride;
  const dv = new DataView(gb.vertices.buffer, gb.vertices.byteOffset, gb.vertices.byteLength);
  const position = new Float32Array(3 * n);
  for (let i = 0; i < n; i++)
    for (let k = 0; k < 3; k++) position[3 * i + k] = dv.getFloat32(i * s + 4 * k, true);
  if (gb.entry.type === T.terrainGeometry) {
    const uv = new Float32Array(2 * n), color = new Float32Array(4 * n);
    for (let i = 0; i < n; i++) {
      uv[2 * i] = dv.getFloat32(i * s + 12, true); uv[2 * i + 1] = dv.getFloat32(i * s + 16, true);
      const c = dv.getUint32(i * s + 20, true);
      color[4 * i] = ((c >>> 16) & 255) / 255; color[4 * i + 1] = ((c >>> 8) & 255) / 255;
      color[4 * i + 2] = (c & 255) / 255; color[4 * i + 3] = (c >>> 24) / 255;
    }
    return { position, uv, color };
  }
  if (s < 20) return { position };
  const uv = new Float32Array(2 * n);
  for (let i = 0; i < n; i++)
    for (let k = 0; k < 2; k++) uv[2 * i + k] = dv.getFloat32(i * s + 12 + 4 * k, true);
  if (s < 26) return { position, uv };
  const normal = new Float32Array(3 * n);
  for (let i = 0; i < n; i++)
    for (let k = 0; k < 3; k++) normal[3 * i + k] = Math.max(-1, dv.getInt16(i * s + 20 + 2 * k, true) / 32767);
  return { position, uv, normal };
}

/** A strip as a triangle list, degenerate triangles dropped, winding alternated. */
export function stripToList(strip: ArrayLike<number>): Uint32Array {
  const out: number[] = [];
  for (let i = 0; i + 2 < strip.length; i++) {
    const a = strip[i], b = strip[i + 1], c = strip[i + 2];
    if (a === b || b === c || a === c) continue;
    if (i & 1) out.push(b, a, c); else out.push(a, b, c);
  }
  return Uint32Array.from(out);
}
