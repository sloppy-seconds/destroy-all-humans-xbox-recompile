import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { MapScriptSource, groupOf } from "../src/scripts.ts";
import { DirScriptSource } from "../src/scripts-node.ts";

const REAL = fileURLToPath(new URL("../../../game_files/scripts", import.meta.url));

test("groupOf accepts the engine's path shapes", () => {
  const known = ["shell/main", "sites/farm", "audio/e"];
  assert.equal(groupOf("blocks\\shell\\main", known), "shell/main");
  assert.equal(groupOf("SITES/Farm", known), "sites/farm");
  assert.equal(groupOf("audio/E", known), "audio/e");
  assert.equal(groupOf("nowhere", known), undefined);
});

test("DirScriptSource indexes chunks by the hash of their file name, per group", () => {
  const root = mkdtempSync(join(tmpdir(), "headless-"));
  mkdirSync(join(root, "startup", "e", "deep", "er"), { recursive: true });
  mkdirSync(join(root, "shell", "main"), { recursive: true });
  writeFileSync(join(root, "startup", "e", "deep", "er", "Ignition.luac"), Uint8Array.of(1));
  writeFileSync(join(root, "startup", "e", "x.luac"), Uint8Array.of(2));
  writeFileSync(join(root, "startup", "e", "readme.txt"), "not a chunk");
  writeFileSync(join(root, "shell", "main", "ignition.luac"), Uint8Array.of(3));
  const s = new DirScriptSource(root);
  assert.deepEqual(s.groups(), ["shell/main", "startup/e"]);
  assert.deepEqual(Uint8Array.from(s.find("startup/e", "ignition")!), Uint8Array.of(1));
  assert.deepEqual(Uint8Array.from(s.find("shell/main", "IGNITION")!), Uint8Array.of(3));
  assert.equal(s.find("shell/main", "x"), undefined);
  assert.equal(s.all("startup/e").length, 2);
  assert.equal(s.count(), 3);
  assert.equal(s.collisions, 0);
  const m = new MapScriptSource().add("g", "A", Uint8Array.of(9));
  assert.deepEqual(m.find("g", "a"), Uint8Array.of(9));
});

test("the player's extracted scripts: every group has an ignition, names are unique", { skip: !existsSync(REAL) && "game_files/scripts absent" }, () => {
  const s = new DirScriptSource(REAL);
  console.log(`scripts: ${s.count()} chunks in ${s.groups().length} groups, ${s.collisions} name collisions`);
  assert.equal(s.count(), 1661);
  assert.equal(s.collisions, 0);
  assert.ok(s.groups().every((g) => s.find(g, "ignition") !== undefined));
});
