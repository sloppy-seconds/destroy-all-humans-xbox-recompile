// Script loading: the chunks tools/lua_extract.py writes from the player's own disc
// to game_files/scripts/<group>/<recorded source path>.luac. Nothing here is the
// game's content; the chunks stay under game_files/ (gitignored).
//
// The engine finds a script as an asset of type "lua" by string_crc(name) in the
// current group's package (0x0DB220; docs/lua-boot-order.md). Within a group every
// chunk's file name (without extension) is unique, so the index is that basename's
// CRC. `dofile(name)` and the group's "ignition" resolve through it.
// The reader for a folder of chunks is in scripts-node.ts (Node only); this file runs
// in a browser too.
import { stringCrc } from "./crc.ts";

export interface ScriptSource {
  /** groups available, as "<folder>/<group>" (e.g. "startup/e") */
  groups(): string[];
  /** a script of `group` by name (case-insensitive, the engine's hash), or undefined */
  find(group: string, name: string): Uint8Array | undefined;
  /** every chunk of a group, for load checks */
  all(group: string): { name: string; bytes: () => Uint8Array }[];
}

/** An in-memory source (tests): group -> name -> bytes. */
export class MapScriptSource implements ScriptSource {
  private readonly m = new Map<string, Map<number, { name: string; bytes: Uint8Array }>>();
  add(group: string, name: string, bytes: Uint8Array): this {
    let g = this.m.get(group);
    if (!g) this.m.set(group, (g = new Map()));
    g.set(stringCrc(name), { name, bytes });
    return this;
  }
  groups(): string[] { return [...this.m.keys()].sort(); }
  find(group: string, name: string): Uint8Array | undefined { return this.m.get(group)?.get(stringCrc(name))?.bytes; }
  all(group: string) { return [...(this.m.get(group)?.values() ?? [])].map((e) => ({ name: e.name, bytes: () => e.bytes })); }
}

/** The group a driver.Load argument names. The engine builds a package path from it
 *  (0x0DB0F0 -> 0x0DBF40); the boot groups are "blocks\startup\<c>" and
 *  "blocks\audio\<c>" (0x0DB540, 0x0DB3C0). Accepts either separator, with or
 *  without the "blocks" prefix, case-insensitive. */
export function groupOf(arg: string, known: string[]): string | undefined {
  const parts = arg.replace(/\\/g, "/").toLowerCase().split("/").filter((p) => p && p !== ".");
  if (parts[0] === "blocks") parts.shift();
  const want = parts.join("/");
  return known.find((g) => g.toLowerCase() === want)
    ?? known.find((g) => want.endsWith("/" + g.toLowerCase()));
}
