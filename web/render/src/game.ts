// A bare page for the game itself (src/wasmGame.ts): its log, Crypto's position and
// jetpack state as text, the keyboard as its pad. The main page (index.html) runs the
// same game under the three.js scene; this one is for checks without WebGL (headless).
//
// Query: ?route=<name> (default farm_from_title) plays the front end, then the keyboard
// takes over (?keys=0: never); ?env=K=V,... more variables (e.g. DAH_POSLOG=1); ?draw=1
// keeps the CPU rasteriser; ?report=1 sends the log and a state line every 0.25 s to the
// dev server's /log (DAH_PAGE_LOG).
import { WasmGame } from "./wasmGame.ts";
import { KeyboardPad, gamepadState, mergePads } from "./pad.ts";

const q = new URLSearchParams(location.search);
const report = q.get("report") === "1";
const stateEl = document.getElementById("state")!;
const logEl = document.getElementById("log")!;
const pending: string[] = [];
const log = (s: string) => {
  logEl.textContent += s + "\n";
  if (logEl.textContent!.length > 200_000) logEl.textContent = logEl.textContent!.slice(-100_000);
  logEl.scrollTop = logEl.scrollHeight;
  if (report) pending.push(s);
};
if (report) setInterval(() => {
  if (pending.length) fetch("/log", { method: "POST", body: pending.splice(0).join("\n") });
}, 1000);

const route = q.get("route") ?? "farm_from_title";
const game = WasmGame.start(route, { keys: q.get("keys") !== "0", env: q.get("env") ?? "", draw: q.get("draw") === "1" });
if (!game) log("[PAGE] the game cannot run here: the page is not cross-origin isolated (needs HTTPS or localhost)");
else game.onLog = log;
const pad = new KeyboardPad();

let lastReport = 0;
function frame(t: number): void {
  if (game) {
    game.pad(mergePads(pad.state(), gamepadState()));
    const p = game.position();
    const jet = game.jetpack();
    const line = p ? `Crypto ${p.map((v) => v.toFixed(3)).join(" ")}${jet ? ", jetpack " + jet : ""}`
      : `Crypto: not on a level yet - the route "${route}" is playing the front end (nothing is drawn; ~90 s)`;
    stateEl.textContent = line;
    if (report && t - lastReport > 250) { lastReport = t; pending.push(`[STATE] t=${(t / 1000).toFixed(1)} ${line}`); }
  }
  requestAnimationFrame(frame);
}
requestAnimationFrame(frame);
