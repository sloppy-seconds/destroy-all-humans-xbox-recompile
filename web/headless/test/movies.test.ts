import { test } from "node:test";
import assert from "node:assert/strict";
import { Movies, binkFrameCount } from "../src/systems/movies.ts";
import type { Host } from "../src/system.ts";

function setup(frames: Record<string, number>) {
  const host = { frame: 0 } as { frame: number };
  const m = new Movies(host as unknown as Host);
  m.framesOf = (p) => frames[p];
  const b = m.bindings();
  const truthy = (v: unknown[]) => v[0] !== undefined && v[0] !== null;
  return { host, b, truthy };
}

test("FullScreen fails for a movie the disc does not have, succeeds for one it has", () => {
  const { b, truthy } = setup({ "m\\a.bik": 3 });
  assert.equal(truthy(b["movie.FullScreen"](["m\\none.bik"])), false);
  assert.equal(truthy(b["movie.IsPlaying"]([])), false);
  assert.equal(truthy(b["movie.FullScreen"](["m\\a.bik"])), true);
});

test("IsPlaying is true for the movie's frame count of engine frames, its first included", () => {
  const { host, b, truthy } = setup({ "m\\a.bik": 300 });
  b["movie.FullScreen"](["m\\a.bik"]);
  let polls = 0;
  for (; truthy(b["movie.IsPlaying"]([])); host.frame++) polls++;
  assert.equal(polls, 300);           // the game's trace: 300 true, then false
});

test("FullScreen while one plays answers true and does not restart it; Stop ends it", () => {
  const { host, b, truthy } = setup({ "m\\a.bik": 10, "m\\b.bik": 50 });
  b["movie.FullScreen"](["m\\a.bik"]);
  host.frame = 5;
  assert.equal(truthy(b["movie.FullScreen"](["m\\b.bik"])), true);
  host.frame = 10;
  assert.equal(truthy(b["movie.IsPlaying"]([])), false);
  b["movie.FullScreen"](["m\\b.bik"]);
  b["movie.Stop"]([]);
  assert.equal(truthy(b["movie.IsPlaying"]([])), false);
});

test("a Bink header's frame count; anything else is not a movie", () => {
  const h = new Uint8Array(12);
  h.set([0x42, 0x49, 0x4B, 0x69]);
  new DataView(h.buffer).setUint32(8, 300, true);
  assert.equal(binkFrameCount(h), 300);
  assert.equal(binkFrameCount(new Uint8Array(12)), undefined);
});
