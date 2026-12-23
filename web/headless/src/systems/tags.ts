// Tags, behaviours and tag markers (`mission` table): registry bookkeeping only.
// docs/lua-api.md, "Behaviours and tags".
//
// A tag is a name (string_crc) in the registry at [0x286774] holding a list of object
// handles. In the game most tags come from the level's data; here they exist only once
// a script adds to one (AddIdToTag) or the host defines them (define()).
// SetBehavior/SetDefaultBehavior record what would be installed on each member; the
// engine installs it only on members that pass a class check and are alive, which a
// headless engine cannot test, so the record keeps the request and the member count.
import type { Userdata, Value } from "../vm.ts";
import { isUserdata, lbool, luaEquals } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { str, type Impl, type System } from "../system.ts";

export interface Tag { crc: number; members: Userdata[] }
export interface BehaviorRequest { tag: number; behavior: number; params: (string | number)[]; isDefault: boolean; members: number; frame: number }
export interface Marker { tag: number; kind: number; region: boolean; n?: number }

export class Tags implements System {
  readonly name = "tags";
  readonly tags = new Map<number, Tag>();
  readonly behaviors: BehaviorRequest[] = [];
  /** the marker list at [0x25FC68] */
  readonly markers: Marker[] = [];
  private readonly frame: () => number;
  constructor(frame: () => number = () => 0) { this.frame = frame; }

  define(name: string, members: Userdata[] = []): Tag {
    const crc = stringCrc(name);
    let t = this.tags.get(crc);
    if (!t) this.tags.set(crc, (t = { crc, members: [] }));
    t.members.push(...members);
    return t;
  }
  get(name: string): Tag | undefined { return this.tags.get(stringCrc(name)); }

  bindings(): Record<string, Impl> {
    const tagName = (v: Value) => str(v) ?? "";
    const behave = (isDefault: boolean): Impl => (a) => {
      // arguments 3 and on, strings and numbers only (0x41CA0)
      const params = a.slice(2).filter((v): v is string | number => typeof v === "string" || typeof v === "number");
      const t = this.get(tagName(a[0]));
      this.behaviors.push({ tag: stringCrc(tagName(a[0])), behavior: stringCrc(tagName(a[1])), params, isDefault,
                            members: t?.members.length ?? 0, frame: this.frame() });
      return [];
    };
    return {
      "mission.AddIdToTag": (a) => {
        if (!isUserdata(a[1])) return [lbool(false)];
        const t = this.define(tagName(a[0]));
        if (!t.members.some((m) => luaEquals(m, a[1]))) t.members.push(a[1] as Userdata);
        return [lbool(true)];
      },
      "mission.RemoveIdFromTag": (a) => {
        const t = this.get(tagName(a[0]));
        const i = t ? t.members.findIndex((m) => luaEquals(m, a[1])) : -1;
        if (t && i >= 0) t.members.splice(i, 1);
        return [lbool(i >= 0)];
      },
      "mission.IsIdInTag": (a) => [lbool(!!this.get(tagName(a[1]))?.members.some((m) => luaEquals(m, a[0])))],
      "mission.DoesTagExist": (a) => [lbool(this.get(tagName(a[0])) !== undefined)],
      "mission.GetTagSize": (a) => { const t = this.get(tagName(a[0])); return [t ? t.members.length : undefined]; },
      "mission.GetTagObject": (a) => {
        const t = this.get(tagName(a[0])), i = typeof a[1] === "number" ? Math.trunc(a[1]) : 0;
        return [t?.members[i]];
      },
      "mission.RandomIdFromTag": (a) => { const t = this.get(tagName(a[0])); return t?.members.length ? [t.members[0]] : []; },
      "mission.CopyTag": (a) => {
        const src = this.get(tagName(a[0]));
        if (src) this.define(tagName(a[1]), [...src.members]);
        return [];
      },
      "mission.SetBehavior": behave(false),
      "mission.SetDefaultBehavior": behave(true),
      "mission.AddTagMarker": (a) => {
        if (this.get(tagName(a[0]))) this.markers.push({ tag: stringCrc(tagName(a[0])), kind: stringCrc(tagName(a[1])), region: false });
        return [];
      },
      "mission.RemoveTagMarker": (a) => {
        const crc = stringCrc(tagName(a[0]));
        for (let i = this.markers.length - 1; i >= 0; i--) if (!this.markers[i].region && this.markers[i].tag === crc) this.markers.splice(i, 1);
        return [];
      },
      "mission.ResetMarkers": () => { this.markers.length = 0; return []; },
    };
  }

  reset(): void { this.tags.clear(); this.behaviors.length = 0; this.markers.length = 0; }
}
