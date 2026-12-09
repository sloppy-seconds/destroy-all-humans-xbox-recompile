// Disc records to three.js objects. Positions are the game's (z up); the caller
// turns the world to three's y up.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { Entry } from "../../assets/src/dir.ts";
import { T } from "../../assets/src/types.ts";
import { geometryBuffer, attributes, stripToList } from "../../assets/src/geometry.ts";
import { type TextureSlot, pixelFormat, levels, decodeLevel, textureData } from "../../assets/src/texture.ts";
import { type Materials, materialRun } from "../../assets/src/material.ts";

/** A slot's texture as a three.js texture, every mip level decoded to RGBA8. */
export function texture(g: Group, s: TextureSlot): THREE.DataTexture | null {
  const f = pixelFormat(s.format);
  const d = textureData(g, s);
  if (!f || !d) return null;
  const ls = levels(f, s.width, s.height, s.levels);
  const imgs = ls.map((l) => decodeLevel(f, d.bytes.subarray(l.offset, l.offset + l.size), l.width, l.height));
  const t = new THREE.DataTexture(imgs[0].rgba, s.width, s.height, THREE.RGBAFormat);
  // a full chain down to 1x1 only; three needs every level to use mipmaps
  if (imgs.length > 1 && Math.max(s.width, s.height) >> (imgs.length - 1) === 1)
    t.mipmaps = imgs.map((i) => ({ data: i.rgba, width: i.width, height: i.height })) as unknown as typeof t.mipmaps;
  t.colorSpace = THREE.SRGBColorSpace;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.magFilter = THREE.LinearFilter;
  t.minFilter = t.mipmaps && t.mipmaps.length > 1 ? THREE.LinearMipmapLinearFilter : THREE.LinearFilter;
  t.generateMipmaps = false;
  t.flipY = false;
  t.needsUpdate = true;
  return t;
}

/** A geometry buffer: one BufferGeometry, with a three.js group per draw group. */
export function geometry(g: Group, e: Entry): { geo: THREE.BufferGeometry; groups: number[] } {
  const gb = geometryBuffer(g, e);
  const a = attributes(gb);
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(a.position, 3));
  if (a.uv) geo.setAttribute("uv", new THREE.BufferAttribute(a.uv, 2));
  if (a.normal) geo.setAttribute("normal", new THREE.BufferAttribute(a.normal, 3));
  if (a.color) geo.setAttribute("color", new THREE.BufferAttribute(a.color, 4));
  const runs = gb.drawGroups ?? [{ indexStart: 0, indexCount: gb.indexCount, material: 0 }];
  const all: number[] = [];
  const mats: number[] = [];
  for (const r of runs) {
    const list = stripToList(gb.indices.subarray(r.indexStart, r.indexStart + r.indexCount));
    geo.addGroup(all.length, list.length, mats.length);
    mats.push(r.material);
    for (const i of list) all.push(i);
  }
  geo.setIndex(all);
  if (!a.normal) geo.computeVertexNormals();
  geo.computeBoundingSphere();
  return { geo, groups: mats };
}

/** One terrain piece. Its vertices are local; a placement entry positions it. */
export function terrainPiece(g: Group, e: Entry, opts: { lit: boolean }): THREE.Object3D {
  const mat = new THREE.MeshBasicMaterial({ vertexColors: opts.lit, color: opts.lit ? 0xffffff : 0x88aa66, side: THREE.DoubleSide });
  if (opts.lit) {
    // the vertex colours are dark (0.03-0.3); shown doubled until the passes that use them are known
    mat.onBeforeCompile = (sh) => {
      sh.fragmentShader = sh.fragmentShader.replace("#include <color_fragment>", "#include <color_fragment>\n  diffuseColor.rgb *= 2.0;");
    };
  }
  const { geo } = geometry(g, e);
  return new THREE.Mesh(geo, mat);
}

const PALETTE = [0xd08770, 0xa3be8c, 0x81a1c1, 0xebcb8b, 0xb48ead, 0x88c0d0, 0xbf616a, 0x8fbcbb];

/** Decoded textures, one per slot. */
export class TextureCache {
  private readonly map = new Map<TextureSlot, THREE.Texture | null>();
  private readonly g: Group;
  constructor(g: Group) { this.g = g; }
  get(s: TextureSlot): THREE.Texture | null {
    if (!this.map.has(s)) this.map.set(s, texture(this.g, s));
    return this.map.get(s)!;
  }
}

/** One mesh record. With `mats`, each draw group gets its material's stage-0
 *  texture (docs/formats/assets.md, "Materials"): the run of materials follows the
 *  mesh named `listFrom` (a Lod's top-detail mesh) or the mesh itself. Groups with
 *  no texture found are flat grey; without `mats`, groups are shaded by index. */
export function mesh(g: Group, e: Entry, mats?: Materials, tex?: TextureCache, listFrom?: Entry): THREE.Mesh | null {
  const rec = g.bytes(e);
  if (rec.length < 0xf8) return null;
  const dv = new DataView(rec.buffer, rec.byteOffset, rec.byteLength);
  const ge = g.find(T.geometry, dv.getUint32(0xec, true));
  if (!ge) return null;
  const { geo, groups } = geometry(g, ge);
  if (!mats || !tex) {
    const flat = groups.map((m) => new THREE.MeshLambertMaterial({ color: PALETTE[m % PALETTE.length], side: THREE.DoubleSide }));
    return new THREE.Mesh(geo, flat);
  }
  const run = materialRun(g, listFrom ?? e);
  const out = groups.map((m) => {
    const me = run[m];
    const t = me && mats.texture(me);
    const map = t ? tex.get(t.slot) : null;
    return map
      ? new THREE.MeshLambertMaterial({ map, side: THREE.DoubleSide, alphaTest: 0.5, transparent: false })
      : new THREE.MeshLambertMaterial({ color: 0x9a9a9a, side: THREE.DoubleSide });
  });
  return new THREE.Mesh(geo, out);
}
