// Which materials a draw uses, and a material's textures, through the load-time
// pointers (src/reloc.ts; docs/formats/assets.md, "Materials").
//
//   mesh +0xE8         -> its meshdata (16 bytes: type, name, +8 list, +12 count)
//   meshdata +8        -> `count` pointers to material records: a draw group's
//                         material index counts into this list
// A model's part meshes (0x2C84BEFF +0xC4: 8-byte items, the mesh at +4; +0xC8 count)
// have no meshdata: the caller passes their list at draw time. For them the rule
// is the run of material records that follows the part in its block (122 of 133
// parts seen); the model's own +0xC0 is a node hierarchy, not a material list.
//   material +0x6C     -> four texture stages, each a pointer to a texture slot
//   terrain +0xB4      -> its material list, +0xB8 the count. A terrain draw group's
//                         material word: low byte the index, high byte the pass
// Checked against the game's draws on the farm (DAH_SCENE_TRACE, 200 s).

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import { T } from "./types.ts";
import { recordName } from "./world.ts";
import { Pointers, type Target } from "./reloc.ts";
import { type TextureSlot, readSlot } from "./texture.ts";

export class Materials {
  readonly ptr: Pointers;
  private readonly g: Group;
  private readonly at = new Map<string, Entry>();
  private readonly modelOf = new Map<number, Entry>();       // part mesh entry index -> model
  private readonly meshByName = new Map<number, Entry>();
  private readonly texData: Set<number>;

  constructor(g: Group) {
    this.g = g;
    this.ptr = new Pointers(g);
    for (const e of g.dir.entries) this.at.set(`${e.block}:${e.offset}`, e);
    for (const e of g.ofType(T.mesh)) this.meshByName.set(recordName(g, e), e);
    this.texData = new Set(g.ofType(T.texturedata).map((e) => e.name));
    for (const m of g.ofType(T.model)) {
      const n = this.u32(m, 0xc8);
      for (let i = 0; i < n; i++) {
        const list = this.ptr.at(m.block, m.offset + 0xc4);
        const part = list && this.ptr.at(list.block, list.offset + 8 * i + 4);
        const pe = part && this.entryAt(part);
        if (pe) this.modelOf.set(pe.index, m);
      }
    }
  }

  private u32(e: { block: number; offset: number }, o: number): number {
    const b = this.g.block(e.block);
    return new DataView(b.buffer, b.byteOffset, b.byteLength).getUint32(e.offset + o, true);
  }

  private f32(e: { block: number; offset: number }, o: number): number {
    const b = this.g.block(e.block);
    return new DataView(b.buffer, b.byteOffset, b.byteLength).getFloat32(e.offset + o, true);
  }

  /** The record that starts where a pointer points. */
  entryAt(t: Target): Entry | undefined {
    return this.at.get(`${t.block}:${t.offset}`);
  }

  /** A mesh by its own name (a Lod's name is its top-detail mesh's). */
  mesh(name: number): Entry | undefined {
    return this.meshByName.get(name);
  }

  /** A meshdata-shaped list (pointer at +8, count at +12) at `md`. */
  private list(md: Target): (Entry | undefined)[] {
    const n = this.u32(md, 12);
    const l = this.ptr.at(md.block, md.offset + 8);
    if (!l || n > 256) return [];
    return this.ptr.array(l.block, l.offset, n).map((t) => (t ? this.entryAt(t) : undefined));
  }

  /** The materials a mesh's draw groups index, in order, and how they were found. */
  forMesh(mesh: Entry): (Entry | undefined)[] {
    return this.lookup(mesh).list;
  }

  lookup(mesh: Entry): { list: (Entry | undefined)[]; how: "meshdata" | "run after the part" | "none" } {
    const md = this.ptr.at(mesh.block, mesh.offset + 0xe8);
    if (md) return { list: this.list(md), how: "meshdata" };
    const run = materialRun(this.g, mesh);
    return run.length ? { list: run, how: "run after the part" } : { list: [], how: "none" };
  }

  /** Whether a mesh is a part of a model. */
  isPart(mesh: Entry): boolean {
    return this.modelOf.has(mesh.index);
  }

  /** A terrain record's materials, in order. */
  forTerrain(terrain: Entry): (Entry | undefined)[] {
    const n = this.u32(terrain, 0xb8);
    const l = this.ptr.at(terrain.block, terrain.offset + 0xb4);
    if (!l || n > 64) return [];
    return this.ptr.array(l.block, l.offset, n).map((t) => (t ? this.entryAt(t) : undefined));
  }

  /** How the game draws a material (0x0EA010): its blend class, from the flags at
   *  +0x7C, the opacity at +0x68 and its stage-0 texture's alpha kind (slot word 4:
   *  2 a cutout, 3 a full alpha channel).
   *  - "special": flag 0x80000 (class 8, a pass through a render target);
   *  - "opaque" / "cutout": no 0x700 flags, opacity 1, and the texture has no full
   *    alpha (or flag 0x40000); a cutout texture is alpha-tested;
   *  - "blend-test": flag 0x800 (class 0: blended and alpha-tested);
   *  - "blend": everything else (class 6: source alpha over).
   *  Also: flag 0x4000 turns culling off (0x0E5C00). */
  blend(m: Target): { kind: "special" | "opaque" | "cutout" | "blend-test" | "blend" | "additive"; twoSided: boolean; opacity: number } {
    const flags = this.u32(m, 0x7c);
    const opacity = this.f32(m, 0x68);
    const twoSided = (flags & 0x4000) !== 0;
    if (flags & 0x80000) return { kind: "special", twoSided, opacity };
    const alpha = this.stages(m)[0]?.word4 ?? 0;
    if ((alpha !== 3 || (flags & 0x40000)) && !(flags & 0x700) && opacity >= 1)
      return { kind: alpha === 2 ? "cutout" : "opaque", twoSided, opacity };
    if (flags & 0x800) return { kind: "blend-test", twoSided, opacity };
    if (!(flags & 0x700) && alpha === 2) return { kind: "cutout", twoSided, opacity };
    // flag 0x100: drawn ONE/ONE (measured against the game's draws: tools/verify-blend.ts)
  return { kind: flags & 0x100 ? "additive" : "blend", twoSided, opacity };
  }

  /** Texture slots of a material's four stages (undefined: stage unused). */
  stages(m: Target): (TextureSlot | undefined)[] {
    return this.ptr.array(m.block, m.offset + 0x6c, 4).map((t) => {
      if (!t) return undefined;
      return readSlot(this.g, t.block, this.g.block(t.block), t.offset, this.texData) ?? undefined;
    });
  }
}

/** The run of material records that follows a record in its block. */
export function materialRun(g: Group, after: Entry): Entry[] {
  const es = g.sortedIn(after.block);
  let k = es.findIndex((e) => e.index === after.index) + 1;
  while (k < es.length && es[k].type !== T.material) k++;
  const run: Entry[] = [];
  for (; k < es.length && es[k].type === T.material; k++) run.push(es[k]);
  return run;
}
