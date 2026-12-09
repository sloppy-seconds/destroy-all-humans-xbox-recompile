// Sound categories (`sound`). docs/lua-api.md, "Sound categories".
//
// PauseCategory/ResumeCategory/StopCategory(name...) and SetVolumeCategory /
// SetVolumeModifierCategory(volume, name...) hash each name and match it against an
// eight-entry table (0x233018; a copy at 0x22C85C), building a bit mask. Unknown names
// add nothing. Volumes are clamped to 0..1. The mask goes to the sound manager.
import type { Value } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { num, str, type Impl, type System } from "../system.ts";

/** bit = position; the engine's own strings */
export const CATEGORIES = ["Default", "Cinematics", "Furoncom", "Ambience", "Music", "vo", "Effects", "Exceptions"] as const;
const BY_CRC = new Map(CATEGORIES.map((c, i) => [stringCrc(c), i]));

export function categoryMask(names: Value[]): number {
  let m = 0;
  for (const v of names) {
    const s = str(v);
    const bit = s === undefined ? undefined : BY_CRC.get(stringCrc(s));
    if (bit !== undefined) m |= 1 << bit;
  }
  return m;
}

export class SoundCategories implements System {
  readonly name = "sound";
  paused = 0;
  /** StopCategory masks, in order */
  readonly stops: number[] = [];
  readonly volume = Array<number>(8).fill(1);
  readonly modifier = Array<number>(8).fill(1);

  bindings(): Record<string, Impl> {
    const clamp = (v: Value) => Math.min(1, Math.max(0, num(v) ?? 0));
    const setEach = (arr: number[]) => (a: Value[]) => {
      const m = categoryMask(a.slice(1)), v = clamp(a[0]);
      for (let b = 0; b < 8; b++) if (m & (1 << b)) arr[b] = v;
      return [];
    };
    return {
      "sound.PauseCategory": (a) => { this.paused |= categoryMask(a); return []; },
      "sound.ResumeCategory": (a) => { this.paused &= ~categoryMask(a); return []; },
      "sound.StopCategory": (a) => { this.stops.push(categoryMask(a)); return []; },
      "sound.SetVolumeCategory": setEach(this.volume),
      "sound.SetVolumeModifierCategory": setEach(this.modifier),
    };
  }
}
