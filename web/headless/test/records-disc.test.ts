// The test fixtures for the character and weapon records, against the player's disc
// (skipped when game_files/ is absent): the values come from the records, not from us.
import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { openGroup } from "../../assets/src/node.ts";
import { readCharacterType, PLAYER_CHARACTER_CRC } from "../src/health.ts";
import { readWeaponType } from "../src/weapon.ts";
import { FARM_PLAYER_CHARACTER, FARM_ZAP } from "./helpers.ts";

const FARM = fileURLToPath(new URL("../../../game_files/blocks/sites/farm", import.meta.url));
const T_TYPE = 0x1d9d48ec;

function record(crc: number): { dv: DataView; at: number } {
  const g = openGroup(FARM);
  const e = g.dir.entries.find((x) => x.type >>> 0 === T_TYPE && x.name >>> 0 === crc);
  assert.ok(e, `record ${crc.toString(16)}`);
  const b = g.block(e.block);
  return { dv: new DataView(b.buffer, b.byteOffset, b.byteLength), at: e.offset };
}

test("the farm's player character record is the fixture", { skip: !existsSync(FARM) && "game_files absent" }, () => {
  const { dv, at } = record(PLAYER_CHARACTER_CRC);
  assert.deepEqual(readCharacterType(dv, at), FARM_PLAYER_CHARACTER);
});

test("the farm's first alien weapon record is the fixture", { skip: !existsSync(FARM) && "game_files absent" }, () => {
  const { dv, at } = record(0x79c3de30);
  assert.deepEqual(readWeaponType(dv, at), FARM_ZAP);
});
