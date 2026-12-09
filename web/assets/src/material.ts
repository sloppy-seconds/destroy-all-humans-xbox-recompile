// Which materials a mesh's draw groups use, and a material's textures
// (docs/formats/assets.md, "Materials"). The game resolves both through pointers
// it sets at load; these are the rules that reproduce what it drew on the farm.
//
// Draw lists, checked against the game's draws (DAH_SCENE_TRACE): a draw group's
// material index counts into a run of `material` records in the mesh's block:
//   * a mesh drawn under a Lod uses the run that follows the Lod's top-detail mesh
//     (the mesh whose own name is the Lod's; its `meshdata`, of the same name, gives
//     the run's length) - all 31 Lod lists seen;
//   * a part of a model (a `0x2C84BEFF` record followed by its part meshes) uses the
//     first run after the part - 122 of 133 parts seen; for the other 11 (4% of
//     draws) the run is elsewhere, not yet known where.
// Textures: stage 0 is the texture slot right after the material (75 of 157 seen),
// else, unverified, the slot after another material with the same id. For the rest
// the game's link is a load-time pointer whose source is not found yet.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import { T } from "./types.ts";
import { recordName } from "./world.ts";
import { type TextureSlot, textureSlots } from "./texture.ts";

/** The material records a mesh's draw groups index, in order. */
export function materialRun(g: Group, mesh: Entry): Entry[] {
  const es = g.sortedIn(mesh.block);
  let k = es.findIndex((e) => e.index === mesh.index) + 1;
  while (k < es.length && es[k].type !== T.material) k++;
  const run: Entry[] = [];
  for (; k < es.length && es[k].type === T.material; k++) run.push(es[k]);
  return run;
}

export class Materials {
  private readonly meshByName = new Map<number, Entry>();
  private readonly slotAfter = new Map<number, TextureSlot>();   // material entry index -> slot
  private readonly slotById = new Map<number, TextureSlot>();    // material id -> a slot

  private readonly g: Group;

  constructor(g: Group) {
    this.g = g;
    for (const e of g.ofType(T.mesh)) this.meshByName.set(recordName(g, e), e);
    const slots = [...textureSlots(g).values()];
    const at = new Map(slots.map((s) => [`${s.block}:${s.offset}`, s]));
    for (const m of g.ofType(T.material)) {
      const s = at.get(`${m.block}:${m.offset + m.size}`);
      if (!s) continue;
      this.slotAfter.set(m.index, s);
      const id = recordName(g, m);
      if (!this.slotById.has(id)) this.slotById.set(id, s);
    }
  }

  /** A mesh by its own name (a Lod's name is its top-detail mesh's). */
  mesh(name: number): Entry | undefined {
    return this.meshByName.get(name);
  }

  /** Stage 0's texture slot, and whether it is the confirmed kind (right after). */
  texture(m: Entry): { slot: TextureSlot; confirmed: boolean } | undefined {
    const own = this.slotAfter.get(m.index);
    if (own) return { slot: own, confirmed: true };
    const s = this.slotById.get(recordName(this.g, m));
    return s ? { slot: s, confirmed: false } : undefined;
  }
}
