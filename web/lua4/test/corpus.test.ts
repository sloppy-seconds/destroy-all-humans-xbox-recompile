// Differential test: the same Lua 4.0 programs on the wasm build and on a native
// build of the same source (build/lua4wasm/lua4native, gcc, LUA_NUM_TYPE=float),
// compared byte for byte: stdout (print + "[status N]") and stderr (_ALERT).
//
// Corpora: test/corpus/*.lua (ours), and, if present, tools/lua4_native_harness's
// corpus (*.lua under it), which belongs to the VM-validation work.
//
// Possible difference: the sign of a NaN. x86 produces a negative "default NaN"
// for invalid operations, which glibc prints as "-nan". Wasm leaves the sign of an
// arithmetic NaN nondeterministic; V8 on x86 gives the hardware NaN, so today the
// outputs match (09_nan.lua), but another engine or host CPU could print "nan".
// Files in NAN_SIGN are therefore also accepted when they match up to NaN sign,
// and that case is counted separately.
import { test } from "node:test";
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createVM, LuaError } from "../src/index.ts";

const HERE = dirname(fileURLToPath(import.meta.url));
const NATIVE = join(HERE, "../../../build/lua4wasm/lua4native");
const HARNESS = join(HERE, "../../../tools/lua4_native_harness");
const NAN_SIGN = new Set(["09_nan.lua"]);

function luaFiles(dir: string): string[] {
  const out: string[] = [];
  const walk = (d: string) => {
    for (const e of readdirSync(d, { withFileTypes: true })) {
      const p = join(d, e.name);
      if (e.isDirectory()) { if (e.name !== "node_modules") walk(p); }
      else if (e.name.endsWith(".lua")) out.push(p);
    }
  };
  walk(dir);
  return out.sort();
}

function runNative(file: string): { out: string; err: string } {
  const r = spawnSync(NATIVE, [basename(file)], { cwd: dirname(file), encoding: "latin1" });
  if (r.status !== 0) throw new Error(`native runner failed on ${basename(file)}: ${r.stderr ?? r.error}`);
  return { out: r.stdout, err: r.stderr };
}

async function runWasm(file: string): Promise<{ out: string; err: string }> {
  const vm = await createVM();
  let out = "", err = "";
  vm.hooks.print = (s) => { out += s + "\n"; };
  vm.hooks.alert = (s) => { err += s; };
  let status = 0;
  try {
    vm.doBuffer(readFileSync(file), "@" + basename(file));
  } catch (e) {
    if (!(e instanceof LuaError)) throw e;
    status = e.status;
  }
  out += `[status ${status}]\n`;
  vm.close();
  return { out, err };
}

const normNan = (s: string) => s.replace(/-nan/g, "nan");

async function compare(files: string[], label: string): Promise<void> {
  let same = 0, nanOnly = 0;
  const differ: string[] = [];
  for (const f of files) {
    const n = runNative(f), w = await runWasm(f);
    if (n.out === w.out && n.err === w.err) { same++; continue; }
    if (NAN_SIGN.has(basename(f)) && normNan(n.out) === normNan(w.out) && normNan(n.err) === normNan(w.err)) {
      nanOnly++; continue;
    }
    differ.push(basename(f));
    console.log(`--- ${basename(f)} native stdout:\n${n.out}--- wasm stdout:\n${w.out}`);
    if (n.err !== w.err) console.log(`--- native stderr:\n${n.err}--- wasm stderr:\n${w.err}`);
  }
  console.log(`${label}: ${same} / ${files.length} byte-identical` +
    (nanOnly ? `, ${nanOnly} identical up to NaN sign` : "") +
    (differ.length ? `, differ: ${differ.join(" ")}` : ""));
  assert.deepEqual(differ, []);
}

const haveNative = existsSync(NATIVE);

test("own corpus: wasm == native", { skip: !haveNative && "run tools/build_lua4_wasm.sh" }, async () => {
  const files = luaFiles(join(HERE, "corpus"));
  assert.ok(files.length > 0);
  await compare(files, "own corpus");
});

test("validation corpus (tools/lua4_native_harness): wasm == native", {
  skip: (!haveNative && "run tools/build_lua4_wasm.sh") ||
        (!(existsSync(HARNESS) && statSync(HARNESS).isDirectory() && luaFiles(HARNESS).length) && "harness corpus absent"),
}, async () => {
  await compare(luaFiles(HARNESS), "validation corpus");
});
