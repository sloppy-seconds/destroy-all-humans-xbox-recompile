// Where the player stood when the game entered a group, from a DAH_LUA_TRACE capture
// (src/dah_lua_trace.c: "G" a group switch, "P" what player.GetPos returned).
// Prints counts; writes {"pos": [x, y, z], "frame": n} (game coordinates, z up) to
// <out> for the viewer (keep it under game_files/captures/<group>/player.json). Given
// a camera capture from the same run (camera-from-capture.ts), it adds "camera": the
// game camera's eye minus that position, and "forward", its view direction: where
// the viewer's follow camera starts and how it is pitched.
//
//   DAH_LUA_TRACE=<dir>/trace.txt ... ./build/dah_recomp  (tools/routes/farm_from_title.txt)
//   node tools/player-from-trace.ts <dir>/trace.txt <nth group switch, -1 = last> <out.json> [camera.json]

import { createReadStream, readFileSync, writeFileSync } from "node:fs";
import { createInterface } from "node:readline";

const [trace, nth, out, cameraFile] = process.argv.slice(2);
if (!trace || nth === undefined || !out) throw new Error("usage: player-from-trace.ts <trace.txt> <nth switch> <out.json>");
const switches: number[] = [];
const reads: { frame: number; pos: number[] }[] = [];
for await (const line of createInterface({ input: createReadStream(trace) })) {
  const p = line.split(" ");
  if (p[0] === "G") switches.push(Number(p[1]));
  else if (p[0] === "P" && p.length === 5) reads.push({ frame: Number(p[1]), pos: p.slice(2).map(Number) });
}
const n = Number(nth);
const g = switches.at(n);
if (g === undefined) throw new Error(`no group switch ${n} (${switches.length} in the trace)`);
const next = switches[(n < 0 ? switches.length + n : n) + 1] ?? Infinity;
const mine = reads.filter((r) => r.frame >= g && r.frame < next);
if (!mine.length) throw new Error("no player.GetPos after that switch");
// the last read: the first can come before the player has settled on the ground
const at = mine[mine.length - 1];
const cam = cameraFile ? JSON.parse(readFileSync(cameraFile, "utf8")) as { eye: number[]; forward: number[] } : undefined;
writeFileSync(out, JSON.stringify({
  pos: at.pos, frame: at.frame - g, ...(cam ? { camera: cam.eye.map((v, i) => v - at.pos[i]), forward: cam.forward } : {}),
}));
const moved = mine.filter((r) => r.pos.some((v, i) => Math.abs(v - at.pos[i]) > 0.01)).length;
console.log(`${switches.length} group switches; ${mine.length} position reads after switch ${n}, ` +
  `using the last (frame +${at.frame - g}); ${moved} differ from it by over 0.01`);
