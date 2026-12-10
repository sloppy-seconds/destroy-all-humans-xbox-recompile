// Script loading from a folder (Node only): the chunks tools/lua_extract.py writes
// from the player's own disc to game_files/scripts/<group>/<recorded source path>.luac.
// See scripts.ts for how the engine finds a script.
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { basename, join, relative, sep } from "node:path";
import { stringCrc } from "./crc.ts";
import type { ScriptSource } from "./scripts.ts";

export class DirScriptSource implements ScriptSource {
  private readonly index = new Map<string, Map<number, string>>();
  /** chunks whose basename collides with another in the same group (expected: 0) */
  readonly collisions: number;
  readonly root: string;

  constructor(root: string) {
    this.root = root;
    let collisions = 0;
    if (!existsSync(root)) throw new Error(`no extracted scripts at ${root} (run tools/lua_decompile.sh)`);
    for (const top of readdirSync(root)) {
      const tp = join(root, top);
      if (!statSync(tp).isDirectory()) continue;
      for (const g of readdirSync(tp)) {
        const gp = join(tp, g);
        if (!statSync(gp).isDirectory()) continue;
        const m = new Map<number, string>();
        for (const f of walk(gp)) {
          const crc = stringCrc(basename(f).replace(/\.luac$/i, ""));
          if (m.has(crc)) collisions++;
          else m.set(crc, f);
        }
        this.index.set(`${top}/${g}`, m);
      }
    }
    this.collisions = collisions;
  }
  groups(): string[] { return [...this.index.keys()].sort(); }
  find(group: string, name: string): Uint8Array | undefined {
    const p = this.index.get(group)?.get(stringCrc(name));
    return p ? readFileSync(p) : undefined;
  }
  all(group: string) {
    const m = this.index.get(group);
    if (!m) return [];
    return [...m.values()].sort().map((p) => ({
      name: relative(this.root, p).split(sep).join("/"), bytes: () => readFileSync(p),
    }));
  }
  count(): number { let n = 0; for (const m of this.index.values()) n += m.size; return n; }
}

function* walk(dir: string): Generator<string> {
  for (const e of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, e.name);
    if (e.isDirectory()) yield* walk(p);
    else if (e.name.toLowerCase().endsWith(".luac")) yield p;
  }
}
