// jetpack.html: a recorded jetpack session played back through the ported cluster
// (web/headless/src/jetpackSession.ts). The session is run once on load; the page then
// shows the state after the last entry at or before the playhead, on the recording's
// own clock (the world's +0xC). Nothing is interpolated: between two entries the
// cluster did not run, so the readout holds.
import { ST, CLUSTER } from "../../headless/src/jetpackMovement.ts";
import { SessionGuest, type Session } from "../../headless/src/jetpackSession.ts";

const $ = (id: string) => document.getElementById(id)!;
const STATE_NAME = new Map<number, string>(Object.entries(ST).map(([k, v]) => [v >>> 0, k.toLowerCase()]));
const STATE_COLOR: Record<string, string> = {
  closed: "#444", opening: "#7a6", active: "#4af", sputter: "#fa4", hit: "#f55", inactive: "#a7c", closing: "#9a6",
};

interface Sample { t: number; state: number; supply: number; band: number; clips: [number, number][]; r: number }

async function main() {
  const name = new URLSearchParams(location.search).get("session") ?? "farm_jetpack";
  const res = await fetch(`/session/${encodeURIComponent(name)}/jetpack.json`);
  if (!res.ok) { $("status").textContent = `no session "${name}": ${res.status} (make one with web/headless/tools/jetpack-session.ts)`; return; }
  const session = (await res.json()) as Session;

  // run it once; keep a sample after every entry that has the jetpack movement in memory
  const g = new SessionGuest(session);
  const samples: Sample[] = [];
  for (let i = 0; i < session.entries.length; i++) {
    const e = session.entries[i];
    try {
      g.run(e);
    } catch (err) {
      $("status").textContent = `entry ${i} (${CLUSTER.get(e.r)?.name}): ${(err as Error).message}`;
      return;
    }
    if (!g.mem.has(session.movement + 0xe4)) continue;
    const r = g.readout(session.movement);
    samples.push({ t: e.t, ...r, clips: [...g.clipsStarted], r: e.r });
  }
  if (!samples.length) { $("status").textContent = "the session never held the jetpack movement"; return; }
  const t0 = samples[0].t, t1 = samples[samples.length - 1].t;
  $("status").textContent = `${session.entries.length} calls into the jetpack cluster, ${samples.length} with the jetpack movement; clock ${t0.toFixed(1)} - ${t1.toFixed(1)} s`;

  const legend = $("legend");
  for (const [k, c] of Object.entries(STATE_COLOR)) legend.insertAdjacentHTML("beforeend", `<span><i style="background:${c}"></i>${k}</span>`);

  // the latest sample at or before t, and every clip started since the previous view
  const at = (t: number) => {
    let lo = 0, hi = samples.length - 1;
    if (t < samples[0].t) return -1;
    while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (samples[mid].t <= t) lo = mid; else hi = mid - 1; }
    return lo;
  };

  const canvas = $("plot") as HTMLCanvasElement;
  const draw = (cursor: number) => {
    const dpr = devicePixelRatio || 1, W = canvas.clientWidth, H = canvas.clientHeight;
    canvas.width = W * dpr; canvas.height = H * dpr;
    const c = canvas.getContext("2d")!;
    c.scale(dpr, dpr);
    const x = (t: number) => ((t - t0) / Math.max(1e-6, t1 - t0)) * (W - 20) + 10;
    const y = (s: number) => H - 30 - s * (H - 50);
    // the state, as a band under the plot
    for (let i = 0; i < samples.length; i++) {
      const a = x(samples[i].t), b = i + 1 < samples.length ? x(samples[i + 1].t) : W - 10;
      c.fillStyle = STATE_COLOR[STATE_NAME.get(samples[i].state) ?? ""] ?? "#888";
      c.fillRect(a, H - 22, Math.max(1, b - a), 14);
    }
    // supply
    c.strokeStyle = "#333"; c.beginPath(); c.moveTo(10, y(0)); c.lineTo(W - 10, y(0)); c.moveTo(10, y(1)); c.lineTo(W - 10, y(1)); c.stroke();
    c.strokeStyle = "#6cf"; c.beginPath();
    samples.forEach((s, i) => (i ? c.lineTo(x(s.t), y(s.supply)) : c.moveTo(x(s.t), y(s.supply))));
    c.stroke();
    c.fillStyle = "#9ab"; c.font = "11px ui-monospace, monospace";
    c.fillText("supply 1", 12, y(1) - 3); c.fillText("0", 12, y(0) - 3);
    // playhead
    c.strokeStyle = "#fff"; c.beginPath(); c.moveTo(x(cursor), 4); c.lineTo(x(cursor), H - 6); c.stroke();
  };

  let t = t0, playing = false, last = performance.now(), shown = -2;
  const pos = $("pos") as HTMLInputElement;
  const show = () => {
    pos.value = String((t - t0) / Math.max(1e-6, t1 - t0));
    $("t").textContent = `${t.toFixed(2)} s`;
    const i = at(t);
    if (i !== shown) {
      if (i >= 0) {
        const s = samples[i];
        const st = STATE_NAME.get(s.state) ?? `0x${s.state.toString(16)}`;
        $("state").textContent = st;
        ($("state") as HTMLElement).style.color = STATE_COLOR[st] ?? "";
        ($("gauge").firstElementChild as HTMLElement).style.width = `${Math.max(0, Math.min(1, s.supply)) * 100}%`;
        $("supply").textContent = s.supply.toFixed(4);
        $("band").textContent = String(s.band);
        // the clips the cluster started between the last shown sample and this one
        const from = shown >= 0 && shown < i ? shown + 1 : i;
        const clips = samples.slice(from, i + 1).flatMap((x) => x.clips);
        if (clips.length) $("clips").textContent = clips.map(([crc, ch]) => `0x${crc.toString(16).padStart(8, "0")} ch${ch}`).join(", ");
        $("call").textContent = CLUSTER.get(s.r)?.name ?? s.r.toString(16);
      }
      shown = i;
    }
    draw(t);
  };
  pos.addEventListener("input", () => { t = t0 + Number(pos.value) * (t1 - t0); shown = -2; show(); });
  $("play").addEventListener("click", () => {
    playing = !playing;
    $("play").textContent = playing ? "pause" : "play";
    if (playing && t >= t1) t = t0;
    last = performance.now();
  });
  const frame = (now: number) => {
    if (playing) {
      t = Math.min(t1, t + ((now - last) / 1000) * Number(($("speed") as HTMLSelectElement).value));
      if (t >= t1) { playing = false; $("play").textContent = "play"; }
      show();
    }
    last = now;
    requestAnimationFrame(frame);
  };
  addEventListener("resize", () => draw(t));
  show();
  requestAnimationFrame(frame);
}

void main();
