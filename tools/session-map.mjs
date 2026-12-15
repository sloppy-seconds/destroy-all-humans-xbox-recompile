// Map a recorded session's button windows onto screenshot seconds.
//
//   node tools/session-map.mjs <dir>            # from tools/record_session.sh
//
// Prints total loops, the observed fps, and every button window (>= 3 loops)
// with its loop range and its second range. The clock: input.txt run-lengths
// sum to the session's loops; shot N is second N; fps = loops / seconds.
// Seconds are +-1 — the two clocks start within a frame or two of each other.

import { readFileSync, readdirSync } from "node:fs";
import { resolve } from "node:path";

const dir = resolve(process.argv[2] ?? "");
const route = readFileSync(`${dir}/input.txt`, "utf8").trim().split("\n")
  .map((l) => l.trim().split(/\s+/));
const seconds = readdirSync(`${dir}/shots`).filter((f) => f.endsWith(".png")).length;

let cum = 0;
const wins = [];
for (const w of route) {
  const start = cum; cum += +w[0];
  if (w[1] === "-") continue;
  const last = wins[wins.length - 1];
  if (last && last.btn === w[1] && last.end === start) last.end = cum;
  else wins.push({ btn: w[1], start, end: cum });
}
const fps = cum / seconds;
console.log(`${dir}: ${cum} loops, ${seconds} shots, ~${fps.toFixed(1)} fps`);
console.log("btn".padEnd(12) + "loops".padStart(13) + "  secs");
for (const w of wins) {
  if (w.end - w.start < 3) continue;
  console.log(w.btn.padEnd(12) + `${w.start}-${w.end}`.padStart(13) +
    `  ${(w.start / fps).toFixed(0)}-${(w.end / fps).toFixed(0)}`);
}
