// Reduce a recorded session to the clip-pair timeline the render page replays.
//
//   node tools/session-timeline.mjs <dir>     # writes <dir>/timeline.json
//
// The scene trace's Q lines are the game's own pair assertions: each one is a
// handler telling the animation system to play that pair. Whether an assertion
// restarts an already-playing clip is exactly what the shot comparison measures,
// so the timeline keeps EVERY assertion (only a same-flip duplicate is dropped)
// and the page restarts the pair on each. Starts converted to seconds with the
// session's own clock (loops / shot-count, the same calibration as
// session-map.mjs).
//
// timeline.json: { fps, seconds, events: [ { t, flip, caller, pair: [ch0, ch1] } ] }
// Channel order follows the trace: d = the 14-track channel, a = the 24-track one
// (verified: every d clip has 14 tracks, every a clip 24, on the farm skin).

import { createReadStream } from "node:fs";
import { createInterface } from "node:readline";
import { readdirSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";

const dir = resolve(process.argv[2] ?? "");
const seconds = readdirSync(`${dir}/shots`).filter((f) => f.endsWith(".png")).length;

let loops = 0;
{
  const rl = createInterface({ input: createReadStream(`${dir}/input.txt`) });
  for await (const line of rl) {
    const w = line.trim().split(/\s+/);
    if (w.length) loops += +w[0] || 0;
  }
}
const fps = loops / seconds;

const events = [];
let prev = "";
let prevFlip = -1;
const rl = createInterface({ input: createReadStream(`${dir}/scene.txt`) });
for await (const line of rl) {
  if (!line.startsWith("Q ")) continue;
  const w = line.split(/\s+/);
  const di = w.indexOf("d"), ai = w.indexOf("a");
  if (di < 0 || ai < 0) continue;
  const pair = [w[di + 1], w[ai + 1]];
  const key = pair.join("+");
  const flip = +w[1];
  if (key === prev && flip === prevFlip) continue;
  prev = key; prevFlip = flip;
  events.push({ t: +(flip / fps).toFixed(3), flip, caller: w[3], pair });
}
writeFileSync(`${dir}/timeline.json`, JSON.stringify({ fps: +fps.toFixed(3), seconds, events }));
console.log(`${dir}/timeline.json: ${events.length} pair starts over ${seconds} s (~${fps.toFixed(1)} fps)`);
