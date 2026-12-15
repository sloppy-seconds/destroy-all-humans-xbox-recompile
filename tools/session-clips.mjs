// Which clip pairs a recorded session requested, and when, in screenshot seconds.
//
//   node tools/session-clips.mjs <dir>            # from tools/record_session.sh
//
// Groups the trace's Q lines (pair requests from the animation state machine)
// by pair, with the requesting handler and the seconds each pair was active.
// Cross-reference with tools/session-map.mjs: a pair whose seconds coincide
// with a button window is that action's animation.
//
// Q lines are per-frame assertions of the active pair, not discrete starts —
// a held action shows a high n (a held PK pose asserted 358 times), a tapped
// action a low one. The pair starter's own starts are the N lines; filter
// those by ret 00057C32/00057C70 for the player's two channels.

import { readdirSync, createReadStream } from "node:fs";
import { createInterface } from "node:readline";
import { resolve } from "node:path";

const dir = resolve(process.argv[2] ?? "");
const route = createReadStream(`${dir}/input.txt`);
const seconds = readdirSync(`${dir}/shots`).filter((f) => f.endsWith(".png")).length;

let loops = 0;
{
  const rl = createInterface({ input: route, crlfDelay: Infinity });
  for await (const line of rl) {
    const w = line.trim().split(/\s+/);
    if (w.length) loops += +w[0] || 0;
  }
}
const fps = loops / seconds;
console.log(`${dir}: ${loops} loops, ${seconds} shots, ~${fps.toFixed(1)} fps`);

const byPair = new Map();
const rl = createInterface({ input: createReadStream(`${dir}/scene.txt`) });
rl.on("line", (line) => {
  if (!line.startsWith("Q ")) return;
  const w = line.split(/\s+/);
  const di = w.indexOf("d"), ai = w.indexOf("a");
  if (di < 0) return;
  const pair = ai > 0 ? w[di + 1] + "+" + w[ai + 1] : w[di + 1];
  let e = byPair.get(pair);
  if (!e) byPair.set(pair, (e = { callers: new Set(), flips: [] }));
  e.callers.add(w[3]);
  e.flips.push(+w[1]);
});
rl.on("close", () => {
  console.log("pair".padEnd(21) + "n".padStart(5) + "  caller".padEnd(12) + "secs");
  for (const [pair, e] of [...byPair].sort((a, b) => b[1].flips.length - a[1].flips.length)) {
    const secs = [...new Set(e.flips.map((f) => Math.round(f / fps)))].slice(0, 14).join(",");
    console.log(pair.padEnd(21) + String(e.flips.length).padStart(5) + "  " +
      [...e.callers].join(",").padEnd(12) + secs);
  }
});
