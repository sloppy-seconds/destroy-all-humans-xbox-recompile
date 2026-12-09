// The radar's lists (`hud.radar`, the radar object at [0x25B160], built by 0x061820).
// docs/lua-api.md, "Radar".
//
// Three fixed-capacity lists, each built with capacity 10 (0x061820: 0xFD6F0(10) for
// regions, 0x61320(10) at +0x24 for tags and +0x48 for groups). Add(name, kind [, n
// [, flag]]) does nothing if the name's CRC is already listed or the list is full;
// otherwise it appends {crc(name), crc(kind), n (default FLT_MAX), flag (absent or
// non-nil)}. Remove(name) drops that entry.
import { stringCrc } from "../crc.ts";
import { flagArg, num, str, type Impl, type System } from "../system.ts";

export const RADAR_CAPACITY = 10;
export const FLT_MAX = 3.4028234663852886e38; // 0x7F7FFFFF

export interface RadarEntry { crc: number; kind: number; n: number; flag: boolean }
export type RadarList = "tag" | "region" | "group";

export class Radar implements System {
  readonly name = "radar";
  readonly lists: Record<RadarList, RadarEntry[]> = { tag: [], region: [], group: [] };
  north = 0;

  add(list: RadarList, name: string, kind: string, n = FLT_MAX, flag = true): boolean {
    const l = this.lists[list], crc = stringCrc(name);
    if (l.some((e) => e.crc === crc) || l.length >= RADAR_CAPACITY) return false;
    l.push({ crc, kind: stringCrc(kind), n: Math.fround(n), flag });
    return true;
  }
  remove(list: RadarList, name: string): void {
    const l = this.lists[list], crc = stringCrc(name);
    const i = l.findIndex((e) => e.crc === crc);
    if (i >= 0) l.splice(i, 1);
  }

  bindings(): Record<string, Impl> {
    const add = (list: RadarList): Impl => (a) => {
      this.add(list, str(a[0]) ?? "", str(a[1]) ?? "", num(a[2]) ?? FLT_MAX, flagArg(a, 3));
      return [];
    };
    const remove = (list: RadarList): Impl => (a) => { this.remove(list, str(a[0]) ?? ""); return []; };
    return {
      "hud.radar.AddTag": add("tag"), "hud.radar.AddRegion": add("region"), "hud.radar.AddGroup": add("group"),
      "hud.radar.RemoveTag": remove("tag"), "hud.radar.RemoveRegion": remove("region"), "hud.radar.RemoveGroup": remove("group"),
      // Reset (0x0614A0) is taken to empty all three lists; its code was not read
      "hud.radar.Reset": () => { for (const l of Object.values(this.lists)) l.length = 0; return []; },
      "hud.radar.SetNorth": (a) => { this.north = num(a[0]) ?? 0; return []; },
    };
  }
  reset(): void { for (const l of Object.values(this.lists)) l.length = 0; }
}
