// Load (undump, without running) every precompiled chunk under game_files/scripts.
// Prints counts only: the scripts are the game's content. Skips when they are absent.
import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { createVM, LuaError } from "../src/index.ts";

const ROOT = fileURLToPath(new URL("../../../game_files/scripts", import.meta.url));
const EXPECTED = 1661;

function* walk(dir: string): Generator<string> {
  for (const e of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, e.name);
    if (e.isDirectory()) yield* walk(p);
    else if (e.name.endsWith(".luac")) yield p;
  }
}

test("every game chunk undumps", { skip: !existsSync(ROOT) && "game_files/scripts absent" }, async () => {
  const vm = await createVM();
  let loaded = 0, failed = 0;
  const reasons = new Map<string, number>();
  for (const p of walk(ROOT)) {
    try {
      const f = vm.load(readFileSync(p), "@chunk");
      vm.unref(f);
      loaded++;
    } catch (e) {
      failed++;
      // the message is Lua's own (undump's), never script text
      const why = e instanceof LuaError ? e.message.replace(/`[^']*'/g, "`…'") : String(e);
      reasons.set(why, (reasons.get(why) ?? 0) + 1);
    }
    if ((loaded + failed) % 200 === 0) vm.gc();
  }
  console.log(`game chunks: loaded ${loaded} / failed ${failed} (of ${loaded + failed})`);
  for (const [why, n] of reasons) console.log(`  ${n} x ${why}`);
  assert.equal(failed, 0);
  assert.equal(loaded, EXPECTED);
});
