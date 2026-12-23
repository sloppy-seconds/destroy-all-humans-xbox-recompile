// Opening a group from the player's disc on node (tools and tests). In a browser
// the same Group is built from files the player picks.

import { existsSync, readFileSync } from "node:fs";
import { basename, join } from "node:path";
import { Group } from "./group.ts";
import { parseDir } from "./dir.ts";

/** `dir`: a group folder, e.g. game_files/blocks/sites/farm */
export function openGroup(dir: string): Group {
  const dirBytes = new Uint8Array(readFileSync(join(dir, basename(dir) + ".dir")));
  const pk = new Map<string, Uint8Array>();
  for (const name of parseDir(dirBytes).packages) {
    const f = join(dir, name + ".pkg");
    if (existsSync(f)) pk.set(name, new Uint8Array(readFileSync(f)));
  }
  return new Group(dirBytes, pk);
}
