// jetpack.html: a recorded jetpack session played back through the ported cluster
// (web/headless/src/jetpackSession.ts). The session is run once on load; the page then
// shows the state after the last entry at or before the playhead, on the recording's
// own clock (the world's +0xC). Nothing is interpolated: between two entries the
// cluster did not run, so the readout holds.
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { ST, CLUSTER, floatOf } from "../../headless/src/jetpackMovement.ts";
import { SessionGuest, type Session } from "../../headless/src/jetpackSession.ts";
import { servedDisc } from "./disc.ts";
import { Materials } from "../../assets/src/material.ts";
import { T } from "../../assets/src/types.ts";
import { propLods, propModel } from "../../assets/src/prop.ts";
import { propObject, TextureCache } from "./build.ts";
import { PairAnim } from "./skinanim.ts";

/** the jetpack's prop type: the character constructor 0x000520F0 fetches (0x1D9D48EC, 0x22A0C6A1) */
const JETPACK_TYPE = 0x22a0c6a1;
const PLAY_CLIP = 0x108ea0, SET_RATE = 0x4f4c0, SWITCH = 0x109cd0;
/** the channels a jetpack clip start names: 0 (the state clips) and 3 (the thrust bands) */
const PROP_CHANNELS = 4;

interface PropEvent { t: number; calls: { va: number; args: number[] }[] }

/** The jetpack model, driven by the cluster's own calls out (recorded per entry). Each
 *  call is applied as the routine it names does it, all three verified readable C:
 *  0x108EA0 looks the clip up in the prop's table and starts it with 0x000CC780
 *  (clip_start: channel time = the fifth argument x duration, rate 1, loop by the
 *  clip's flag; PairAnim.assert with force), 0x4F4C0 sets the channel's rate
 *  (channel_set_rate), 0x109CD0 sets the hidden bit (shown on 1). Before the first
 *  switch call it is hidden: the session starts with the jetpack Closed, whose Enter
 *  hides it. Not measured for a prop: the figure's 4-key rebuild lag (issue 008), so
 *  none is applied here; and the record-scale rule (+0x30 = sign of the rest scale) is
 *  measured on Crypto's records only. */
class PropView {
  readonly renderer = new THREE.WebGLRenderer({ antialias: true });
  readonly scene = new THREE.Scene();
  readonly camera = new THREE.PerspectiveCamera(40, 1, 0.01, 100);
  private readonly controls: OrbitControls;
  private applied = -Infinity;
  private ei = 0;
  private readonly host: HTMLElement;
  private readonly obj: THREE.Object3D;
  private readonly anim: PairAnim;
  private readonly events: PropEvent[];
  constructor(host: HTMLElement, obj: THREE.Object3D, anim: PairAnim, events: PropEvent[]) {
    this.host = host; this.obj = obj; this.anim = anim; this.events = events;
    host.appendChild(this.renderer.domElement);
    this.renderer.setClearColor(0x1c2026);
    (globalThis as { dahJetpack?: unknown }).dahJetpack = { obj, anim, view: this };   // for test drivers
    this.scene.add(new THREE.GridHelper(1, 10, 0x445566, 0x2a3038).rotateX(Math.PI / 2));
    this.scene.add(new THREE.AxesHelper(0.2));
    this.scene.add(obj);
    // a viewer's light, not the game's: the parts' materials are Lambert (build.ts mesh)
    this.scene.add(new THREE.HemisphereLight(0xffffff, 0x445566, 1.6));
    const sun = new THREE.DirectionalLight(0xffffff, 1.4); sun.position.set(1, -2, 3); this.scene.add(sun);
    this.camera.up.set(0, 0, 1);
    this.camera.position.set(0.9, -0.9, 0.5);
    this.controls = new OrbitControls(this.camera, this.renderer.domElement);
    this.controls.target.set(0, 0, 0.1);
    this.resize();
    addEventListener("resize", () => this.resize());
  }
  private resize() {
    const w = this.host.clientWidth, h = this.host.clientHeight;
    this.renderer.setPixelRatio(devicePixelRatio || 1);
    this.renderer.setSize(w, h);
    this.camera.aspect = w / h; this.camera.updateProjectionMatrix();
  }
  /** bring the prop to session time t: seeking back replays from the start */
  seek(t: number) {
    if (t < this.applied) { this.anim.clear(); this.obj.visible = false; this.ei = 0; this.applied = -Infinity; }
    const ev = this.events;
    while (this.ei < ev.length && ev[this.ei].t <= t) {
      const e = ev[this.ei++];
      if (this.applied > -Infinity) this.anim.update(e.t - this.applied);
      this.applied = e.t;
      for (const c of e.calls) {
        if (c.va === PLAY_CLIP) this.anim.assert(c.args[2], c.args[0], floatOf(c.args[4]), true);
        else if (c.va === SET_RATE) this.anim.setRate(c.args[1], floatOf(c.args[0]));
        else if (c.va === SWITCH) this.obj.visible = c.args[0] !== 0;
      }
    }
    if (this.applied > -Infinity && t > this.applied) { this.anim.update(t - this.applied); this.applied = t; }
    this.controls.update();
    this.renderer.render(this.scene, this.camera);
  }
}

async function jetpackView(events: PropEvent[]): Promise<PropView | string> {
  const disc = await servedDisc();
  if (!disc || !disc.groups.includes("sites/farm")) return "no disc served (DAH_DISC): the model needs sites/farm";
  const g = await disc.open("sites/farm");
  const mats = new Materials(g);
  const type = g.find(T.type, JETPACK_TYPE);
  const lod = type && propLods(g, mats.ptr, type)[0];
  const pm = lod && propModel(g, mats.ptr, lod);
  if (!pm) return "the farm has no jetpack prop type 22A0C6A1";
  const { obj, bones } = propObject(g, mats, new TextureCache(g), pm);
  obj.visible = false;
  const anim = new PairAnim(bones, new Map(pm.clips.map((c) => [c.name >>> 0, c])), { lagKeys: 0, channels: PROP_CHANNELS, startPose: true });
  return new PropView($("view3d"), obj, anim, events);
}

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
  const propEvents: PropEvent[] = [];
  for (let i = 0; i < session.entries.length; i++) {
    const e = session.entries[i];
    try {
      g.run(e);
    } catch (err) {
      $("status").textContent = `entry ${i} (${CLUSTER.get(e.r)?.name}): ${(err as Error).message}`;
      return;
    }
    const calls = g.leafCalls.filter((c) => c.va === PLAY_CLIP || c.va === SET_RATE || c.va === SWITCH);
    if (calls.length) propEvents.push({ t: e.t, calls: calls.map((c) => ({ va: c.va, args: [...c.args] })) });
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

  const view = await jetpackView(propEvents).catch((e) => String(e));
  if (typeof view === "string") $("viewnote").textContent = view;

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
    if (typeof view !== "string") view.seek(t);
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
