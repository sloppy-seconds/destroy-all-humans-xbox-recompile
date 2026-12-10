import { test } from "node:test";
import assert from "node:assert/strict";
import { gameRig, rig } from "./helpers.ts";
import { FLT_MAX, RADAR_CAPACITY } from "../src/systems/radar.ts";
import { MISSION_DEFAULT_N, DEFAULT_LAYER } from "../src/systems/layers.ts";
import { categoryMask } from "../src/systems/sound.ts";
import { stringCrc } from "../src/crc.ts";

test("tags: membership, behaviours recorded, markers only for known tags", async () => {
  const r = await gameRig(), vm = r.vm(), t = r.engine.tags;
  const h1 = vm.newUserdata(1), h2 = vm.newUserdata(2);
  assert.equal(vm.invoke("mission.DoesTagExist", "grp")[0], undefined);
  vm.invoke("mission.AddTagMarker", "grp", "kind");
  assert.equal(t.markers.length, 0);
  assert.equal(vm.invoke("mission.AddIdToTag", "grp", h1)[0], 1);
  vm.invoke("mission.AddIdToTag", "grp", h1);
  vm.invoke("mission.AddIdToTag", "grp", h2);
  assert.equal(vm.invoke("mission.GetTagSize", "GRP")[0], 2);
  assert.equal(vm.invoke("mission.IsIdInTag", h2, "grp")[0], 1);
  assert.equal(vm.invoke("mission.RemoveIdFromTag", "grp", h2)[0], 1);
  assert.equal(vm.invoke("mission.IsIdInTag", h2, "grp")[0], undefined);
  vm.invoke("mission.SetBehavior", "grp", "beh", "p", 3, vm.newTable());
  vm.invoke("mission.SetDefaultBehavior", "grp", "beh2");
  assert.deepEqual(t.behaviors.map((b) => [b.isDefault, b.params, b.members]), [[false, ["p", 3], 1], [true, [], 1]]);
  vm.invoke("mission.AddTagMarker", "grp", "kind");
  vm.invoke("mission.AddTagMarker", "grp", "kind2");
  assert.equal(t.markers.length, 2);
  vm.invoke("mission.RemoveTagMarker", "grp");
  assert.equal(t.markers.length, 0);
});

test("layers: StartLayer defaults, refresh, stop, defined names", async () => {
  const r = await gameRig(), vm = r.vm(), l = r.engine.layers;
  vm.invoke("mission.StartLayer", "L1");
  vm.invoke("instance.StartLayer", "L2");
  vm.invoke("mission.StartLayer", "l1", 0.5);
  assert.deepEqual(l.active.map((x) => [x.crc, x.n]), [[stringCrc("L1"), 0.5], [stringCrc("L2"), 0]]);
  vm.invoke("mission.StopLayer", "L2");
  assert.equal(l.active.length, 1);
  l.define(["known"]);
  vm.invoke("mission.StartLayer", "unknown");
  vm.invoke("mission.StartLayer", "known");
  assert.equal(l.active.length, 2);
  assert.equal(l.active[1].n, MISSION_DEFAULT_N);
  l.cameraJump();
  assert.ok(l.active.every((x) => x.n === 0));
});

test("layers: a level group starts its default layer before its ignition runs", async () => {
  let seen: number[] = [];
  const r = rig({ "sites/x": () => { seen = r.engine.layers.active.map((l) => l.crc); }, "shell/y": () => {} });
  await r.engine.enter("sites/x");
  assert.deepEqual(seen, [stringCrc(DEFAULT_LAYER)]);
  assert.equal((stringCrc(DEFAULT_LAYER) >>> 0), 0x8f651465);
  assert.equal(r.engine.layers.active[0].n, MISSION_DEFAULT_N);
  await r.engine.enter("shell/y");
  assert.equal(r.engine.layers.active.length, 0);
});

test("radar: capacity 10, duplicates ignored, defaults, remove", async () => {
  const r = await gameRig(), vm = r.vm(), rad = r.engine.radar;
  vm.invoke("hud.radar.AddTag", "t0", "k");
  vm.invoke("hud.radar.AddTag", "t0", "other", 5);
  assert.deepEqual(rad.lists.tag, [{ crc: stringCrc("t0"), kind: stringCrc("k"), n: Math.fround(FLT_MAX), flag: true }]);
  for (let i = 1; i < RADAR_CAPACITY + 3; i++) vm.invoke("hud.radar.AddTag", `t${i}`, "k", 1, undefined);
  assert.equal(rad.lists.tag.length, RADAR_CAPACITY);
  assert.equal(rad.lists.tag[1].flag, false);
  vm.invoke("hud.radar.AddRegion", "r", "k");
  vm.invoke("hud.radar.AddGroup", "g", "k");
  vm.invoke("hud.radar.RemoveTag", "t0");
  assert.equal(rad.lists.tag.length, RADAR_CAPACITY - 1);
  assert.equal(rad.lists.region.length + rad.lists.group.length, 2);
  vm.invoke("hud.radar.Reset");
  assert.equal(rad.lists.region.length, 0);
});

test("sound categories: masks from names, unknown names ignored, volumes clamped", async () => {
  const r = await gameRig(), vm = r.vm(), s = r.engine.sound;
  assert.equal(categoryMask(["Default", "music", "nonsense", "Exceptions"]), 0b10010001);
  vm.invoke("sound.PauseCategory", "Music", "vo");
  assert.equal(s.paused, 0b110000);
  vm.invoke("sound.ResumeCategory", "Music");
  assert.equal(s.paused, 0b100000);
  vm.invoke("sound.StopCategory", "Effects");
  assert.deepEqual(s.stops, [0b1000000]);
  vm.invoke("sound.SetVolumeCategory", 2, "Ambience");
  vm.invoke("sound.SetVolumeModifierCategory", -1, "Cinematics");
  assert.equal(s.volume[3], 1);
  assert.equal(s.modifier[1], 0);
});
