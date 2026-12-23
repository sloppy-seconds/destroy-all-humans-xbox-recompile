// Disc records to three.js objects. Positions are the game's (z up); the caller
// turns the world to three's y up.

import * as THREE from "three";
import type { Group } from "../../assets/src/group.ts";
import type { Entry } from "../../assets/src/dir.ts";
import type { Target } from "../../assets/src/reloc.ts";
import type { Water } from "../../assets/src/world.ts";
import { T } from "../../assets/src/types.ts";
import { geometryBuffer, attributes, stripToList } from "../../assets/src/geometry.ts";
import { type TextureSlot, pixelFormat, levels, decodeLevel, textureData } from "../../assets/src/texture.ts";
import type { Materials } from "../../assets/src/material.ts";
import { instances } from "../../assets/src/instances.ts";
import { modelParts } from "../../assets/src/objects.ts";
import { skinSections, hierarchyMaterials } from "../../assets/src/skin.ts";
import { hierarchy } from "../../assets/src/objects.ts";
import type { PropModel } from "../../assets/src/prop.ts";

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

/** Set a material up as the game draws it (Materials.blend; docs/formats/assets.md,
 *  "Blending"): opaque draws alpha-test at 0x40, cutouts at 256 - 255 x opacity,
 *  blended ones (source alpha over, or added with flag 0x100) write no depth. Class 8 (a pass
 *  through a render target) is shown faint. */
export function applyBlend(m: THREE.Material, mats: Materials, me: Target | undefined): void {
  if (!me) return;
  const b = mats.blend(me);
  switch (b.kind) {
    case "opaque": m.alphaTest = 0x40 / 255; break;
    case "cutout": m.alphaTest = Math.min(1, Math.max(0, 0x100 - b.opacity * 255) / 255); break;
    case "blend": case "blend-test":
      m.transparent = true; m.depthWrite = false; m.alphaTest = 1 / 255;
      if (b.opacity < 1) m.opacity = b.opacity;
      break;
    case "additive":
      m.transparent = true; m.depthWrite = false; m.blending = THREE.AdditiveBlending;
      break;
    case "special": m.transparent = true; m.depthWrite = false; m.opacity = 0.25; break;
  }
}

/** Shade a basic material by the vertex colour, doubled (the colours are dark,
 *  0.03-0.3; the game's combiner setup for terrain is not decoded). */
function vertexLit(m: THREE.MeshBasicMaterial) {
  m.vertexColors = true;
  m.onBeforeCompile = (sh) => {
    sh.fragmentShader = sh.fragmentShader.replace("#include <color_fragment>", "#include <color_fragment>\n  diffuseColor.rgb *= 2.0;");
  };
}

/** One terrain piece: geometry entry `ge`; with `terrain` (its record) and `mats`, each
 *  draw group gets its material's stage-0 texture. Pass 0 is opaque; later passes
 *  (the group's material word's high byte) are blended over it by vertex alpha x
 *  texture alpha. */
export function terrainPiece(g: Group, ge: Entry, opts: { lit: boolean; terrain?: Entry; mats?: Materials; tex?: TextureCache }): THREE.Object3D {
  const { geo, groups } = geometry(g, ge);
  const list = opts.terrain && opts.mats ? opts.mats.forTerrain(opts.terrain) : [];
  const out = groups.map((word) => {
    const me = list[word & 0xff];
    const slot = me && opts.mats!.stages(me)[0];
    const map = slot && opts.tex ? opts.tex.get(slot) : null;
    const pass = word >>> 8;
    const m = new THREE.MeshBasicMaterial({ map, color: map ? 0xffffff : 0x88aa66, side: THREE.DoubleSide });
    // shader 0: colour = 2 x vertex x texture, alpha = vertex alpha x texture alpha;
    // pass 0's vertex alpha is 1, later passes carry their blend weight there
    if (pass > 0) {
      m.transparent = true; m.depthWrite = false;
      m.polygonOffset = true; m.polygonOffsetFactor = -pass; m.polygonOffsetUnits = -pass;
    }
    if (opts.lit || pass > 0) vertexLit(m);
    return m;
  });
  return new THREE.Mesh(geo, out);
}

/** An instances record at `at`: its mesh once per instance. */
export function instanced(g: Group, e: Entry, mats: Materials, tex: TextureCache): THREE.Object3D | null {
  const r = instances(g, mats.ptr, e);
  if (!r) return null;
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(r.position, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(r.uv, 2));
  geo.setIndex(new THREE.BufferAttribute(stripToList(r.indices), 1));
  const me = r.material && mats.entryAt(r.material);
  const slot = me && mats.stages(me)[0];
  const map = slot ? tex.get(slot) : null;
  const mat = new THREE.MeshBasicMaterial({ map, color: 0xffffff, side: THREE.DoubleSide });
  applyBlend(mat, mats, me);
  const im = new THREE.InstancedMesh(geo, mat, r.transforms.length);
  const m = new THREE.Matrix4(), c = new THREE.Color();
  r.transforms.forEach((t, i) => {
    m.set(t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11], 0, 0, 0, 1);
    im.setMatrixAt(i, m);
    c.setRGB(Math.min(1, r.colors[i][0] * 2), Math.min(1, r.colors[i][1] * 2), Math.min(1, r.colors[i][2] * 2));
    im.setColorAt(i, c);
  });
  return im;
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
 *  texture (docs/formats/assets.md, "Materials"); groups with none are flat grey.
 *  Without `mats`, groups are shaded by material index. */
export function mesh(g: Group, e: Entry, mats?: Materials, tex?: TextureCache): THREE.Mesh | null {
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
  const run = mats.forMesh(e);
  const out = groups.map((m) => {
    const me = run[m];
    const slot = me && mats.stages(me)[0];
    const map = slot ? tex.get(slot) : null;
    const mm = map
      ? new THREE.MeshLambertMaterial({ map, side: THREE.DoubleSide })
      : new THREE.MeshLambertMaterial({ color: 0x9a9a9a, side: THREE.DoubleSide });
    applyBlend(mm, mats, me);
    return mm;
  });
  return new THREE.Mesh(geo, out);
}

/** A skin as a three.js SkinnedMesh on its skeleton: one bone per hierarchy node
 *  (local position, quaternion and scale from the node), each vertex bound to up to
 *  four bones through its batch's palette (bone byte / 6), weights / 255. The
 *  vertices are the rest pose in object space, so the bind matrices are the inverse
 *  rest poses. Returns the bones by node name, for animation. */
export function skinned(g: Group, e: Entry, mats: Materials, tex: TextureCache, top?: Entry): { obj: THREE.Object3D; bones: Map<number, THREE.Bone> } | null {
  const secs = skinSections(g, mats.ptr, e);
  if (!secs) return null;
  const owner = top ?? e;  // lower detail levels use the top skin's hierarchy
  const nodes = hierarchy(g, mats.ptr, owner);
  const list = hierarchyMaterials(g, mats.ptr, owner).map((t) => (t ? mats.entryAt(t) : undefined));
  const bones = nodes.map(() => new THREE.Bone());
  const byName = new Map<number, THREE.Bone>();
  const index = new Map(nodes.map((n, i) => [n.name, i]));
  const roots: THREE.Bone[] = [];
  nodes.forEach((n, i) => {
    const m = new THREE.Matrix4().set(...(n.local as M16));
    m.decompose(bones[i].position, bones[i].quaternion, bones[i].scale);
    bones[i].name = "n" + n.name.toString(16);
    byName.set(n.name, bones[i]);
    const pi = n.parent ? index.get(n.parent) : undefined;
    if (pi !== undefined && pi !== i) bones[pi].add(bones[i]); else roots.push(bones[i]);
  });
  const out = new THREE.Group();
  for (const r of roots) out.add(r);
  out.updateMatrixWorld(true);
  const skeleton = new THREE.Skeleton(bones);
  for (const s of secs) {
    const nv = s.position.length / 3;
    const geo = new THREE.BufferGeometry();
    geo.setAttribute("position", new THREE.BufferAttribute(s.position, 3));
    geo.setAttribute("normal", new THREE.BufferAttribute(s.normal, 3));
    geo.setAttribute("uv", new THREE.BufferAttribute(s.uv, 2));
    const si = new Uint16Array(4 * nv), sw = new Float32Array(4 * nv);
    const all: number[] = [], ms: THREE.Material[] = [];
    for (const b of s.batches) {
      for (let v = b.vertexStart; v < b.vertexStart + b.vertexCount; v++) for (let k = 0; k < 4; k++) {
        const w = s.weights[4 * v + k], pal = b.bones[s.bones[4 * v + k] / 6];
        if (!w || !pal) continue;
        si[4 * v + k] = index.get(nodes[pal[0]]?.name ?? -1) ?? 0; sw[4 * v + k] = w / 255;
      }
      const tri = stripToList(s.indices.subarray(b.indexStart, b.indexStart + b.indexCount));
      geo.addGroup(all.length, tri.length, ms.length);
      for (const i of tri) all.push(i);
      const me = list[b.material];
      const slot = me && mats.stages(me)[0];
      const map = slot ? tex.get(slot) : null;
      const mm = new THREE.MeshBasicMaterial({ map, color: map ? 0xffffff : 0x999999, side: THREE.DoubleSide });
      applyBlend(mm, mats, me);
      ms.push(mm);
    }
    geo.setAttribute("skinIndex", new THREE.BufferAttribute(si, 4));
    geo.setAttribute("skinWeight", new THREE.BufferAttribute(sw, 4));
    geo.setIndex(all);
    const sm = new THREE.SkinnedMesh(geo, ms);
    sm.bind(skeleton, new THREE.Matrix4());  // bind at the rest pose just built
    out.add(sm);
  }
  return { obj: out, bones: byName };
}

type M16 = [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number];

/** The level's water: a flat sheet at its height over `bounds` (x0, y0, x1, y1, the
 *  terrain's extent), one sheet per water material, each with its stage-0 texture
 *  and blend. The terrain's depth hides it wherever the ground is higher. Not decoded:
 *  how the game tiles and scrolls the textures (the viewer repeats them every
 *  TILE units, the second layer at its record's own 2x scale) and its stage-1
 *  reflection; the sheets are still. */
const WATER_TILE = 16;
export function waterSurface(g: Group, w: Water, mats: Materials, tex: TextureCache, bounds: [number, number, number, number]): THREE.Object3D {
  const [x0, y0, x1, y1] = bounds;
  const out = new THREE.Group();
  w.materials.forEach((me, i) => {
    const geo = new THREE.PlaneGeometry(x1 - x0, y1 - y0);
    const b = g.block(me.block);
    const scale = new DataView(b.buffer, b.byteOffset, b.byteLength).getFloat32(me.offset + 0x10, true) || 1;
    const uv = geo.getAttribute("uv") as THREE.BufferAttribute;
    for (let k = 0; k < uv.count; k++)
      uv.setXY(k, uv.getX(k) * (x1 - x0) * scale / WATER_TILE, uv.getY(k) * (y1 - y0) * scale / WATER_TILE);
    const slot = mats.stages(me)[0];
    const map = slot ? tex.get(slot) : null;
    const m = new THREE.MeshBasicMaterial({ map, color: map ? 0xffffff : 0x335566, side: THREE.DoubleSide });
    applyBlend(m, mats, me);
    if (i > 0) { m.polygonOffset = true; m.polygonOffsetFactor = -i; m.polygonOffsetUnits = -i; }
    const mesh = new THREE.Mesh(geo, m);
    mesh.position.set((x0 + x1) / 2, (y0 + y1) / 2, w.height);
    mesh.renderOrder = i;
    out.add(mesh);
  });
  return out;
}

/** The model record a SetGeometry name stands for (hud3d.ts), by CRC: its parts in
 *  their rest poses as one group, or a bare mesh record built alone; null when the
 *  CRC names neither. */
export function modelObject(g: Group, mats: Materials, tex: TextureCache, crc: number): THREE.Object3D | null {
  const me = g.find(T.model, crc);
  if (me) {
    const grp = new THREE.Group();
    for (const part of modelParts(g, mats.ptr, me)) {
      const o = mesh(g, part.mesh, mats, tex);
      if (!o) continue;
      o.matrixAutoUpdate = false;
      o.matrix.set(...(part.pose as [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number]));
      grp.add(o);
    }
    return grp.children.length ? grp : null;
  }
  const ms = g.find(T.mesh, crc);
  return ms ? mesh(g, ms, mats, tex) : null;
}

/** A prop (../../assets/src/prop.ts propModel): one bone per hierarchy node, posed at its
 *  rest local, and each rigid part's mesh hung on its node with no offset of its own (the
 *  same placement modelParts gives a part: its node's pose). The bones are named
 *  `n<hex>` like a skin's, so figureBones() / PairAnim drive them from the prop's clips. */
export function propObject(g: Group, mats: Materials, tex: TextureCache, pm: PropModel): { obj: THREE.Object3D; bones: Map<number, THREE.Bone> } {
  const bones = pm.nodes.map(() => new THREE.Bone());
  const byName = new Map<number, THREE.Bone>();
  const index = new Map(pm.nodes.map((n, i) => [n.name, i]));
  const out = new THREE.Group();
  pm.nodes.forEach((n, i) => {
    new THREE.Matrix4().set(...(n.local as M16)).decompose(bones[i].position, bones[i].quaternion, bones[i].scale);
    bones[i].name = "n" + n.name.toString(16);
    byName.set(n.name, bones[i]);
    const pi = n.parent ? index.get(n.parent) : undefined;
    if (pi !== undefined && pi !== i) bones[pi].add(bones[i]); else out.add(bones[i]);
  });
  for (const part of pm.parts) {
    const o = mesh(g, part.mesh, mats, tex);
    if (o && bones[part.node]) bones[part.node].add(o);
  }
  return { obj: out, bones: byName };
}
