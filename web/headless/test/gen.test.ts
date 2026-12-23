import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { arity, generate, resultKinds, type Catalogue } from "../src/gen.ts";
import { BINDINGS, CONSTANTS } from "../src/bindings.generated.ts";

const JSON_PATH = fileURLToPath(new URL("../../../game_files/lua_api.json", import.meta.url));
const GENERATED = fileURLToPath(new URL("../src/bindings.generated.ts", import.meta.url));

test("result defaults and arity", () => {
  assert.deepEqual(resultKinds([0], false, []), []);
  assert.deepEqual(resultKinds([1], false, ["nil", "number"]), ["nil"]);
  assert.deepEqual(resultKinds([2], false, ["integer", "nil"]), ["integer", "integer"]);
  assert.deepEqual(resultKinds([0, 1], false, ["string"]), ["string"]);
  assert.deepEqual(resultKinds([3], false, ["boolean", "number"]), ["number", "number", "number"]);
  assert.equal(arity([{ index: 1, types: [], tests: [], optional: false }, { index: 4, types: [], tests: [], optional: true }]), 4);
});

test("generate: tables, groups, phases, constants", () => {
  const cat: Catalogue = {
    object_table: "<object>",
    bindings: [
      { table: "t.u", name: "F", func: "0x000100", crc: null, selector: null, group: null, registered_in: "0x000200",
        kind: "ok", takes_object: false, args: [{ index: 2, types: ["number"], tests: [], optional: false }], rest: [],
        returns: [1], returns_unknown: false, pushes: ["string"], phase: "state" },
      { table: "<object>", name: "G", func: "0x000300", crc: "0x12345678", selector: "name", group: "0x000400",
        registered_in: "0x000400", kind: "empty", takes_object: true, args: [], rest: ["any, passed on"],
        returns: [0], returns_unknown: false, pushes: [], phase: "game" },
    ],
    groups: [{ registered_in: "0x000400", tables: ["a", "b"], names: ["G"] }],
    constants: [{ table: "t", name: "C", value: null, phase: "game", static_value: 5 }],
  };
  const out = generate(cat);
  assert.match(out, /key: "t\.u\.F", tables: \["t\.u"\], name: "F", func: 0x000100, crc: null/);
  assert.match(out, /phase: "state", arity: 2, variadic: false, takesObject: false, kind: "ok", results: \["string"\]/);
  assert.match(out, /key: "a\.G", tables: \["a","b"\].*crc: 0x12345678, group: 0x000400.*variadic: true, takesObject: true, kind: "empty"/);
  assert.match(out, /name: "C", value: 5, computed: true/);
});

test("the committed generated file is consistent", () => {
  assert.ok(BINDINGS.length > 700);
  const keys = new Set(BINDINGS.map((b) => b.key));
  for (const k of ["task.Start", "progress.AddKey", "mission.StartObjective", "hud.radar.AddTag", "sound.PauseCategory", "uses"]) assert.ok(keys.has(k), k);
  assert.ok(BINDINGS.every((b) => b.phase === "state" || b.phase === "game"));
  assert.equal(CONSTANTS.filter((c) => c.value === null).length, 0);
});

test("the generated file is what the catalogue JSON gives", { skip: !existsSync(JSON_PATH) && "game_files/lua_api.json absent" }, () => {
  const cat = JSON.parse(readFileSync(JSON_PATH, "utf8")) as Catalogue;
  assert.equal(generate(cat), readFileSync(GENERATED, "utf8"));
});
