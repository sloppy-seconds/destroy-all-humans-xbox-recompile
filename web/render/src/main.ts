// A viewer for what web/assets decodes: a level (terrain and meshes at their
// placement entries, meshes textured by the material rules), its meshes and terrain
// pieces one at a time, and its textures. See docs/formats/assets.md for what is
// checked against the game and what is not.

import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { type Disc, servedDisc, pickedDisc } from "./disc.ts";
import { playMovie } from "./movie.ts";
import { clips, samplePos, sampleRot, type Clip } from "../../assets/src/anim.ts";
import { objects, lodTop, modelParts } from "../../assets/src/objects.ts";
import { layers } from "../../assets/src/layers.ts";
import { startEngine, type PageEngine } from "./engine.ts";
import { HudOverlay, type RadarView } from "./hud.ts";
import { Hud3D } from "./hud3d.ts";
import { StringTable } from "../../assets/src/strings.ts";
import { readRegions } from "../../assets/src/regions.ts";
import { GameAudio, type Playing } from "./audio.ts";
import type { CallRecord } from "../../headless/src/engine.ts";
import { readCinematic, shotAt, sampleScalar, EV_SET_ANIM, EV_HIDE, EV_UNHIDE, type Cinematic, type CinTrack } from "../../assets/src/cinematic.ts";
import { Pointers } from "../../assets/src/reloc.ts";
import { stringCrc } from "../../headless/src/crc.ts";
import { KeyboardPad, gamepadState, gamepadName, mergePads } from "./pad.ts";
import { WasmGame } from "./wasmGame.ts";
import { StandInPlayer, type PlayerStart } from "./player.ts";
import { PairAnim, figureBones } from "./skinanim.ts";
import { Locomotion, readLocomotionType } from "../../headless/src/locomotion.ts";
import { SessionClock, loadSession, type SessionEvent } from "./session.ts";
import { SessionJetpack } from "./sessionJetpack.ts";
import { terrainPiece, mesh, texture, TextureCache, instanced, skinned, waterSurface, modelObject } from "./build.ts";
import { Materials } from "../../assets/src/material.ts";
import type { Group } from "../../assets/src/group.ts";
import { T } from "../../assets/src/types.ts";
import { textureSlots, pixelFormat } from "../../assets/src/texture.ts";
import { placements, water } from "../../assets/src/world.ts";
import type { Entry } from "../../assets/src/dir.ts";
import { readThoughts } from "../../assets/src/thoughts.ts";
import { LockView, typeInfo, readLockConfigs, typeRecord } from "./lock.ts";
import { readCharacterType, PLAYER_CHARACTER_CRC, type CharacterType } from "../../headless/src/health.ts";

/** the player's character record in the group (0x083910 builds it from this name) */
function playerCharacterOf(g: Parameters<typeof typeRecord>[0]): CharacterType | undefined {
  const r = typeRecord(g, PLAYER_CHARACTER_CRC);
  return r ? readCharacterType(r.dv, r.at) : undefined;
}

const $ = <E extends HTMLElement>(id: string) => document.getElementById(id) as E;
const status = (s: string) => ($("status").textContent = s);

// the panel folds down to its title line; remembered across visits
function fold(folded: boolean) {
  $("uibody").style.display = folded ? "none" : "";
  $("fold").innerHTML = folded ? "+" : "&minus;";
  localStorage.setItem("dah-render-folded", folded ? "1" : "");
}
$("fold").addEventListener("click", () => fold($("uibody").style.display !== "none"));
fold(localStorage.getItem("dah-render-folded") === "1");

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(devicePixelRatio);
renderer.setSize(innerWidth, innerHeight);
renderer.domElement.className = "three";
document.body.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x202830);
scene.add(new THREE.HemisphereLight(0xddeeff, 0x332211, 1.2));
const sun = new THREE.DirectionalLight(0xffffff, 1.5);
sun.position.set(1, 2, 1);
scene.add(sun);
const camera = new THREE.PerspectiveCamera(55, innerWidth / innerHeight, 0.1, 20000);
camera.position.set(0, 200, 300);
const controls = new OrbitControls(camera, renderer.domElement);
// the game is z up; three is y up
const world = new THREE.Group();
world.rotation.x = -Math.PI / 2;
scene.add(world);

// ?match=<shot>: the game's camera and frame from a capture (web/assets/tools/
// camera-from-capture.ts, served from the disc folder's captures/<group>/), the
// view sized to the game's 4:3 with the game's image over it
const matchName = new URLSearchParams(location.search).get("match");
let matching = false;
// the HUD and menus from the engine's display tree (src/hud.ts)
let hud: HudOverlay | null = null;
/** the HUD's models (src/hud3d.ts), under the 2D layer */
let hud3d: Hud3D | null = null;
const hudOn = () => ($("hudon") as HTMLInputElement).checked;
$("hudframes").addEventListener("change", () => { if (hud) hud.frames = ($("hudframes") as HTMLInputElement).checked; });
function layout() {
  if (!matching) {
    camera.aspect = innerWidth / innerHeight;
    renderer.setSize(innerWidth, innerHeight);
    renderer.domElement.style.position = "";
  } else {
    const side = ($("side") as HTMLInputElement).checked;
    const aw = side ? innerWidth / 2 : innerWidth;
    const w = Math.min(aw, innerHeight * 4 / 3), h = w * 3 / 4;
    const left = side ? aw - w : (innerWidth - w) / 2, top = (innerHeight - h) / 2;
    camera.aspect = 4 / 3;
    renderer.setSize(w, h);
    Object.assign(renderer.domElement.style, { position: "absolute", left: `${left}px`, top: `${top}px` });
    const img = $("gameshot") as HTMLImageElement;
    Object.assign(img.style, { left: `${side ? aw : left}px`, top: `${top}px`, width: `${w}px`, height: `${h}px`,
      opacity: side ? "1" : String(Number(($("mix") as HTMLInputElement).value) / 100) });
  }
  camera.updateProjectionMatrix();
  hud?.place(renderer.domElement.getBoundingClientRect());
  if (hud && hud3d) hud3d.place(hud.canvas.style, renderer.domElement.getBoundingClientRect());
}
addEventListener("resize", layout);

async function applyMatch(path: string): Promise<boolean> {
  if (!matchName) return false;
  const base = `/disc/captures/${path}/`;
  const cam = await fetch(base + matchName + ".json").then((r) => (r.ok ? r.json() : null)).catch(() => null);
  if (!cam) { status(`no capture ${base}${matchName}.json`); return false; }
  const g2t = (v: number[]) => new THREE.Vector3(v[0], v[2], -v[1]);  // world rotated -90 deg about x
  camera.position.copy(g2t(cam.eye));
  camera.up.copy(g2t(cam.up));
  camera.lookAt(g2t(cam.eye.map((x: number, i: number) => x + cam.forward[i])));
  camera.fov = 2 * Math.atan(1 / cam.fy) * 180 / Math.PI;
  camera.near = 0.1; camera.far = 5000;
  controls.enabled = false;
  matching = true;
  ($("gameshot") as HTMLImageElement).src = base + cam.image;
  $("matchui").style.display = "block";
  layout();
  return true;
}
for (const id of ["mix", "side"]) $(id).addEventListener("input", layout);
// skins playing a clip: each frame, every track sets its bone's local transform
const animators: { bones: Map<number, THREE.Bone>; clip: Clip; phase: number }[] = [];
const fixedT = Number(new URLSearchParams(location.search).get("t") ?? NaN);
const clock = new THREE.Clock();
// The level's mission runs in the headless engine (on unless ?engine=0); its started
// layers drive the layer switches
const useEngine = new URLSearchParams(location.search).get("engine") !== "0";
// ?wasm=1: the game itself, compiled to wasm, runs under this page (src/wasmGame.ts),
// playing its front end by the route farm_from_title; once it has Crypto on the level
// the figure is where the game puts him. An experiment: the game is played on its own
// page (game.html, the site's root), this page is the reconstruction viewer.
const wasmGame = useEngine && new URLSearchParams(location.search).get("wasm") === "1" ? WasmGame.start("farm_from_title", { draw: "0" }) : null;
let pageEngine: PageEngine | null = null;
const keyboardPad = useEngine ? new KeyboardPad() : null;
// ?session=<name>: replay a recorded live session's clip timeline on the player
// figure (docs/recording-a-session.md). The figure comes from loading the level
// the session was played in, with its player start, as usual.
const sessionName = new URLSearchParams(location.search).get("session");
let sessionClock: SessionClock | null = null;
let sessionT0 = 0;
let sessionEvent: SessionEvent | null = null;
let sessionShot = -1;
/** the jetpack on the figure, replayed from the session's own clip starts (sessionJetpack.ts) */
let sessionJet: SessionJetpack | null = null;
let sessionJetNote = "";
if (sessionName) {
  void loadSession(sessionName).then((tl) => {
    sessionClock = new SessionClock(tl);
    sessionT0 = tick.elapsedTime;
    $("sessionui").style.display = "block";
    ($("shotcmp") as HTMLImageElement).style.display = "block";
    $("sessionname").textContent = sessionName;
    ($("sessionpos") as HTMLInputElement).max = String(tl.seconds);
    ($("sessionpos") as HTMLInputElement).addEventListener("input", () => {
      sessionT0 = tick.elapsedTime - Number(($("sessionpos") as HTMLInputElement).value);
    });
    status(`session ${sessionName}: ${tl.events.length} pair assertions over ${tl.seconds} s (~${tl.fps} fps); load the level it was played in`);
  }).catch((e) => status(String(e)));
}
/** advance the session clock, restart pairs as the game asserted them, swap the shot */
function driveSession(dt: number): void {
  const tl = sessionClock!.tl;
  const t = Math.min(tick.elapsedTime - sessionT0, tl.seconds);
  ($("sessionpos") as HTMLInputElement).value = String(t);
  const ev = sessionClock!.at(t);
  if (ev !== sessionEvent) {
    sessionEvent = ev;
    if (ev) playerAnim!.play([parseInt(ev.pair[0], 16), parseInt(ev.pair[1], 16)]);
  }
  playerAnim!.update(dt);
  sessionJet?.seek(t);
  const n = Math.max(1, Math.min(Math.round(t), tl.seconds));
  if (n !== sessionShot) {
    sessionShot = n;
    ($("shotcmp") as HTMLImageElement).src = `/session/${encodeURIComponent(sessionName!)}/shots/shot${n}.png`;
  }
  $("sessionstate").textContent = ev
    ? `t=${t.toFixed(1)}s  ${ev.pair.join("+")} @${ev.caller}  phase ${(t - ev.t).toFixed(2)}s`
    : `t=${t.toFixed(1)}s  before the first pair`;
  if (sessionJetNote) $("sessionstate").textContent += `  (jetpack: ${sessionJetNote})`;
}
// the stand-in player (src/player.ts) and the terrain it stands on
let standIn: StandInPlayer | null = null;
/** the player's two-channel clip player, and the body phase it last saw */
let playerAnim: PairAnim | null = null;
let playerPhase: string | null = null;
/** the standing / locomotion states and their speed band (../../headless/src/locomotion.ts,
 * from locomotion_drive 0x00056DC0 and the type record's band table) */
let playerLoco: Locomotion | null = null;
/** which ground state the figure is in: "stand" (state 0x14, the idle pair) or "loco"
 * (state 0x1E, the speed band's pair) */
let groundPair: "stand" | "loco" | null = null;
const prevPad: boolean[] = [];
/** the lock (LT) and the mind read (LT+A): src/lock.ts */
let lockView: LockView | null = null;
let terrainObjs: THREE.Object3D[] = [];
const following = () => !!standIn && !matching && ($("follow") as HTMLInputElement).checked;
$("follow").addEventListener("change", () => { controls.enabled = !following(); });
let layerRows = new Map<number, { box: HTMLInputElement; apply: () => void }>();
let shownLayers = "";
function syncEngine(seconds: number) {
  if (!pageEngine) return;
  void pageEngine.advance(seconds).then(() => {
    const e = pageEngine!.engine;
    const on = new Set(e.layers.active.map((l) => l.crc >>> 0));
    const key = [...on].join(",");
    if (key !== shownLayers) {
      shownLayers = key;
      for (const [crc, r] of layerRows) { r.box.checked = on.has(crc >>> 0); r.apply(); }
    }
    const st = document.getElementById("enginestate");
    if (st) {
      const d = e.input.devices[0];
      const held = d.buttons.flatMap((b, i) => (b.pressed ? [i] : []));
      st.textContent = `${wasmLine()}\n` + `engine frame ${e.frame}, ${on.size} layer(s) started, ` +
        `Lua errors ${e.failures.length}\n${objectiveLine(e)}\n` +
        `anim: ${playerAnim ? (playerAnim.busy ? "playing " + playerAnim.last.map((x) => (x ?? 0).toString(16).toUpperCase()).join("+") : "holding") : "NONE"} ` +
        `phase ${playerPhase ?? "-"} ` + (playerLoco ? `speed ${playerLoco.speed.toFixed(2)} ${playerLoco.moving ? "band " + playerLoco.state.band : "standing"} ` : "") +
        `move ${Math.hypot(e.player.move.forward, e.player.move.turn).toFixed(2)}\n` +
        `pad 1: keys ${keyboardPad?.describe()}, controller ${gamepadName()}; engine reads axes ` +
        d.axes.map((v) => v.toFixed(2)).join(" ") + `, buttons ${held.length ? held.join(" ") : "none"}` +
        (lockView ? `\nlock (LT, A to read a mind): ${lockView.describe()}${e.gui.inGameplay() ? "" : " (no control: a popup or loading)"}` : "");
    }
  });
}
// ?report=1: the game's line to the dev server's /log once a second (DAH_PAGE_LOG), for
// headless checks
if (new URLSearchParams(location.search).get("report") === "1")
  setInterval(() => void fetch("/log", { method: "POST", body: `[MAIN] t=${(performance.now() / 1000).toFixed(1)} ` +
    `${wasmLine()} | stand-in ${standIn ? [standIn.pos.x, standIn.pos.y, standIn.pos.z].map((v) => v.toFixed(2)).join(" ") + " " + standIn.body.phase : "none"}` }), 1000);
/** what the wasm game is doing, for the panel */
function wasmLine(): string {
  if (!wasmGame) return "the game itself: not under this page (?wasm=1); it is played at /";
  const p = wasmGame.position();
  if (!p) return "the game: playing the front end by itself (nothing drawn, ~90 s); the stand-in moves until then";
  const jet = wasmGame.jetpack();
  return `the game: Crypto at ${p.map((v) => v.toFixed(2)).join(" ")}${jet ? ", jetpack " + jet : ""} (the figure follows him)`;
}
/** the active mission's objectives by state (no names: they come from the scripts) */
function objectiveLine(e: PageEngine["engine"]): string {
  const m = e.missions.active;
  if (!m) return "no mission active";
  const n = [0, 0, 0, 0];
  for (const o of m.objectives) n[o.state]++;
  return `mission objectives: ${n[1]} active, ${n[2]} done, ${n[3]} failed, ${n[0]} not started`;
}
// for test drivers: put the stand-in at a game position
(globalThis as { dahTeleport?: unknown }).dahTeleport = (x: number, y: number, z: number) => { standIn?.teleport(x, y, z); };
// for test drivers: the live figure's bone state, for probing whether clips move it
(globalThis as { dahFigureProbe?: unknown }).dahFigureProbe = () => {
  if (!standIn || !playerAnim) return null;
  const bones = figureBones(standIn.figureRoot);
  const sig: number[] = [];
  bones.forEach((b) => sig.push(b.position.x, b.position.y, b.position.z));
  const meshes: { visible: boolean; parentVisible: boolean }[] = [];
  standIn.figureRoot.traverse((x) => { if (x instanceof THREE.SkinnedMesh) meshes.push({ visible: x.visible, parentVisible: standIn!.figureRoot.visible }); });
  return {
    bones: bones.size, sig,
    busy: playerAnim.busy, last: playerAnim.last.map((x) => (x ?? 0).toString(16)),
    meshes: meshes.length, meshVisible: meshes[0]?.visible ?? null, figureRootVisible: standIn.figureRoot.visible,
    figureRootParent: standIn.figureRoot.parent?.type ?? null,
    animFrames, following: following(),
    body: { phase: standIn.body.phase, z: standIn.body.z },
  };
};
let animFrames = 0;
(globalThis as { dahHudProbe?: unknown }).dahHudProbe = () => {
  const d = pageEngine?.engine.display;
  if (!d || !d.root) return { display: !!d };
  const kids = d.root.children.map((c) => ({ name: c.name, type: c.type, active: c.active, kids: c.children.length }));
  const counts: Record<string, number> = {};
  for (const o of d.visible()) counts[o.type] = (counts[o.type] ?? 0) + 1;
  return { display: true, active: d.visible().length, counts, kids,
    cin: pageEngine?.engine.cin.playing?.name ?? null,
    moveReq: pageEngine?.engine.player.moveRequested ?? null };
};
const tick = new THREE.Clock();
let prevStart = false;
renderer.setAnimationLoop(() => {
  const dt = Math.min(tick.getDelta(), 0.1);
  // the same pad the page's engine reads, into the game (it polls it each frame)
  if (wasmGame && keyboardPad) wasmGame.pad(mergePads(keyboardPad.state(), gamepadState()));
  syncEngine(dt);
  // START skips a playing cinematic, as the game lets the player skip intros. The
  // system's own end check fires the handler's Finished, so the scripts continue
  // normally from there. Without this the page sits through every cinematic: the
  // farm intro runs ~1 min with the stand-in hidden and input gated, which reads
  // to a player as a frozen character that ignores the pad.
  const eng = pageEngine?.engine;
  const startNow = !!eng?.input.devices[0]?.buttons[4]?.pressed;
  if (eng?.cin.playing && startNow && !prevStart) eng.cin.playing.started = -1e9;
  prevStart = startNow;
  const inCinematic = playCinematic();
  if (sessionClock && playerAnim && !inCinematic) driveSession(dt);
  if (standIn && pageEngine && following() && !inCinematic) {
    const pad = pageEngine.engine.input.devices[0];
    const pl = pageEngine.engine.player;
    standIn.body.health = pl.health;
    // the stand-in moves on the scripts' request, not on the pad: A reaches the jump
    // only through the GUI input tree, so a menu or the alien mode (which takes the
    // Game access) stops it, as in the game. The camera stays on the pad: it is the
    // page's rig, not the game's.
    const gamePos = wasmGame?.position();
    if (gamePos) standIn.follow(dt, [pad.axes[2] ?? 0, pad.axes[3] ?? 0], pl.move, gamePos, wasmGame!.jetpack());
    else standIn.update(dt, [pad.axes[2] ?? 0, pad.axes[3] ?? 0], pl.move, pl.move.up > 0,
      pl.jetPackEnable, pl.jumpRequests > 0);
    pl.jumpRequests = 0;
    // The figure's clips follow the body's phase transitions, because those are the
    // events the trace shows clips starting on. "air" is also entered by walking off a
    // ledge, and the route that produced the table never walked, so the jump pair plays
    // for both: that distinction is unobserved, not settled.
    if (playerAnim && !sessionClock) {
      const ph = standIn.body.phase;
      if (ph !== playerPhase) {
        if (ph === "thrust") playerAnim.play(PLAYER_PAIRS.jetpack);
        else if (ph === "air") playerAnim.play(PLAYER_PAIRS.jump);
        else if (ph === "ground" && playerPhase !== null) playerAnim.play(PLAYER_PAIRS.idle, 0, true);
        playerPhase = ph;
      }
      // the ability buttons, as the live session bound them: RT fires, and A, Y, B
      // act while locked (LT). The game re-asserts a held ability's pair every second
      // or so; the page plays it on the press edge and holds the final pose.
      const bt = pad.buttons;
      if (bt[15].pressed && !prevPad[15]) playerAnim.play(PLAYER_PAIRS.zapFire);
      if (bt[14].pressed) {
        if (bt[0].pressed && !prevPad[0]) playerAnim.play(PLAYER_PAIRS.mindRead);
        if (bt[3].pressed && !prevPad[3]) playerAnim.play(PLAYER_PAIRS.pkHold);
        if (bt[1].pressed && !prevPad[1]) playerAnim.play(PLAYER_PAIRS.pkThrow);
      }
      for (let i = 0; i < bt.length; i++) prevPad[i] = bt[i].pressed;
      // On the ground the game is in one of two animation states: standing (0x14),
      // which loops the idle pair, or locomotion (0x1E), which every frame picks a
      // walk / jog / run pair by the smoothed horizontal speed and plays it at
      // speed / the band's natural speed (locomotion_drive 0x00056DC0). The speed and
      // the edges between the two are the game's (headless/src/locomotion.ts); the
      // horizontal speed is the body's. A one-shot (jump, zap, PK) plays out first.
      playerLoco?.update(dt, Math.hypot(standIn.body.vx, standIn.body.vy), ph === "ground");
      if (ph === "ground" && !playerAnim.oneShot) {
        if (playerLoco?.drive(playerAnim)) {
          groundPair = "loco";
        } else if (groundPair !== "stand" || !playerAnim.busy) {
          groundPair = "stand";
          playerAnim.play(PLAYER_PAIRS.idle, 0, true);
        }
      }
      playerAnim.update(dt);
      animFrames++;
    }
    pageEngine.engine.player.pos = [standIn.pos.x, standIn.pos.y, standIn.pos.z];
    standIn.aim(camera);
    lockView?.update({ pos: [standIn.pos.x, standIn.pos.y, standIn.pos.z], facing: standIn.facingYaw, height: standIn.heightOverGround() },
      camera, pad, tick.elapsedTime,
      renderer.domElement.clientWidth, renderer.domElement.clientHeight, pageEngine.engine.gui.inGameplay());
  } else if (lockView) lockView.group.visible = false;
  if (pageEngine && !(standIn && following() && !inCinematic)) pageEngine.engine.player.jumpRequests = 0;
  if (lockView && standIn && pageEngine && following() && !inCinematic) lockView.group.visible = true;
  const t = Number.isNaN(fixedT) ? clock.getElapsedTime() : fixedT;
  for (const a of animators) {
    const f = ((t + a.phase) % a.clip.duration) * 60;
    for (const tr of a.clip.tracks) {
      const b = a.bones.get(tr.node);
      if (!b) continue;
      if (tr.pos.length) b.position.fromArray(samplePos(tr.pos, f));
      if (tr.rot.length) b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
    }
  }
  if (!matching && !following()) controls.update();
  renderer.render(scene, camera);
  hud3d?.draw(hudOn() ? pageEngine?.engine.display : undefined);
  if (hud) hud.radarView = radarView();
  hud?.draw(hudOn() ? pageEngine?.engine.display : undefined);
  hud?.effects(hudOn() ? pageEngine?.engine.display : undefined, renderer.domElement);
});

// The in-engine cinematics (src/../assets/src/cinematic.ts): while the engine plays
// one, the camera follows its shots, and each of its other tracks shows its model on
// its keyed path, playing the clips its SetAnim events name and hidden by its Hide
// events; the player character is the stand-in. Timed from the engine's clock, at 60
// key frames a second from the cinematic's start.
const cinematics = new Map<string, Cinematic | null>();
let cinPointers: Pointers | null = null;
const cinMarkers = new THREE.Group();   // in `world`: game coordinates
world.add(cinMarkers);
/** what the level's objects were built from, for the cinematic's models */
let cinAssets: { g: Group; mats: Materials; tex: TextureCache } | null = null;
/** the player character's skin, which this viewer does not draw: the one skin the
 *  game animated in play on the farm with no placed object behind it (the farm
 *  capture's clips, captures/sites/farm.clips.json); a cinematic track using it gets
 *  the stand-in instead */
const PLAYER_SKIN = 0xadae0249;
/**
 * The clip pairs the game starts on the player's skin, and what each one was doing.
 * Every entry is a channel-0 / channel-1 pair observed in a DAH_SCENE_TRACE capture,
 * labelled against the input windows that caused it: the farm_jetpack route for jump,
 * and the 2026-12-15 live session (docs/recording-a-session.md) for the rest, where
 * button windows and screenshots agree. Names are CRCs and there is no reverse table,
 * so these are labels from timing, not names.
 *
 * Walking, jogging and running are not here: those pairs are not labels but data, the
 * speed-band table in the character's type record (+0x2E8), which locomotion_drive
 * (0x00056DC0) reads - see ../../headless/src/locomotion.ts.
 */
const PLAYER_PAIRS = {
  /** 0.60 s - inside all four A taps in the route, 4/4 */
  jump: [0xd04c2ffa, 0x4c0d4d2a],  /** the jetpack holds of the live session */
  jetpack: [0x400c7b2d, 0xdc4d19fd],
  /** 0.73 s - standing (state 0x14, via 0x536B0): at spawn, after each fall, and
   * whenever the smoothed speed is below the locomotion edge */
  idle: [0xf4d96406, 0x689806d6],
  /** the aim/mind-read layer: asserted across the mind-read window with the arms
   * out; the live session shows it is NOT locomotion (that was a replay artifact) */
  aimLayer: [0xa653fe1b, 0x3a129ccb],
  /** 1.67 s - RT; fires at trigger cadence while held */
  zapFire: [0xc5351961, 0xda80672e],
  /** 1.07 s - A while locked (LT); re-asserted while the read runs */
  mindRead: [0x26c57b6a, 0xba8419ba],
  /** 0.87 s - Y while locked; held, re-asserted ~every 2 s */
  pkHold: [0x5aa229d5, 0xc6e34b05],
  /** the throw: B while locked */
  pkThrow: [0xb7ab4c1f, 0x2bea2ecf],
} as const;
interface CinActor { track: CinTrack; obj: THREE.Object3D; bones: Map<number, THREE.Bone>; clips: Clip[] }
const cinBuilt = new Map<Cinematic, CinActor[]>();
/** one object per track that has a path: its model (mesh, model or skin, as the
 *  level's placed objects are built), the stand-in for the player character's skin,
 *  a grey marker when the model is missing */
function cinActors(c: Cinematic): CinActor[] {
  const have = cinBuilt.get(c);
  if (have) return have;
  const shotTracks = new Set(c.shots.map((s) => s.track));
  const out: CinActor[] = [];
  for (const k of c.tracks) {
    if (shotTracks.has(k) || !k.pos.length) continue;
    let obj: THREE.Object3D | null = null, clipList: Clip[] = [];
    const A = cinAssets;
    const top = A && k.lod ? lodTop(A.g, A.mats.ptr, k.lod) : undefined;
    if (A && top) {
      if (top.type === T.skin) {
        // including the player's own skin: it is a skin like any other, and cinematics
        // have the game's own track rotation, so no stand-in figure is needed here
        obj = skinned(A.g, top, A.mats, A.tex)?.obj ?? null; clipList = clips(A.g, A.mats.ptr, top);
      }
      else if (top.type === T.mesh) obj = mesh(A.g, top, A.mats, A.tex);
      else if (top.type === T.model) {
        const grp = new THREE.Group();
        for (const part of modelParts(A.g, A.mats.ptr, top)) {
          const o = mesh(A.g, part.mesh, A.mats, A.tex);
          if (!o) continue;
          o.matrixAutoUpdate = false;
          o.matrix.set(...(part.pose as [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number]));
          grp.add(o);
        }
        obj = grp.children.length ? grp : null;
      }
    }
    if (!obj) {
      const m = new THREE.Mesh(new THREE.CapsuleGeometry(0.25, 0.8, 4, 8), new THREE.MeshStandardMaterial({ color: 0xa0aec0, roughness: 0.7 }));
      m.geometry.rotateX(Math.PI / 2); m.geometry.translate(0, 0, 0.65);
      obj = m;
    }
    const bones = new Map<number, THREE.Bone>();
    obj.traverse((x) => { if ((x as THREE.Bone).isBone && x.name.startsWith("n")) bones.set(parseInt(x.name.slice(1), 16), x as THREE.Bone); });
    cinMarkers.add(obj);
    out.push({ track: k, obj, bones, clips: clipList });
  }
  cinBuilt.set(c, out);
  return out;
}
function cinematicNamed(name: string): Cinematic | undefined {
  if (!group) return undefined;
  if (!cinematics.has(name)) {
    let c: Cinematic | null = null;
    try { c = readCinematic(group, (cinPointers ??= new Pointers(group)), stringCrc(name) >>> 0) ?? null; } catch { c = null; }
    cinematics.set(name, c);
  }
  return cinematics.get(name) ?? undefined;
}
const gv = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);   // game -> viewer
/** drive the camera and markers from the playing cinematic; false when none plays */
/** the cinematic whose sound events have been played up to `cinSoundFrame` */
let cinSoundsOf: unknown = null, cinSoundFrame = -1;
function playCinematic(): boolean {
  const e = pageEngine?.engine;
  const p = e?.cin.playing;
  const c = p ? cinematicNamed(p.name) : undefined;
  if (!e || !p || !c || !c.shots.length || matching || !following()) {
    if (cinMarkers.visible) { cinMarkers.visible = false; camera.fov = 55; camera.updateProjectionMatrix(); }
    if (standIn) standIn.visible = true;
    return false;
  }
  const t = e.time - p.started, frame = t * 60;
  // its sound events, each once, as the frames pass them
  if (cinSoundsOf !== p) { cinSoundsOf = p; cinSoundFrame = -1; }
  if (audio) for (const s of c.sounds) if (s.frame > cinSoundFrame && s.frame <= frame) audio.play(s.cue);
  cinSoundFrame = frame;
  const shot = shotAt(c, frame);
  const cam = shot?.track;
  if (cam && cam.pos.length && cam.rot.length) {
    const [x, y, z] = samplePos(cam.pos, frame);
    const q = new THREE.Quaternion(...(sampleRot(cam.rot, frame) as [number, number, number, number])).normalize();
    const fw = new THREE.Vector3(0, 1, 0).applyQuaternion(q);
    const up = new THREE.Vector3(0, 0, 1).applyAxisAngle(new THREE.Vector3(0, 1, 0), sampleScalar(shot.roll, frame) ?? 0).applyQuaternion(q);
    camera.position.copy(gv(x, y, z));
    camera.up.copy(gv(up.x, up.y, up.z));
    camera.lookAt(gv(x + fw.x, y + fw.y, z + fw.z));
    // the shot's field of view, taken as vertical (which axis it spans is not read)
    const fov = sampleScalar(shot.fov, frame);
    const deg = fov ? (fov * 180) / Math.PI : 55;
    if (camera.fov !== deg) { camera.fov = deg; camera.updateProjectionMatrix(); }
  }
  const actors = cinActors(c);
  for (const a of actors) {
    const k = a.track;
    let shown = true;
    for (const ev of k.events) if (ev.frame <= frame && (ev.kind === EV_HIDE || ev.kind === EV_UNHIDE)) shown = ev.kind === EV_UNHIDE;
    a.obj.visible = shown;
    if (!shown) continue;
    const [x, y, z] = samplePos(k.pos, frame);
    a.obj.position.set(x, y, z);
    if (k.rot.length) a.obj.quaternion.set(...(sampleRot(k.rot, frame) as [number, number, number, number])).normalize();
    // the clip of the latest SetAnim, from its event's frame, looping
    let anim: { frame: number; value: number } | undefined;
    for (const ev of k.events) if (ev.kind === EV_SET_ANIM && ev.frame <= frame) anim = ev;
    const clip = anim && a.clips.find((cl) => cl.name >>> 0 === anim!.value);
    if (clip && a.bones.size) {
      const f = (frame - anim!.frame) % Math.max(1, clip.duration * 60);
      for (const tr of clip.tracks) {
        const b = a.bones.get(tr.node);
        if (!b) continue;
        if (tr.pos.length) b.position.fromArray(samplePos(tr.pos, f));
        if (tr.rot.length) b.quaternion.fromArray(sampleRot(tr.rot, f)).normalize();
      }
    }
  }
  cinMarkers.visible = true;
  if (standIn) standIn.visible = false;
  return true;
}

let disc: Disc | null = null;
/** the disc's sounds (src/audio.ts), once the disc is open */
let audio: GameAudio | null = null;
/** what the level's scripts started that runs until stopped: ambient loops, the
 *  music one-shot; stopped when the level changes */
let levelSounds: Playing[] = [];
let musicOneShot: Playing | null = null;
/** the scripts' sound calls, as the engine logs them (src/engine.ts onCall). A name is
 *  a cue's name; its CRC finds the cue. Played without position. */
function soundCall(r: CallRecord): void {
  if (!audio) return;
  const name = typeof r.args[0] === "string" ? r.args[0] : undefined;
  switch (r.key) {
    case "sound.PlayUnattached":
      if (name) audio.play(stringCrc(name));
      break;
    case "sound.AddNonPositionalAmbient": {
      const p = name && audio.play(stringCrc(name), { loop: true });
      if (p) levelSounds.push(p);
      break;
    }
    case "dynamicMusic.PlayOneShot":
      musicOneShot?.stop();
      musicOneShot = name ? audio.play(stringCrc(name)) : null;
      break;
    case "dynamicMusic.StopOneShot":
      musicOneShot?.stop(); musicOneShot = null;
      break;
  }
}
function stopLevelSounds(): void {
  for (const p of levelSounds) p.stop();
  levelSounds = [];
  musicOneShot?.stop(); musicOneShot = null;
  audio?.stopAll();
}
let group: Group | null = null;
/** the level's trigger regions, for the engine's objectives (none when the group has none) */
const regionsOf = (g: Group | null) => { try { return g ? readRegions(g) : undefined; } catch { return undefined; } };
/** the level's regions, kept for the radar */
let regions: ReturnType<typeof readRegions> | undefined;

/** the radar's view (hud.ts, RadarView): the stand-in player, its camera, and the
 *  radar lists' regions (tags and groups have no positions in this engine yet) */
function radarView(): RadarView | undefined {
  const e = pageEngine?.engine;
  if (!e || !standIn) return undefined;
  const items: RadarView["items"] = [];
  for (const it of e.radar.lists.region) {
    const c = regions?.get(it.crc >>> 0)?.centre;
    if (c) items.push({ pos: [c[0], c[1]], kind: it.kind >>> 0, flag: it.flag });
  }
  return { pos: [standIn.pos.x, standIn.pos.y], forward: [Math.cos(standIn.look), Math.sin(standIn.look)], items };
}

function clear() {
  if (standIn) { scene.remove(standIn.marker); world.remove(standIn.figureRoot); standIn = null; }
  playerAnim = null;
  playerPhase = null;
  if (sessionJet) { scene.remove(sessionJet.obj); sessionJet = null; }
  if (lockView) { scene.remove(lockView.group); lockView.detach(); lockView = null; }
  terrainObjs = [];
  $("followui").style.display = "none";
  for (const c of [...world.children]) {
    world.remove(c);
    c.traverse((o) => {
      if (o instanceof THREE.Mesh) {
        o.geometry.dispose();
        for (const m of Array.isArray(o.material) ? o.material : [o.material]) m.dispose();
      }
    });
  }
  world.add(cinMarkers); cinBuilt.clear(); cinAssets = null;
  $("list").innerHTML = "";
  $("layers").innerHTML = "";
  $("textures").innerHTML = "";
  $("textures").style.display = "none";
}

/** ?cam=ex,ey,ez,tx,ty,tz: eye and target in the game's coordinates (z up). */
function camFromUrl(): boolean {
  const v = new URLSearchParams(location.search).get("cam")?.split(",").map(Number);
  if (!v || v.length !== 6 || v.some(isNaN)) return false;
  const toThree = (x: number, y: number, z: number) => new THREE.Vector3(x, z, -y);  // world rotated -90 deg about x
  camera.position.copy(toThree(v[0], v[1], v[2]));
  controls.target.copy(toThree(v[3], v[4], v[5]));
  camera.near = 0.1; camera.far = 5000; camera.updateProjectionMatrix();
  return true;
}

function frame(obj: THREE.Object3D) {
  if (camFromUrl()) return;
  const box = new THREE.Box3().setFromObject(obj);
  if (box.isEmpty()) return;
  const c = box.getCenter(new THREE.Vector3()), r = box.getSize(new THREE.Vector3()).length() / 2;
  controls.target.copy(c);
  camera.position.copy(c).add(new THREE.Vector3(0.6, 0.5, 0.8).normalize().multiplyScalar(r * 2.6));
  camera.near = r / 500; camera.far = r * 50; camera.updateProjectionMatrix();
}

// the string table (startup/e, the language group), opened once from the disc
let strings: Promise<StringTable | undefined> | null = null;
function loadStrings(): Promise<StringTable | undefined> {
  if (!disc) return Promise.resolve(undefined);
  strings ??= disc.open("startup/e").then((g) => new StringTable(g)).catch(() => undefined);
  return strings;
}

let showGen = 0;
async function show() {
  if (!disc) return;
  const gen = ++showGen;
  pageEngine = null;
  hud?.dispose(); hud = null; hud3d?.dispose(); hud3d = null; renderer.domElement.style.filter = "";
  clear();
  const path = ($("group") as HTMLSelectElement).value;
  status(`reading ${path}...`);
  group?.drop();
  group = await disc.open(path);
  // every await below can let a newer show() start (a select changed): the older one
  // stops at its next await, before it adds anything the newer one's clear() missed
  if (gen !== showGen) return;
  const g = group;
  const mode = ($("mode") as HTMLSelectElement).value;
  const lit = ($("lit") as HTMLInputElement).checked;
  if (mode === "level") {
    const ps = placements(g);
    const mats = new Materials(g);
    const tex = new TextureCache(g);
    cinAssets = { g, mats, tex };
    let nt = 0, nm = 0, ni = 0, nx = 0;
    for (const p of ps) {
      const at = new THREE.Vector3(...p.position);
      const te = g.find(T.terrain, p.name);
      if (te) {
        // the terrain record names its geometry in its last word
        const r = g.bytes(te);
        const geoName = new DataView(r.buffer, r.byteOffset, r.byteLength).getUint32(r.length - 4, true);
        const ge = g.find(T.terrainGeometry, geoName);
        if (ge) { const o = terrainPiece(g, ge, { lit, terrain: te, mats, tex }); o.position.copy(at); world.add(o); terrainObjs.push(o); nt++; continue; }
      }
      const me = mats.mesh(p.name);
      if (me) {
        const o = mesh(g, me, mats, tex);
        if (o) { o.position.copy(at); world.add(o); nm++; continue; }
      }
      const ie = p.kinds.includes("instances") ? g.find(T.instances, p.name) : undefined;
      const io = ie && instanced(g, ie, mats, tex);
      if (io) { io.position.copy(at); world.add(io); ni++; continue; }
      nx++;
      const mk = new THREE.Mesh(new THREE.OctahedronGeometry(3), new THREE.MeshBasicMaterial({ color: 0xff9933, wireframe: true }));
      mk.position.copy(at); world.add(mk);
    }
    // the level's water, over the terrain's extent, at the height its world record gives
    const wat = water(g, mats.ptr);
    if (wat && terrainObjs.length) {
      // in the game's coordinates (z up): each piece's own box, moved by its placement
      const box = new THREE.Box3();
      for (const o of terrainObjs) {
        const geo = (o as THREE.Mesh).geometry;
        geo.computeBoundingBox();
        box.union(geo.boundingBox!.clone().translate(o.position));
      }
      world.add(waterSurface(g, wat, mats, tex, [box.min.x, box.min.y, box.max.x, box.max.y]));
    }
    // placed game objects: each type's Lod, its top-detail child (meshes, models, skins at rest pose)
    const os = objects(g, mats.ptr);
    const built = new Map<number, THREE.Object3D | null>();
    const clipsOf = new Map<number, Clip[]>();
    // the clips the game was seen playing (web/assets/tools/clips-from-trace.ts), if captured
    type Seen = Record<string, { clip: number; channel: number }>;
    const seen: { byObject: Seen; bySkin: Seen } | null =
      await fetch(`/disc/captures/${path}.clips.json`).then((r) => (r.ok ? r.json() : null)).catch(() => null);
    if (gen !== showGen) return;
    let no = 0, nskip = 0, nByObject = 0, nBySkin = 0, nGuess = 0;
    // layers: an object in a layer shows only while its layer is on. On by default:
    // the layers a capture saw the game start (captures/<group>/layers.json), else all
    const objKey = (t: { block: number; offset: number }) => `${t.block}:${t.offset}`;
    const objKeys = new Set(os.map((o) => objKey(o.at)));
    const ls = layers(g, mats.ptr, (t) => objKeys.has(objKey(t)));
    const layerOf = new Map<string, number>();
    for (const l of ls) for (const t of l.objects) layerOf.set(objKey(t), l.name);
    const startedLayers: { started: number[] } | null =
      await fetch(`/disc/captures/${path}/layers.json`).then((r) => (r.ok ? r.json() : null)).catch(() => null);
    if (gen !== showGen) return;
    const byLayer = new Map<number, THREE.Object3D[]>();
    for (const ob of os) {
      const top = ob.lod && lodTop(g, mats.ptr, ob.lod);
      if (!top || (top.type !== T.mesh && top.type !== T.model && top.type !== T.skin)) { nskip++; continue; }
      if (!built.has(top.index)) {
        if (top.type === T.mesh) built.set(top.index, mesh(g, top, mats, tex));
        else if (top.type === T.skin) built.set(top.index, skinned(g, top, mats, tex)?.obj ?? null);
        else {
          // a model: its parts at their nodes' rest poses
          const grp = new THREE.Group();
          for (const part of modelParts(g, mats.ptr, top)) {
            const o = mesh(g, part.mesh, mats, tex);
            if (!o) continue;
            o.matrixAutoUpdate = false;
            o.matrix.set(...(part.pose as [number, number, number, number, number, number, number, number, number, number, number, number, number, number, number, number]));
            grp.add(o);
          }
          built.set(top.index, grp.children.length ? grp : null);
        }
      }
      const proto = built.get(top.index);
      if (!proto) { nskip++; continue; }
      const o = top.type === T.skin ? cloneSkinned(proto) : proto.clone();
      o.position.set(...ob.position);
      o.quaternion.set(...ob.rotation);
      o.scale.setScalar(ob.scale);
      world.add(o); no++;
      if (!lockView) {
        lockView = new LockView(readThoughts(g, mats.ptr), readLockConfigs(g)); lockView.playCue = (c) => audio?.play(c)?.done ?? null;
        lockView.attach(renderer.domElement);
        void loadStrings().then((t) => { if (t && lockView) lockView.lineText = (c) => t.byCrc(c); }); scene.add(lockView.group);
        (globalThis as { dahLock?: unknown }).dahLock = lockView;   // for test drivers
        lockView.onScan = (t) => { if (pageEngine) pageEngine.engine.missions.lastThought = t; };
        // the game's own thought display: the Hud::WeaponCortex Changed path (the
        // gui_thought_bubble model + typewriter text), not our HTML box
        lockView.onThought = (text, vo) => {
          const d = pageEngine?.engine.display;
          const o = d?.find("main.alien.cortex");
          if (!d || !o) return false;
          d.run(o, "Changed", text === null ? [undefined] : [text, vo]);
          return true;
        };
        // the game's own reticle art (HUD::TargetReticle's geometry), not our ring
        const ret = modelObject(g, mats, tex, stringCrc("gui_target_reticle") >>> 0);
        if (ret) lockView.setReticle(ret);
      }
      const ti = typeInfo(g, ob);
      if (ti.targetable) lockView.add(objKey(ob.at), o, ti.name, ti.resistance);
      const lay = layerOf.get(objKey(ob.at));
      if (lay !== undefined) byLayer.set(lay, [...(byLayer.get(lay) ?? []), o]);
      if (top.type === T.skin) {
        // the clip the game played on this object, else on this skin, else one of the
        // skin's clips (they cycle through the skin's objects)
        if (!clipsOf.has(top.index)) clipsOf.set(top.index, clips(g, mats.ptr, top));
        const all = clipsOf.get(top.index)!;
        const cs = all.filter((c) => c.duration > 0.3 && c.tracks.length > 4);
        const want = seen && !new URLSearchParams(location.search).has("clip")
          ? seen.byObject[`${ob.at.block}:${ob.at.offset}`] ?? seen.bySkin[String(top.name)] : undefined;
        const found = want && all.find((c) => c.name === want.clip);
        const clip = found ?? (cs.length ? cs[(Number(new URLSearchParams(location.search).get("clip") ?? 0) + no) % cs.length] : undefined);
        if (found) { if (seen!.byObject[`${ob.at.block}:${ob.at.offset}`]) nByObject++; else nBySkin++; } else if (clip) nGuess++;
        if (clip) {
          const bones = new Map<number, THREE.Bone>();
          o.traverse((x) => { if ((x as THREE.Bone).isBone && x.name.startsWith("n")) bones.set(parseInt(x.name.slice(1), 16), x as THREE.Bone); });
          animators.push({ bones, clip, phase: (no * 0.37) % 1 });
        }
      }
    }
    pageEngine = null; shownLayers = ""; layerRows = new Map();
    cinematics.clear(); cinPointers = null; cinBuilt.clear(); cinMarkers.clear();
    let started: PageEngine | null = null;
    if (useEngine) {
      status(`${path}: starting the headless engine...`);
      stopLevelSounds();
      started = await startEngine(path, keyboardPad ? () => mergePads(keyboardPad.state(), gamepadState()) : undefined, (regions = regionsOf(group)), (n) => cinematicNamed(n)?.length, soundCall, playerCharacterOf(group)).catch((e) => { status(`engine: ${e}`); return null; });
    }
    if (gen !== showGen) return;
    const lbox = $("layers");
    const source = started ? "on: the ones the headless engine has started"
      : useEngine ? "the engine could not start (no scripts served?); "
        + (startedLayers ? "on: the ones the game started in the capture" : "all on")
      : startedLayers ? "on: the ones the game started in the capture" : "all on: no capture served";
    lbox.innerHTML = ls.length ? `layers (${source}):<div id="enginestate" style="white-space: pre-wrap"></div>` : "";
    for (const l of ls) {
      const on = started ? false : startedLayers ? startedLayers.started.includes(l.name) : true;
      const lab = document.createElement("label");
      lab.style.display = "block";
      lab.innerHTML = `<input type="checkbox"${on ? " checked" : ""}> ${(l.name >>> 0).toString(16).padStart(8, "0")}: ${l.objects.length} objects` + (l.others ? `, ${l.others} other entries` : "");
      const box = lab.querySelector("input")!;
      const apply = () => { for (const o of byLayer.get(l.name) ?? []) o.visible = box.checked; };
      box.addEventListener("change", apply);
      apply();
      layerRows.set(l.name, { box, apply });
      lbox.appendChild(lab);
    }
    pageEngine = started;   // the switches exist now: the next frame sets them
    (globalThis as { dahEngine?: unknown }).dahEngine = started?.engine;   // for test drivers
    if (started && group) {
      hud = new HudOverlay(group);
      hud3d = new Hud3D(group, new Materials(group), new TextureCache(group));
      hud.canvas.before(hud3d.canvas);
      hud.strings = await loadStrings();
      if (gen !== showGen) return;
      hud.frames = ($("hudframes") as HTMLInputElement).checked;
      $("hudui").style.display = "block";
      layout();
    }
    if (started) {
      const start: PlayerStart | null =
        await fetch(`/disc/captures/${path}/player.json`).then((r) => (r.ok ? r.json() : null)).catch(() => null);
      if (gen !== showGen) return;
      if (start) {
        world.updateMatrixWorld(true);
        // the player's skin, the same record the game builds the character from: the
        // character type record 0xADAE0249 (type 0x1D9D48EC, 0x083910) and the skin share
        // the name. Rest pose for now - nothing picks the live clip yet.
        const skin = g.find(T.skin, PLAYER_SKIN);
        const figure = skin ? skinned(g, skin, mats, tex)?.obj ?? null : null;
        standIn = new StandInPlayer(start, () => terrainObjs, figure ?? undefined);
        scene.add(standIn.marker);
        if (figure) world.add(standIn.figureRoot);
        playerAnim = figure && skin
          ? new PairAnim(figureBones(figure), new Map(clips(g, mats.ptr, skin).map((c) => [c.name, c])))
          : null;
        const rec = typeRecord(g, PLAYER_CHARACTER_CRC);
        playerLoco = playerAnim && rec ? new Locomotion(readLocomotionType(rec.dv, rec.at)) : null;
        groundPair = null;
        playerPhase = null;
        if (sessionName) { sessionT0 = tick.elapsedTime; sessionEvent = null; sessionShot = -1; }
        if (sessionName && figure && playerAnim) {
          // waits for the timeline, which may still be loading
          void loadSession(sessionName).then((tl) => {
            if (gen !== showGen || !tl.jetpack) return;
            const jet = SessionJetpack.build(g, mats, tex, figureBones(figure), rec, tl.jetpack);
            if (typeof jet === "string") { sessionJetNote = jet; return; }
            sessionJet = jet; sessionJetNote = "";
            scene.add(jet.obj);
            (globalThis as { dahSessionJet?: unknown }).dahSessionJet = jet;   // for test drivers
          }).catch(() => {});
        }
        $("followui").style.display = "block";
        controls.enabled = !following();
      }
    }
    world.updateMatrixWorld(true);
    if (!(await applyMatch(path))) frame(world);
    status(`${path}: ${os.length} objects, ${no} drawn (${nskip} not decoded yet); ` +
           `${ps.length} placement entries: ${nt} terrain pieces, ${ni} instance sets` +
           (nm ? `, ${nm} meshes` : "") + (nx ? `; ${nx} not drawn (orange markers)` : "") +
           `. Skins: ${nByObject} play the clip the game played on them, ${nBySkin} the one it played ` +
           `on their kind, ${nGuess} one picked by the viewer` + (seen ? "." : " (no capture served)."));
  } else if (mode === "mesh" || mode === "terrain") {
    const items: Entry[] = mode === "mesh" ? g.ofType(T.mesh) : g.ofType(T.terrainGeometry);
    const mats = mode === "mesh" ? new Materials(g) : undefined;
    const tex = mode === "mesh" ? new TextureCache(g) : undefined;
    const list = $("list");
    const pick = (i: number) => {
      for (const c of [...world.children]) world.remove(c);
      const o = mode === "mesh" ? mesh(g, items[i], mats, tex) : terrainPiece(g, items[i], { lit });
      list.querySelectorAll("div").forEach((d, k) => d.classList.toggle("on", k === i));
      if (!o) { status(`${i}: its geometry is not in this group`); return; }
      world.add(o);
      world.updateMatrixWorld(true);
      frame(world);
      const m = (o as THREE.Mesh).material;
      const n = Array.isArray(m) ? m.length : 1;
      status(`${mode} ${i + 1} of ${items.length}: ${n} draw group(s)` + (mode === "mesh" ? ", textured by the material rules (grey: none found)" : ""));
    };
    items.forEach((e, i) => {
      const d = document.createElement("div");
      d.textContent = `${String(i).padStart(4)} ${(e.name >>> 0).toString(16).padStart(8, "0")}`;
      d.onclick = () => pick(i);
      list.appendChild(d);
    });
    if (items.length) pick(0);
  } else if (mode === "places") {
    const ps = placements(g);
    const pos = new Float32Array(ps.length * 3), col = new Float32Array(ps.length * 3);
    ps.forEach((p, i) => {
      pos.set(p.position, 3 * i);
      col.set(p.kinds.includes("instances") ? [1, 0.6, 0.2] : [0.4, 0.9, 0.5], 3 * i);
    });
    const geo = new THREE.BufferGeometry();
    geo.setAttribute("position", new THREE.BufferAttribute(pos, 3));
    geo.setAttribute("color", new THREE.BufferAttribute(col, 3));
    world.add(new THREE.Points(geo, new THREE.PointsMaterial({ size: 6, vertexColors: true, sizeAttenuation: false })));
    world.add(new THREE.GridHelper(2000, 20, 0x445566, 0x334455).rotateX(Math.PI / 2));
    world.updateMatrixWorld(true);
    frame(world.children[0]);
    status(`${path}: ${ps.length} placement entries from the world record (orange: instances, green: Lod/terrain).`);
  } else {
    const box = $("textures");
    box.style.display = "block";
    const slots = [...textureSlots(g).values()];
    let n = 0;
    for (const s of slots) {
      const t = texture(g, s);
      if (!t) continue;
      const img = t.image as { data: Uint8Array; width: number; height: number };
      const cv = document.createElement("canvas");
      cv.width = img.width; cv.height = img.height;
      cv.getContext("2d")!.putImageData(new ImageData(new Uint8ClampedArray(img.data), img.width, img.height), 0, 0);
      t.dispose();
      const fig = document.createElement("figure");
      const cap = document.createElement("figcaption");
      cap.textContent = `${pixelFormat(s.format)?.name} ${s.width}x${s.height}`;
      fig.append(cv, cap);
      box.appendChild(fig);
      if (++n % 50 === 0) await new Promise((r) => setTimeout(r));
    }
    status(`${path}: ${n} textures`);
  }
}

// --- the disc's movies: played over the page; any key, click or pad button skips
let moviePlaying = false;
async function showMovie(name: string) {
  if (!disc || moviePlaying) return;
  moviePlaying = true;
  ($("playmovie") as HTMLButtonElement).blur();   // so Space skips rather than clicking it again
  const canvas = $("moviecanvas") as HTMLCanvasElement;
  const stop = new AbortController();
  const skip = () => stop.abort();
  // pad buttons already held when it starts do not count
  const held = new Set<string>();
  for (const p of navigator.getGamepads?.() ?? []) p?.buttons.forEach((b, i) => b.pressed && held.add(`${p.index}:${i}`));
  let poll = 0;
  const pads = () => {
    for (const p of navigator.getGamepads?.() ?? []) {
      p?.buttons.forEach((b, i) => {
        const k = `${p.index}:${i}`;
        if (!b.pressed) held.delete(k);
        else if (!held.has(k)) skip();
      });
    }
    poll = requestAnimationFrame(pads);
  };
  canvas.style.display = "block";
  addEventListener("keydown", skip);
  canvas.addEventListener("click", skip);
  poll = requestAnimationFrame(pads);
  try {
    if (audio && audio.ctx.state !== "running") await audio.ctx.resume().catch(() => {});
    const how = await playMovie(disc.movie(name), canvas, stop.signal, audio?.ctx,
      (i) => status(`${name}: ${i.width}x${i.height}, ${i.fps.toFixed(2)} fps, ${i.frames} frames${i.audio ? `, ${i.audio.rate} Hz x ${i.audio.channels}` : ""}`));
    status(`${name}: ${how}`);
  } catch (e) {
    status(`${name}: ${e}`);
  } finally {
    cancelAnimationFrame(poll);
    removeEventListener("keydown", skip);
    canvas.removeEventListener("click", skip);
    canvas.style.display = "none";
    moviePlaying = false;
  }
}
$("playmovie").addEventListener("click", () => void showMovie(($("movie") as HTMLSelectElement).value));

async function start(d: Disc) {
  disc = d;
  const ms = $("movie") as HTMLSelectElement;
  ms.innerHTML = d.movies.map((m) => `<option>${m}</option>`).join("");
  $("movieui").style.display = d.movies.length ? "block" : "none";
  void GameAudio.open(d).then((a) => { audio = a; (globalThis as { dahAudio?: GameAudio | null }).dahAudio = a; });
  const sel = $("group") as HTMLSelectElement;
  sel.innerHTML = d.groups.map((g) => `<option>${g}</option>`).join("");
  // the farm by default (its mission is what the page plays); ?group=<path> for another
  const want = new URLSearchParams(location.search).get("group") ?? "sites/farm";
  if (d.groups.includes(want)) sel.value = want;
  await show();
}

for (const id of ["group", "mode", "lit"]) $(id).addEventListener("change", () => void show().catch((e) => status(String(e))));
$("folder").addEventListener("change", (ev) => {
  const files = (ev.target as HTMLInputElement).files;
  if (files) void start(pickedDisc(files)).catch((e) => status(String(e)));
});

const served = await servedDisc();
if (served) await start(served);
else { $("pick").style.display = "block"; status("no disc served (DAH_DISC); pick the folder"); }
