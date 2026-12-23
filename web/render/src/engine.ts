// The headless engine (web/headless) in the page: the level's mission scripts run on
// the Lua 4.0 VM built to wasm (web/lua4), from the player's own extracted scripts
// (served under /disc/scripts/, listed at /disc-scripts). The viewer reads its state;
// for now, which layers are started.

import { Engine, type CallRecord } from "../../headless/src/engine.ts";
import { MapScriptSource } from "../../headless/src/scripts.ts";
import { createVM } from "../../lua4/src/index.ts";
import type { RawPad } from "../../headless/src/systems/input.ts";
import type { CharacterType } from "../../headless/src/health.ts";
import type { RegionBox } from "../../headless/src/systems/objectives.ts";

export interface PageEngine {
  readonly engine: Engine;
  /** run the engine's fixed frames that `seconds` of page time cover (at most 8 at once) */
  advance(seconds: number): Promise<void>;
}

/** Load `group`'s scripts and enter it, or null when none are served. `pad` is
 *  port 1's state, read once a frame (the keyboard, src/pad.ts). `regions` are the
 *  level's trigger boxes, which objectives test the player against; `cinematicLength`
 *  a cinematic's length from the level data, by name; `onCall` sees every binding
 *  call the scripts make (the viewer plays the sound calls, src/audio.ts). */
export async function startEngine(group: string, pad?: () => RawPad, regions?: ReadonlyMap<number, RegionBox>,
  cinematicLength?: (name: string) => number | undefined, onCall?: (r: CallRecord) => void,
  characterType?: CharacterType): Promise<PageEngine | null> {
  const list: string[] = await fetch("/disc-scripts").then((r) => (r.ok ? r.json() : [])).catch(() => []);
  const mine = list.filter((p) => p.toLowerCase().startsWith(group.toLowerCase() + "/"));
  if (!mine.length) return null;
  const scripts = new MapScriptSource();
  await Promise.all(mine.map(async (p) => {
    const r = await fetch("/disc/scripts/" + p.split("/").map(encodeURIComponent).join("/"));
    if (!r.ok) return;
    const name = p.slice(p.lastIndexOf("/") + 1).replace(/\.luac$/i, "");
    scripts.add(group, name, new Uint8Array(await r.arrayBuffer()));
  }));
  const engine = new Engine({
    scripts,
    createVM: () => createVM({ modulePath: new URL("/lua4wasm/lua4.mjs", location.href) }),
    pad: pad ? (port) => (port === 0 ? pad() : undefined) : undefined,
    regions: () => regions,
    cinematicLength: (_g, n) => cinematicLength?.(n),
    logger: onCall,
    characterType: () => characterType,
  });
  await engine.enter(group);
  const dt = 1 / 30;
  let owed = 0, busy = false;
  return {
    engine,
    async advance(seconds: number) {
      owed = Math.min(owed + seconds, 8 * dt);
      if (busy) return;
      busy = true;
      try {
        while (owed >= dt) { owed -= dt; await engine.step(); }
      } finally { busy = false; }
    },
  };
}
