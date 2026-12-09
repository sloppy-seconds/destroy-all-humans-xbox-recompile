// Disc records to three.js objects. Positions are the game's (z up); the caller
// turns the world to three's y up.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { Entry } from "../../assets/src/dir.ts";
import { T } from "../../assets/src/types.ts";
import { geometryBuffer, attributes, stripToList } from "../../assets/src/geometry.ts";
import { type TextureSlot, pixelFormat, levels, decodeLevel, textureData } from "../../assets/src/texture.ts";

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

/** One terrain piece (its vertices are local: placement is not decoded yet). */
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

/** One mesh record: its geometry, each draw group shaded by its material index
 *  (which material that index names is not decoded yet: docs/formats/assets.md). */
export function mesh(g: Group, e: Entry): THREE.Object3D | null {
  const rec = g.bytes(e);
  if (rec.length < 0xf8) return null;
  const dv = new DataView(rec.buffer, rec.byteOffset, rec.byteLength);
  const geoName = dv.getUint32(0xec, true);
  const ge = g.find(T.geometry, geoName);
  if (!ge) return null;
  const { geo, groups } = geometry(g, ge);
  const mats = groups.map((m) => new THREE.MeshLambertMaterial({ color: PALETTE[m % PALETTE.length], side: THREE.DoubleSide }));
  return new THREE.Mesh(geo, mats);
}
