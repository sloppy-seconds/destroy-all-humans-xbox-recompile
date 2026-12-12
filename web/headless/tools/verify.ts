// npm run verify [-- --group sites/<g>] [--frames N] [--boot-frames N] [--save 004-00N.bin]
//   [--boot-route tools/routes/<r>.txt --boot-route-group shell/main --boot-route-at L]
//   pad 1 plays a route in the boot from that group's entry (route loop L there)
//   [--saves <dir>]  the save slots from the player's saves (004-00N.bin under dir)
//   [--route tools/routes/<r>.txt --route-at L]  pad 1 plays the route; the mission's
//   frame 0 is route loop L (the game's Lua trace gives it: the R line after the
//   group switch)
// --save seeds the progress store for step 3 from a save file (the player's own).
//
// Verification 1-3 of docs/lua-engine-plan.md, Phase 3, on the real Lua 4.0 VM:
//   1. load:    every chunk under game_files/scripts undumps (needs the VM's `load`,
//               which is outside the contract; skipped if the VM lacks it);
//   2. boot:    the start-up group's ignition runs with no Lua error, then the boot
//               frames run (switches included);
//   3. mission: a level group is entered as a switch would enter it and runs N frames
//               with no Lua error; calls are counted per binding.
// The VM is found at $HEADLESS_VM (a module exporting createVM), else web/lua4. With
// no real VM it prints SKIP and exits 0: MockVM cannot run Lua.
// Prints counts only. The full call log and the error texts (which quote script
// names) go to game_files/headless/ (gitignored).
import { existsSync, mkdirSync, readFileSync, writeFileSync, createWriteStream, openSync, readSync, closeSync, readdirSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";
import { DirScriptSource } from "../src/scripts-node.ts";
import { parseRoute, NEUTRAL } from "../src/systems/input.ts";
import { Engine, type CallRecord } from "../src/engine.ts";
import type { Value, VM } from "../src/vm.ts";
import { openGroup } from "../../assets/src/node.ts";
import { readRegions } from "../../assets/src/regions.ts";
import { readCinematic } from "../../assets/src/cinematic.ts";
import { Pointers } from "../../assets/src/reloc.ts";
import { stringCrc } from "../src/crc.ts";
import { binkFrameCount } from "../src/systems/movies.ts";

const repo = (p: string) => fileURLToPath(new URL("../../../" + p, import.meta.url));
const argv = process.argv.slice(2);
const opt = (name: string, def: string) => { const i = argv.indexOf("--" + name); return i >= 0 ? argv[i + 1] : def; };

type Factory = () => Promise<VM & { load?(c: Uint8Array, n: string): unknown; close?(): void }>;
async function findVM(): Promise<Factory | string> {
  const env = process.env.HEADLESS_VM;
  const mod = env ? pathToFileURL(env).href : new URL("../../lua4/src/index.ts", import.meta.url).href;
  if (!env && !existsSync(repo("build/lua4wasm/lua4.mjs"))) return "build/lua4wasm/lua4.mjs absent (tools/build_lua4_wasm.sh)";
  try {
    const m = await import(mod) as { createVM?: () => Promise<VM> };
    if (typeof m.createVM !== "function") return `${mod} exports no createVM`;
    return m.createVM as Factory;
  } catch (e) {
    return `cannot load ${mod}: ${e instanceof Error ? e.message : String(e)}`;
  }
}

const mask = (s: string) => s.replace(/`[^']*'/g, "`…'").replace(/"[^"]*"/g, "\"…\"").replace(/\[string [^\]]*\]/g, "[chunk]");

function summarize(v: Value): unknown {
  if (v === undefined || typeof v !== "object") return v;
  return v.kind === "userdata" ? { u: v.ptr } : { [v.kind]: v.ref };
}

async function main(): Promise<number> {
  const scriptsDir = repo("game_files/scripts");
  if (!existsSync(scriptsDir)) { console.log("SKIP: game_files/scripts absent (tools/lua_decompile.sh)"); return 0; }
  const vmf = await findVM();
  if (typeof vmf === "string") { console.log(`SKIP: no real Lua VM, only MockVM (${vmf})`); return 0; }
  const scripts = new DirScriptSource(scriptsDir);
  const outDir = repo("game_files/headless");
  mkdirSync(outDir, { recursive: true });
  let failed = false;

  // 1. load
  {
    const vm = await vmf();
    if (typeof vm.load !== "function") console.log("1 load: SKIP (the VM has no load(); the contract runs chunks, it does not only undump them)");
    else {
      let ok = 0, bad = 0;
      for (const g of scripts.groups()) for (const c of scripts.all(g)) {
        try { const f = vm.load(c.bytes(), "@chunk"); if (f && typeof f === "object") vm.unref(f as never); ok++; }
        catch { bad++; }
        if ((ok + bad) % 200 === 0) vm.gc();
      }
      console.log(`1 load: ${ok} of ${ok + bad} chunks undump (${scripts.groups().length} groups, ${scripts.collisions} name collisions)`);
      if (bad) failed = true;
    }
    vm.close?.();
  }

  const regionsOf = new Map<string, ReturnType<typeof readRegions>>();
  const groupsOf = new Map<string, Awaited<ReturnType<typeof openGroup>>>();
  const cinLength = (group: string, name: string) => {
    const g = groupsOf.get(group);
    return g ? readCinematic(g, new Pointers(g), stringCrc(name) >>> 0)?.length : undefined;
  };
  const runEngine = async (label: string, group: string, frames: number) => {
    const log = createWriteStream(`${outDir}/${label}.calls.jsonl`);
    const route = opt("route", "");
    const at = Number(opt("route-at", "0"));
    const play = route && label.startsWith("3") ? parseRoute(readFileSync(route, "utf8")) : undefined;
    // the boot: pad 1 plays --boot-route from the entry of --boot-route-group, at the
    // route loop the game was at when it entered that group (its Lua trace's R line)
    const bootRoute = opt("boot-route", "");
    const bootPlay = bootRoute && label.startsWith("2") ? parseRoute(readFileSync(bootRoute, "utf8")) : undefined;
    const bootGroup = opt("boot-route-group", "shell/main").toLowerCase();
    const bootAt = Number(opt("boot-route-at", "813"));
    let seenGroup: string | undefined, enteredAt = 0;
    let current: Engine | undefined;            // set once constructed: Input asks at frame 0, from the constructor
    const bootPad = bootPlay ? (port: number, frame: number) => {
      const g = current?.group;
      if (g !== seenGroup) { seenGroup = g; enteredAt = frame; }
      if (port !== 0) return undefined;
      // connected from the start (Input decides that at frame 0), idle until the group
      if (!seenGroup?.toLowerCase().startsWith(bootGroup)) return NEUTRAL;
      return bootPlay(bootAt + frame - enteredAt);
    } : undefined;
    const engine = new Engine({
      createVM: vmf, scripts,
      pad: play ? (port, frame) => (port === 0 ? play(at + frame) : undefined) : bootPad,
      regions: (g) => regionsOf.get(g),
      cinematicLength: cinLength,
      movieFrames: (path) => {
        const f = repo("game_files/" + path.replace(/\\/g, "/"));
        if (!existsSync(f)) return undefined;
        const fd = openSync(f, "r"), b = new Uint8Array(12);
        readSync(fd, b, 0, 12, 0);
        closeSync(fd);
        return binkFrameCount(b);
      },
      logger: (r: CallRecord) => log.write(JSON.stringify({ ...r, args: r.args.map(summarize) }) + "\n"),
    });
    current = engine;
    // --saves <dir>: the save slots from the player's own saves (found anywhere under dir)
    const savesDir = opt("saves", "");
    if (savesDir) {
      const files: (Uint8Array | undefined)[] = [];
      const walk = (d: string) => {
        for (const e of readdirSync(d, { withFileTypes: true })) {
          if (e.isDirectory()) walk(`${d}/${e.name}`);
          const m = /^004-00([0-2])\.bin$/i.exec(e.name);
          if (m && e.isFile()) files[Number(m[1])] = readFileSync(`${d}/${e.name}`);
        }
      };
      walk(savesDir);
      engine.progress.loadSlots(files);
    }
    const save = opt("save", "");
    if (save && label.startsWith("3")) engine.progress.loadSaveFile(readFileSync(save));
    let switches = 0;
    const blocks = repo("game_files/blocks/" + group);
    if (existsSync(blocks)) {
      const og = await openGroup(blocks);
      groupsOf.set(group, og);
      regionsOf.set(group, readRegions(og));
    }
    await engine.enter(group);
    const afterIgnition = engine.failures.length;
    for (let i = 0; i < frames; i++) { const g = engine.group; await engine.step(); if (engine.group !== g) switches++; }
    await new Promise<void>((res) => log.end(res));
    const counts = Object.fromEntries([...engine.counts].sort((a, b) => b[1] - a[1]));
    writeFileSync(`${outDir}/${label}.json`, JSON.stringify({
      group, frames, failures: engine.failures, messages: engine.messages, counts,
      finalGroup: engine.group,
      activeLayers: engine.layers.active.map((l) => ({ crc: (l.crc >>> 0).toString(16), n: l.n })),
    }, null, 1));
    const calls = [...engine.counts.values()].reduce((a, b) => a + b, 0);
    // an error inside dofile (or any protected call) does not propagate: Lua hands it to
    // _ERRORMESSAGE and carries on, so those count as errors too
    const caught = engine.messages.filter((m) => m.kind === "_ERRORMESSAGE");
    const real = [...engine.counts.keys()].filter((k) => engine.impls.has(k)).length;
    console.log(`${label}: ignition ${afterIgnition ? "FAILED" : "ok"}; ${frames} frames; ` +
      `Lua errors ${engine.failures.length} raised + ${caught.length} caught by dofile; binding calls ${calls} over ${engine.counts.size} bindings ` +
      `(${real} with real implementations); script messages ${engine.messages.length}; ` +
      `${engine.group === group ? "no switch" : `switched groups (${switches})`}; layers active ${engine.layers.active.length}; ` +
      `log in game_files/headless/${label}.*`);
    const kinds = new Map<string, number>();
    for (const m of caught) kinds.set(`caught: ${mask(m.text)}`, (kinds.get(`caught: ${mask(m.text)}`) ?? 0) + 1);
    for (const f of engine.failures) kinds.set(`${f.where}: ${mask(f.message)}`, (kinds.get(`${f.where}: ${mask(f.message)}`) ?? 0) + 1);
    for (const [k, n] of [...kinds].slice(0, 10)) console.log(`   ${n} x ${k}`);
    return engine.failures.length === 0 && caught.length === 0;
  };

  // 2. boot
  const boot = scripts.groups().find((g) => g.toLowerCase().startsWith("startup/")) ?? "startup/e";
  if (!await runEngine("2-boot", boot, Number(opt("boot-frames", "120")))) failed = true;

  // 3. mission
  const level = opt("group", scripts.groups().find((g) => g.startsWith("sites/")) ?? "");
  if (!await runEngine("3-mission", level, Number(opt("frames", "300")))) failed = true;

  return failed ? 1 : 0;
}

process.exitCode = await main();
