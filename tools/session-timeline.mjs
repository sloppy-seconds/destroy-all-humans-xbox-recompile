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
// timeline.json: { fps, seconds, events: [ { t, flip, caller, pair: [ch0, ch1] } ],
//   jetpack: { animator, starts: [ { t, flip, clip, channel, start } ], shown: [ [t0, t1] ] } }
//
// jetpack: the prop whose Lod is 5DC7746C (type 22A0C6A1). Its animator is this+8 of
// the P lines (0x108EA0) whose owner ([this]) is that Lod; every C line (clip_start
// 0x0CC780) on that animator is kept as the game made it - clip name, channel, f1
// (the blend-in) and the fifth argument (the start fraction); a name of 0 is a null clip, which clears
// the channel. shown: the spans of flips in which the game drew that Lod (L lines,
// 0x0F6F70); a span ends at the first flip that drew Lods but not this one.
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

const JETPACK_LOD = "5DC7746C";
const events = [];
let prev = "";
let prevFlip = -1;
let animator = null;
const starts = [];
const shown = [];
let drawFlip = -1, drewJet = false, run = null;
const endFlip = () => {
  if (drawFlip < 0) return;
  if (drewJet) { if (run && run[1] === drawFlipPrevDrawn) run[1] = drawFlip; else { run = [drawFlip, drawFlip]; shown.push(run); } }
  else run = null;
  drawFlipPrevDrawn = drawFlip;
};
let drawFlipPrevDrawn = -1;
const rl = createInterface({ input: createReadStream(`${dir}/scene.txt`) });
for await (const line of rl) {
  if (line.startsWith("P ")) {
    const w = line.split(/\s+/), o = w.indexOf("o");
    if (o > 0 && w[o + 2] === JETPACK_LOD) animator = w[w.indexOf("w") + 3];
    continue;
  }
  if (line.startsWith("C ")) {
    const w = line.split(/\s+/);
    if (w[2] !== animator) continue;
    const flip = +w[1], f1 = Buffer.from(w[6], "hex").readFloatBE(0), f2 = Buffer.from(w[7], "hex").readFloatBE(0);
    starts.push({ t: +(flip / fps).toFixed(3), flip, clip: w[4], channel: parseInt(w[5], 16), start: f2, f1 });
    continue;
  }
  if (line.startsWith("L ")) {
    const w = line.split(/\s+/), flip = +w[1];
    if (flip !== drawFlip) { endFlip(); drawFlip = flip; drewJet = false; }
    if (w[6] === JETPACK_LOD) drewJet = true;
    continue;
  }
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
endFlip();
const jetpack = animator ? {
  animator, starts,
  shown: shown.map(([a, b]) => [+(a / fps).toFixed(3), +((b + 1) / fps).toFixed(3)]),
  shownFlips: shown,
} : null;
writeFileSync(`${dir}/timeline.json`, JSON.stringify({ fps: +fps.toFixed(3), seconds, events, jetpack }));
console.log(`${dir}/timeline.json: ${events.length} pair starts over ${seconds} s (~${fps.toFixed(1)} fps)`);
if (jetpack) console.log(`  jetpack: animator ${animator}, ${starts.length} clip starts, drawn ${shown.map(([a, b]) => `${a}-${b}`).join(", ")}`);
