// The headless engine: Lua state lifecycle, binding installation, the frame loop.
// The sequence follows the engine's own (docs/lua-boot-order.md):
//
//   enter a group (0x0DC160, on every switch, the first one included):
//     1. a fresh Lua state: lua_open, base, string, math (0x139690);
//     2. a built-in chunk defining CopyTable; LOG, LOG_INFO, LOG_WARN, LOG_ERR and
//        PrintAsWarning set to a C function that does nothing; _ERRORMESSAGE set to
//        the engine's reporter; `false` set to nil and `true` to 1;
//     3. message 0x149B61E5: the "state" bindings (uses, driver, perfstats, graphics);
//     4. the group's script "ignition" is run (lua_dobuffer, chunk name "ignition");
//        dofile(name) inside it finds scripts of the same group by string_crc(name);
//     5. the group's discard package, which holds its scripts, is released: dofile
//        finds nothing after this.
//   driver.CreateMode(<the game mode>) registers the "game" bindings (0x05CB60).
//   each frame (0x0DB450): a requested switch is carried out; otherwise the group's
//   process function (driver.SetProcessFunc) is called, then the game frame
//   (0x05C930), which ticks the script threads (0x104DB0) and the layer manager.
import { GameRng } from "./pick.ts";
import { Health, type CharacterType } from "./health.ts";
import type { Value, VM } from "./vm.ts";
import { LuaError, isFunc, isTable } from "./vm.ts";
import type { BindingSpec, ConstantSpec, Phase } from "./catalogue.ts";
import { BINDINGS, CONSTANTS } from "./bindings.generated.ts";
import type { Host, Impl, System } from "./system.ts";
import { groupOf, type ScriptSource } from "./scripts.ts";
import { Threads } from "./systems/threads.ts";
import { Missions } from "./systems/missions.ts";
import type { RegionBox, Vec3 } from "./systems/objectives.ts";
import { Progress } from "./systems/progress.ts";
import { Tags } from "./systems/tags.ts";
import { Layers } from "./systems/layers.ts";
import { Radar } from "./systems/radar.ts";
import { Player } from "./systems/player.ts";
import { Input, type PadSource } from "./systems/input.ts";
import { GuiInput } from "./systems/gui.ts";
import { GuiDisplay } from "./systems/display.ts";
import { Cinematics } from "./systems/cinematics.ts";
import { Movies } from "./systems/movies.ts";
import { StorageFlow } from "./systems/storage.ts";
import { SoundCategories } from "./systems/sound.ts";
import { Driver } from "./systems/driver.ts";

/** One binding call, or an engine event (`key` starting with "#"). */
export interface CallRecord {
  seq: number;
  frame: number;
  key: string;
  args: Value[];
  real: boolean;
}
export type Logger = (r: CallRecord) => void;

export interface LuaFailure { frame: number; where: string; message: string; traceback: string }

export interface EngineOptions {
  /** a fresh Lua state; called on every group switch (the real VM or MockVM) */
  createVM: () => VM | Promise<VM>;
  scripts: ScriptSource;
  logger?: Logger;
  /** fixed frame step in seconds (default 1/30) */
  dt?: number;
  bindings?: readonly BindingSpec[];
  constants?: readonly ConstantSpec[];
  /** release the group's scripts after its ignition ran, as the engine does (default true) */
  discardAfterIgnition?: boolean;
  /** whether a group's level data has a layer table (the engine then starts its
   *  "default" layer); default: the groups under sites/, which all have one */
  /** the pads: state of a port (0-based) at an engine frame; none = no pads */
  pad?: PadSource;
  hasLayerTable?: (group: string) => boolean;
  /** a group's trigger regions by name CRC (the level data's `regions` records,
   *  web/assets/src/regions.ts); none = objectives testing regions never pass */
  regions?: (group: string) => ReadonlyMap<number, RegionBox> | undefined;
  /** a cinematic's length in seconds, by the name cin.Load was given (the level
   *  data's cinematic record, web/assets/src/cinematic.ts); none = the fallback */
  cinematicLength?: (group: string, name: string) => number | undefined;
  /** a full-screen movie's frame count by the path the scripts give (relative to the
   *  disc, e.g. under movies/), or undefined when the disc does not have it; none = no
   *  movie opens (src/systems/movies.ts) */
  movieFrames?: (path: string) => number | undefined;
  /** the type record the player's character is built from (0x083910: name 0xADAE0249),
   *  read from the group's data (src/health.ts readCharacterType); none = no character */
  characterType?: (group: string) => CharacterType | undefined;
}

/** The tags the engine itself refills every frame (0x06C6A0): the player's
 *  character while the player is on foot, and the ship. */
export const TAG_PLAYER_CHARACTER = 0xFFE2D424, TAG_PLAYER_SHIP = 0xDB9690FF;

/** My own wording of the engine's built-in chunk (0x238488): a recursive table copy. */
export const PRELUDE = "function CopyTable(t) local c = {} for k, v in t do " +
  "if type(v) == \"table\" then c[k] = CopyTable(v) else c[k] = v end end return c end";
export const PRELUDE_NOOPS = ["LOG", "LOG_INFO", "LOG_WARN", "LOG_ERR", "PrintAsWarning"];

export class Engine implements Host {
  vm!: VM;
  group: string | undefined;
  frame = 0;
  time = 0;
  readonly dt: number;
  readonly failures: LuaFailure[] = [];
  /** text the scripts sent to _ERRORMESSAGE / print / _ALERT (kept, not shown) */
  readonly messages: { frame: number; kind: string; text: string; lastFile?: string }[] = [];
  /** the last script dofile asked for (to place an error caught inside a dofile) */
  lastFile: string | undefined;
  /** calls per binding key */
  readonly counts = new Map<string, number>();
  readonly installed = new Set<string>();

  readonly threads: Threads;
  readonly missions: Missions;
  readonly progress = new Progress();
  readonly tags: Tags;
  readonly layers = new Layers();
  readonly radar = new Radar();
  /** the game's shared generator (0x278A58). Its seed is not the game's yet (the
   *  game seeds it with 0x0D4260; who calls that, and with what, is not read) */
  readonly rng = new GameRng();
  readonly player = new Player();
  readonly input: Input;
  readonly gui: GuiInput;
  readonly display: GuiDisplay;
  readonly cin: Cinematics;
  readonly movies: Movies;
  /** the save screens' storage flow (systems/storage.ts) */
  readonly storage = new StorageFlow();
  readonly sound = new SoundCategories();
  readonly driver: Driver;
  readonly systems: System[];
  readonly impls = new Map<string, Impl>();

  private readonly opts: EngineOptions;
  private readonly specs: readonly BindingSpec[];
  private readonly consts: readonly ConstantSpec[];
  private discarded = false;
  private regionBoxes: ReadonlyMap<number, RegionBox> | undefined;
  private seq = 0;

  constructor(opts: EngineOptions) {
    this.opts = opts;
    this.dt = opts.dt ?? 1 / 30;
    this.specs = opts.bindings ?? BINDINGS;
    this.consts = opts.constants ?? CONSTANTS;
    this.input = new Input(opts.pad);
    this.threads = new Threads(this);
    this.missions = new Missions(this);
    this.missions.world = {
      tag: (crc) => {
        const pos: Vec3 = [this.player.pos[0], this.player.pos[1], this.player.pos[2]];
        const own = this.tags.tags.get(crc)?.members.map(() => null) ?? [];
        if (crc === TAG_PLAYER_CHARACTER) return this.player.focus === 1 ? [pos, ...own] : own;
        if (crc === TAG_PLAYER_SHIP) return [this.player.focus === 0 ? pos : null, ...own];
        return this.tags.tags.has(crc) ? own : undefined;
      },
      region: (crc) => this.regionBoxes?.get(crc >>> 0),
      focus: () => this.player.focus,
    };
    this.display = new GuiDisplay(this, () => Math.floor(this.time * 1000));
    this.cin = new Cinematics(this);
    this.movies = new Movies(this);
    this.movies.framesOf = (p) => this.opts.movieFrames?.(p);
    this.cin.lengthOf = (n) => (this.group === undefined ? undefined : this.opts.cinematicLength?.(this.group, n));
    this.gui = new GuiInput(this, () => this.player.focus, () => Math.floor(this.time * 1000),
      () => this.input.devices.flatMap((d) => d.events), this.display);
    this.storage.slotFile = (slot) => this.progress.slotFiles[slot];
    this.storage.onLoad = (f) => this.progress.loadSaveFile(f);
    this.gui.storage = this.storage;
    // the native engine activates HUD::Main when the player gains control; the
    // scripts' per-frame player.Move call is that moment (systems/player.ts) - but
    // they keep calling it with zeros through a cinematic, so control also requires
    // none playing.
    this.gui.control = () => this.player.moveRequested && !this.cin.playing;
    // 0x063000: the alien HUD mode focuses the child named after the ability the weapon
    // controller holds up, so A fires that ability instead of reaching `jump`.
    this.gui.focusSource = (o) => (o.type === "HUD::MainModeAlien" ? this.player.raisedAbility : undefined);
    this.tags = new Tags(() => this.frame);
    this.driver = new Driver({
      resolveGroup: (arg) => groupOf(arg, this.opts.scripts.groups()),
      createGameMode: () => this.install("game"),
    });
    this.systems = [this.driver, this.threads, this.missions, this.progress, this.tags, this.layers, this.radar, this.sound, this.player, this.input, this.gui, this.display, this.cin, this.movies];
    for (const s of this.systems) for (const [k, f] of Object.entries(s.bindings())) this.impls.set(k, f);
  }

  // ------------------------------------------------------------------ Host

  callLua(f: Value, args: Value[], nresults: number, where: string): Value[] | undefined {
    if (!isFunc(f)) return undefined;
    try {
      return this.vm.call(f, args, nresults < 0 ? undefined : nresults);
    } catch (e) {
      this.fail(where, e);
      return undefined;
    }
  }
  note(what: string): void { this.log("#" + what, [], true); }

  // ------------------------------------------------------------------ lifecycle

  /** Make `group` current: a new state, its bindings, its ignition script. */
  async enter(group: string): Promise<void> {
    for (const s of this.systems) s.reset?.();
    this.group = group;
    // the character is built on entering the group here; when the game does it
    // (0x081300 -> 0x083910) is not read
    const ct = this.opts.characterType?.(group);
    this.player.health = ct ? new Health(ct, this.rng) : null;
    this.regionBoxes = this.opts.regions?.(group);
    this.discarded = false;
    this.installed.clear();
    const vm = await this.opts.createVM();
    this.vm = vm;
    vm.hooks.print = (s) => this.messages.push({ frame: this.frame, kind: "print", text: s });
    vm.hooks.alert = (s) => this.messages.push({ frame: this.frame, kind: "alert", text: s });
    vm.hooks.error = (s) => this.messages.push({ frame: this.frame, kind: "error", text: s });
    vm.hooks.loadFile = (name) => {
      const b = this.discarded ? undefined : this.opts.scripts.find(group, name);
      this.lastFile = name;
      this.log(b ? "#dofile" : "#dofile (not found)", [], true);
      return b;
    };
    this.note(`enter group`);
    // a level's layer manager starts its "default" layer (src/systems/layers.ts)
    if (this.opts.hasLayerTable?.(group) ?? group.startsWith("sites/")) this.layers.levelLoaded();
    this.prelude();
    this.install("state");
    const ignition = this.opts.scripts.find(group, "ignition");
    if (!ignition) this.fail("ignition", new Error(`group ${group} has no ignition script`));
    else this.run(ignition, "ignition");
    if (this.opts.discardAfterIgnition ?? true) this.discarded = true;
  }

  private prelude(): void {
    const vm = this.vm;
    this.run(new TextEncoder().encode(PRELUDE), "=CopyTable");
    for (const n of PRELUDE_NOOPS) vm.setGlobal(n, vm.host(() => [], n));
    vm.setGlobal("_ERRORMESSAGE", vm.host((a) => {
      this.messages.push({ frame: this.frame, kind: "_ERRORMESSAGE", text: String(a[0] ?? ""), lastFile: this.lastFile });
      return [];
    }, "_ERRORMESSAGE"));
    vm.setGlobal("false", undefined);
    vm.setGlobal("true", 1);
  }

  /** lua_dobuffer, with a Lua error recorded rather than thrown */
  run(chunk: Uint8Array, name: string): boolean {
    try {
      this.vm.doBuffer(chunk, name);
      return true;
    } catch (e) {
      this.fail(name, e);
      return false;
    }
  }

  private fail(where: string, e: unknown): void {
    const message = e instanceof Error ? e.message : String(e);
    const traceback = e instanceof LuaError ? e.traceback : "";
    this.failures.push({ frame: this.frame, where, message, traceback });
    this.log("#lua error", [], true);
  }

  /** Install one phase's bindings and constants into the current state. */
  install(phase: Phase): void {
    const vm = this.vm;
    for (const spec of this.specs) {
      if (spec.phase !== phase) continue;
      if (spec.tables.length === 0) {
        vm.setGlobal(spec.name, this.closure(spec, spec.name));
        this.installed.add(spec.name);
      }
      for (const t of spec.tables) {
        const key = `${t}.${spec.name}`;
        vm.set(this.tablePath(t), spec.name, this.closure(spec, key));
        this.installed.add(key);
      }
    }
    for (const c of this.consts) {
      if (c.phase === phase && c.value !== null) vm.set(this.tablePath(c.table), c.name, c.value);
    }
    this.note(`registered ${phase} bindings`);
  }

  /** get or create the table at a dotted global path (0x139790 with create) */
  tablePath(path: string) {
    const vm = this.vm;
    const parts = path.split(".");
    let t = vm.getGlobal(parts[0]);
    if (!isTable(t)) { t = vm.newTable(); vm.setGlobal(parts[0], t); }
    for (const p of parts.slice(1)) {
      let u = vm.get(t, p);
      if (!isTable(u)) { u = vm.newTable(); vm.set(t, p, u); }
      t = u;
    }
    return t;
  }

  private closure(spec: BindingSpec, key: string) {
    const impl = this.impls.get(key);
    return this.vm.host((args) => {
      this.counts.set(key, (this.counts.get(key) ?? 0) + 1);
      this.log(key, args, !!impl);
      return impl ? impl(args) : this.stub(spec);
    }, key);
  }

  /** a type-plausible default for each result the binding returns */
  stub(spec: BindingSpec): Value[] {
    return spec.results.map((k) => {
      switch (k) {
        case "number": case "integer": return 0;
        case "string": return "";
        case "userdata": return this.vm.newUserdata(0);
        case "table": return this.vm.newTable();
        default: return undefined; // nil, and boolean false (Lua 4.0 has no boolean)
      }
    });
  }

  private log(key: string, args: Value[], real: boolean): void {
    this.opts.logger?.({ seq: this.seq++, frame: this.frame, key, args, real });
  }

  // ------------------------------------------------------------------ frames

  /** One fixed-dt frame. */
  async step(): Promise<void> {
    const d = this.driver;
    if (d.switchRequested && d.pending !== undefined) {
      const g = d.pending;
      d.pending = undefined;
      d.switchRequested = false;
      await this.enter(g);
    } else {
      this.input.poll(this.frame, this.dt);
      for (const s of this.systems) s.beginFrame?.();
      if (d.processFunc !== undefined) this.callLua(d.processFunc, [], 0, "process");
      for (const s of this.systems) s.tick?.(this.dt);
    }
    this.time += this.dt;
    this.frame++;
  }

  async runFrames(frames: number): Promise<void> { for (let i = 0; i < frames; i++) await this.step(); }

  /** implementations that replace a stub, by key (for the report) */
  realKeys(): string[] { return [...this.impls.keys()].sort(); }
}
