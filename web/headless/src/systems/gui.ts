// The GUI's input objects (`gui.input`): a tree built from the table `gui.Load` is
// given first, which receives the pads' events and calls the scripts' handlers.
// docs/lua-api.md, "GUI input objects". Read from the code where cited, and from the
// game's Lua trace (src/dah_lua_trace.c "U" and "I" lines) where it says "traced".
//
// Building (gui.Load 0x0F85E0 -> 0x0FFDC0 -> 0x0FDBA0): an object holds a reference to
// its table (+0x30) and to the table's `Handler` (+0x34). Its children are the table's
// string keys whose value is a table that either has a `type` (a native class, from
// the factories at 0x258444) or a non-nil `Handler`, in lua_next order. Then (0x0FFE00)
// every object's `Init(gui.input, self)` runs, parent before children (0x0FD7D0), and
// the root gets event 9.
//
// An event (0x0FDFD0) to an object:
// * first, for types 10, 16, 17 and below 9, its focus child gets it; if that handled
//   it, it stops there;
// * 9 activates (if inactive: active, then ACTIVATED 18 to itself); 10 deactivates
//   (DEACTIVATED 19); 11 sets the focus child by name CRC (0x0FDEC0: the old one, if
//   this is active, gets 10, the new one 9); 12 pushes the focus child; 13 pops n and
//   focuses the last popped; 14 discards n;
// * 15 PROCESS: an expired timer (0x0FBC30) posts TIMER 20; the handler runs only if
//   flag 2 is set; 16 READ_BUTTON / 17 READ_AXIS run it only if flag 4 is set (flags
//   at +0x88, 1 by default, changed by the native name 0xC2888755);
// * every other type (pad events 0-8, 18, 19, 20) runs the handler:
//   Handler(gui.input, self, type, index, port + 1) (0x1009A0 adds 1), one result,
//   non-nil = handled;
// * then 9 and 15 also go on to the focus child.
//
// Native names (0x0FE340), offered before the table's own function: Set(name|nil)
// 11, Push 12, Pop(n) 13, PopDispose(n) 14. Set and PopDispose go through the queue at
// [0x285DC8]; Push and Pop through 0x0FDE20, which the trace shows applied in call
// order with them (the farm's opening Set, Push, Set, Push, Set). Here all four queue,
// in order, and the queue empties at the start of the next GUI frame.
// SetTimerEvent(s) arms the timer at now + s x 1000 ms (0x139AF0 multiplies by the
// 1000.0 at 0x230330 and truncates); 0xCB1AE0F4 clears it.
//
// Traced, not read from code (the farm, 7,881 frames):
// * each frame the root gets READ_BUTTON for buttons 14 and 15, READ_AXIS for axes
//   0-3, then PROCESS, after the pad's events;
// * the typed classes HUD::Main and its modes run their handlers on READ events but
//   not on PROCESS (flags 1 | 4 here), and a mode handling an event does not stop
//   HUD::Main's own handler;
// * HUD::Main, once activated, focuses its child "alien" while the player is on foot
//   (it sets the CRC 0x6E7886A9) and, by the same rule, "ufo" in the ship.

import { stringCrc } from "../crc.ts";
import type { Table, Value } from "../vm.ts";
import { isFunc, isTable } from "../vm.ts";
import { num, str, type Host, type Impl, type System } from "../system.ts";
import type { PadEvent } from "./input.ts";
import { FOCUS_SHIP } from "./player.ts";
import type { GuiDisplay } from "./display.ts";
import { KIND_QUESTION, KIND_BOOT, KIND_LOAD, type StorageFlow } from "./storage.ts";

export const ACTIVATE = 9, DEACTIVATE = 10, SET_FOCUS = 11, PUSH = 12, POP = 13, DISCARD = 14;
export const PROCESS = 15, READ_BUTTON = 16, READ_AXIS = 17, ACTIVATED = 18, DEACTIVATED = 19, TIMER = 20;
const FLAG_PROCESS = 2, FLAG_READ = 4;
const STACK_CAPACITY = 16;
/** traced: the buttons the root is asked to read each frame */
export const READ_BUTTONS = [14, 15];

export interface InputObject {
  name: string; crc: number; table: Table; handler: Value; type?: string;
  parent?: InputObject; children: InputObject[];
  active: boolean; focus?: InputObject; stack: InputObject[];
  flags: number; timer: number;   // timer: engine ms when it fires, 0 = off
}

interface Ev { type: number; index: number; port: number; handled: boolean }

/** HUD::Progression's own state (+0x98 busy, +0x9C the next poll, +0xA0 the last message) */
interface ProgressionState { busy: boolean; next: number; last: string | undefined | symbol }
const NEVER = Symbol("no message yet");
const STEP_NAMES: Record<number, string> = { 3: "Boot", 4: "Index", 5: "Save", 6: "Load" };

export class GuiInput implements System {
  readonly name = "gui.input";
  root: InputObject | undefined;
  /** the objects whose code runs now (0x285DD0): gui.input.Call uses the top */
  private readonly running: InputObject[] = [];
  private readonly queue: { o: InputObject; type: number; index: number }[] = [];
  private readonly host: Host;
  /** the player's focus (0 ship, 1 character), for HUD::Main */
  private readonly playerFocus: () => number;
  /** the engine's millisecond clock */
  private readonly ms: () => number;
  /** this frame's pad events, all ports */
  private readonly padEvents: () => readonly PadEvent[];
  private readonly display: GuiDisplay | undefined;
  /** the storage flow HUD::Progression drives (storage.ts); none = its names do nothing */
  storage: StorageFlow | undefined;
  /** the alien HUD mode's focus comes from the weapon controller, not from a script:
   *  0x062F60 asks the C++ object (0x063000, vtable 0x22ACD0 +0x14) which child should be
   *  focused, on every dispatch, and queues SET_FOCUS when it changes. The engine supplies
   *  the same answer here; undefined leaves the focus where the scripts put it. */
  focusSource: ((o: InputObject) => string | undefined) | undefined;
  /** the last answer per object, so only a change queues anything (the wrapper's +0x98) */
  private readonly wantedFocus = new Map<InputObject, InputObject | undefined>();
  private readonly progression = new WeakMap<InputObject, ProgressionState>();
  constructor(host: Host, playerFocus: () => number, ms: () => number, padEvents: () => readonly PadEvent[],
    display?: GuiDisplay) {
    this.host = host; this.playerFocus = playerFocus; this.ms = ms; this.padEvents = padEvents;
    this.display = display;
  }

  /** per frame, after the missions' process (traced order) */
  tick(): void {
    // The native engine activates the HUD::Main input object when the player gains
    // control; the scripts' own observable signal of control is the per-frame
    // `player.Move` call (player.moveRequested). The engine wires `control` to it.
    if (this.control?.()) {
      const m = this.mainObject();
      if (m && !m.active) this.send(m, ACTIVATE);
    }
    this.frame(this.padEvents());
  }

  /** set by the engine: whether the player has control this frame */
  control: (() => boolean) | undefined;

  /** the HUD::Main input object, wherever the loaded tree put it */
  private mainObject(): InputObject | undefined {
    let found: InputObject | undefined;
    const visit = (o: InputObject) => { if (!found && o.type === "HUD::Main") found = o; o.children.forEach(visit); };
    if (this.root) visit(this.root);
    return found;
  }

  bindings(): Record<string, Impl> {
    return {
      // 0x0F85E0: the display tree (0x0FEE40), the input tree (0x0FFDC0), the display
      // root activated (0x0FEE80), then the input objects' Init and activation (0x0FFE00)
      "gui.Load": (a) => {
        if (isTable(a[1])) this.display?.load(a[1]);
        if (isTable(a[0])) this.build0(a[0]);
        this.display?.activateRoot();
        this.init0();
        return [];
      },
      "gui.input.Call": (a) => {
        const top = this.running[this.running.length - 1];
        if (!top) return this.callRemote(a);
        return this.run(top, str(a[0]) ?? "", a.slice(1));
      },
      "gui.input.CallRemote": (a) => this.callRemote(a),
    };
  }

  private gi(): Value { return this.host.vm.getGlobal("gui") !== undefined && isTable(this.host.vm.getGlobal("gui"))
    ? this.host.vm.get(this.host.vm.getGlobal("gui") as Table, "input") : undefined; }

  load(t: Table): void { this.build0(t); this.init0(); }
  private build0(t: Table): void { this.root = this.build("", t, undefined); this.queue.length = 0; }
  private init0(): void {
    if (!this.root) return;
    const init = (o: InputObject) => { this.run(o, "Init", []); o.children.forEach(init); };
    init(this.root);
    this.send(this.root, ACTIVATE);
  }

  private build(name: string, t: Table, parent: InputObject | undefined, type?: string): InputObject {
    const vm = this.host.vm;
    const o: InputObject = {
      name, crc: stringCrc(name), table: t, handler: vm.get(t, "Handler"), type, parent,
      children: [], active: false, stack: [], timer: 0,
      flags: type?.startsWith("HUD::") ? 1 | FLAG_READ : 1,
    };
    for (let e = vm.next(t, undefined); e; e = vm.next(t, e[0])) {
      const [k, v] = e;
      if (typeof k !== "string" || !isTable(v)) continue;
      const ty = vm.get(v, "type");
      if (typeof ty === "string") o.children.push(this.build(k, v, o, ty));
      else if (vm.get(v, "Handler") !== undefined) o.children.push(this.build(k, v, o));
    }
    return o;
  }

  /** 0x0FBD90: a path from the running object (else the root): "|" the root, "<" up, "a.b" down */
  find(path: string): InputObject | undefined {
    let o = this.running[this.running.length - 1] ?? this.root;
    if (!o) return undefined;
    let p = path;
    if (p.startsWith("|")) { while (o.parent) o = o.parent; p = p.slice(1); }
    while (p.startsWith("<")) { const up: InputObject | undefined = o.parent; if (!up) return undefined; o = up; p = p.slice(1); }
    for (const part of p.split(".").filter((s) => s.length)) {
      const c: InputObject | undefined = o.children.find((x) => x.crc === stringCrc(part));
      if (!c) return undefined;
      o = c;
    }
    return o;
  }

  private callRemote(a: Value[]): Value[] {
    const o = this.find(str(a[0]) ?? "");
    return o ? this.run(o, str(a[1]) ?? "", a.slice(2)) : [];
  }

  private pstate(o: InputObject): ProgressionState {
    let p = this.progression.get(o);
    if (!p) { p = { busy: false, next: 0, last: NEVER }; this.progression.set(o, p); }
    return p;
  }

  /** HUD::Progression's native names (0x063580); true when the name was one of them */
  private progressionName(o: InputObject, crc: number, args: Value[]): boolean {
    const st = this.storage, p = this.pstate(o), now = this.ms();
    switch (crc) {
      case 0xCD634517: st?.index(); break;                                  // Index
      case 0xCCB3995F: {                                                       // Load(slot 1..3)
        const slot = Math.trunc(num(args[0]) ?? 0) - 1;
        if (slot < 0 || slot >= 3) return true;                               // 0x089850 says no: not busy
        st?.load(slot);
        break;
      }
      case 0xCE8900E1: {                                                       // SetAnswer(1 | 2), not while busy
        if (p.busy) return true;
        const n = Math.trunc(num(args[0]) ?? 0);
        if (n === 1 || n === 2) st?.answer(n - 1);
        break;
      }
      case 0xD639420D: st?.boot(); break;                                   // Boot
      case 0xF786A569: st?.save(Math.trunc(num(args[0]) ?? 0) - 1); break;     // Save(slot, how)
      default: return false;
    }
    p.busy = true;
    p.next = now;
    return true;
  }

  /** a script function of `o` called by the engine with these arguments (0x0FDA50) */
  private hook(o: InputObject, func: string, args: Value[]): void {
    const f = this.host.vm.get(o.table, func);
    if (!isFunc(f)) return;
    this.running.push(o);
    try { this.host.callLua(f, [this.gi(), o.table, ...args], 0, func); }
    finally { this.running.pop(); }
  }

  /** 0x063320: one poll of the storage flow, from PROCESS once the poll is due (0x063510) */
  private progressionStep(o: InputObject): void {
    const st = this.storage;
    if (!st) return;
    const p = this.pstate(o), now = this.ms();
    const r = st.status();
    if (r.message !== p.last) this.hook(o, "UpdateDisplay", [r.message, r.number, r.text1, r.text2]);
    p.last = r.message;
    p.busy = true;
    p.next = now + r.delay;
    if (r.kind === KIND_QUESTION) {
      p.busy = false;
      this.hook(o, r.text2 !== undefined ? "FlowInput2" : "FlowInput1", []);
    } else if (r.kind >= KIND_BOOT && r.kind <= KIND_LOAD) {
      p.busy = false;
      const word = r.result === 1 ? "Proceed" : "Abort";
      this.hook(o, `Flow${STEP_NAMES[r.kind]}Complete`, [word]);
      this.hook(o, `Flow${STEP_NAMES[r.kind]}${word}`, []);
    }
  }

  /** 0x0FD8F0: a native name first, else self.table[func](gui.input, self, ...) */
  run(o: InputObject, func: string, args: Value[]): Value[] {
    const crc = stringCrc(func) >>> 0;
    if (o.type === "HUD::Progression" && this.progressionName(o, crc, args)) return [];
    switch (crc) {
      case 0x1F2EDF02: {                                   // Set(name | nil)
        const n = str(args[0]);
        const c = n === undefined ? undefined : o.children.find((x) => x.crc === stringCrc(n));
        if (n === undefined || c) this.queue.push({ o, type: SET_FOCUS, index: c ? c.crc : 0 });
        return [];
      }
      case 0x97DB10E0: this.queue.push({ o, type: DISCARD, index: Math.trunc(num(args[0]) ?? 1) }); return [];
      case 0x2BE90BCD: this.queue.push({ o, type: PUSH, index: 0 }); return [];
      case 0x24F9810A: this.queue.push({ o, type: POP, index: Math.trunc(num(args[0]) ?? 1) }); return [];
      case 0xCE90E478: o.timer = this.ms() + Math.trunc(Math.fround((num(args[0]) ?? 0) * 1000)); return [];
      case 0xCB1AE0F4: o.timer = 0; return [];
      case 0xC2888755: {
        const h = stringCrc(str(args[0]) ?? "") >>> 0;
        const bit = h === 0x304B6C7C ? 2 : h === 0x61DFFCC5 ? 4 : h === 0xF1970694 ? 1 : 0;
        if (args[1] !== undefined) o.flags |= bit; else o.flags &= ~bit;
        return [];
      }
    }
    const f = this.host.vm.get(o.table, func);
    if (!isFunc(f)) return [];
    this.running.push(o);
    try { return this.host.callLua(f, [this.gi(), o.table, ...args], -1, func) ?? []; }
    finally { this.running.pop(); }
  }

  /** 0x062F93: ask for the focus child, and 0x062FD3: queue the change. The game also
   *  calls `ContextLocked` on the child it gets back and drops it if that is not a
   *  function; the scripts' `ContextLocked` is only defined on `takeoff` and `ufo_land`,
   *  and the alien mode's answer is `abilityselector` or an ability, so it never is one. */
  private syncFocus(o: InputObject): void {
    const src = this.focusSource;
    if (!src) return;
    const name = src(o);
    const c = name === undefined ? undefined : o.children.find((x) => x.name === name);
    if (this.wantedFocus.get(o) === c) return;
    this.wantedFocus.set(o, c);
    this.queue.push({ o, type: SET_FOCUS, index: c ? c.crc : 0 });
  }

  send(o: InputObject, type: number, index = 0, port = 0): boolean {
    const ev: Ev = { type, index, port, handled: false };
    this.dispatch(o, ev);
    return ev.handled;
  }

  private handler(o: InputObject, ev: Ev): boolean {
    if (!isFunc(o.handler)) return false;
    this.running.push(o);
    try {
      const r = this.host.callLua(o.handler, [this.gi(), o.table, ev.type, ev.index, ev.port + 1], 1, "Handler");
      return !!r && r[0] !== undefined;
    } finally { this.running.pop(); }
  }

  private setFocus(o: InputObject, c: InputObject | undefined): void {
    const old = o.focus;
    if (old === c) return;
    if (old && o.active) this.send(old, DEACTIVATE);
    o.focus = c;
    if (c && o.active) this.send(c, ACTIVATE);
  }

  /** 0x0FDFD0; returns whether the event was handled */
  private dispatch(o: InputObject, ev: Ev): boolean {
    const t = ev.type;
    if (o.type === "HUD::MainModeAlien") this.syncFocus(o);
    if (t === PROCESS && o.type === "HUD::Progression") {
      const p = this.pstate(o);
      if (p.busy && this.ms() >= p.next) this.progressionStep(o);
    }
    const isHudMain = o.type === "HUD::Main";
    if (o.focus && (t === DEACTIVATE || t === READ_BUTTON || t === READ_AXIS || t < 9)) {
      const done = this.dispatch(o.focus, ev);
      if (done && ev.handled && !isHudMain) return true;
    }
    let handled = false;
    switch (t) {
      case ACTIVATE:
        if (!o.active) {
          o.active = true;
          this.send(o, ACTIVATED);
          if (isHudMain) this.hudMode(o);
        }
        break;
      case DEACTIVATE:
        if (o.active) { o.active = false; this.send(o, DEACTIVATED); }
        break;
      case SET_FOCUS: this.setFocus(o, ev.index ? o.children.find((c) => c.crc === ev.index) : undefined); break;
      case PUSH: if (o.focus && o.stack.length < STACK_CAPACITY) o.stack.push(o.focus); break;
      case POP: {
        if (ev.index > 0 && ev.index <= o.stack.length) {
          let last: InputObject | undefined;
          for (let i = 0; i < ev.index; i++) last = o.stack.pop();
          this.setFocus(o, last);
        }
        break;
      }
      case DISCARD: if (ev.index > 0 && ev.index <= o.stack.length) o.stack.length -= ev.index; break;
      case PROCESS:
        if (o.timer !== 0 && o.timer < this.ms()) { o.timer = 0; this.send(o, TIMER); }
        if (o.flags & FLAG_PROCESS) handled = this.handler(o, ev);
        break;
      case READ_BUTTON: case READ_AXIS:
        if (o.flags & FLAG_READ) handled = this.handler(o, ev);
        break;
      default:
        handled = this.handler(o, ev);
    }
    if (handled) ev.handled = true;
    if ((t === ACTIVATE || t === PROCESS) && o.focus) this.dispatch(o.focus, ev);
    return handled;
  }

  /** the player has control: the root's focus chain reaches an active HUD::Main (a
   *  popup or a loading screen takes the root's focus away from it) */
  inGameplay(): boolean {
    for (let o = this.root; o; o = o.focus) if (o.type === "HUD::Main" && o.active) return true;
    return false;
  }

  /** traced: HUD::Main focuses its mode child by the player's focus */
  private hudMode(o: InputObject): void {
    const want = stringCrc(this.playerFocus() === FOCUS_SHIP ? "ufo" : "alien");
    const c = o.children.find((x) => x.crc === want);
    if (c && o.focus !== c) this.setFocus(o, c);
  }

  /** one GUI frame: queued names, the pads' events, the reads, PROCESS */
  frame(events: readonly PadEvent[]): void {
    const r = this.root;
    if (!r) return;
    // events a queued one causes (a handler calling Set) are applied in the same pass
    for (let n = 0; this.queue.length && n < 256; n++) { const q = this.queue.shift()!; this.send(q.o, q.type, q.index); }
    const visit = (o: InputObject) => { if (o.type === "HUD::Main" && o.active) this.hudMode(o); o.children.forEach(visit); };
    visit(r);
    for (const e of events) this.send(r, e.type, e.button, e.port);
    for (const b of READ_BUTTONS) this.send(r, READ_BUTTON, b, 0);
    for (let a = 0; a < 4; a++) this.send(r, READ_AXIS, a, 0);
    this.send(r, PROCESS);
    // 0x0FDAC0 drains until empty, so a focus change a dispatch queued lands this frame and
    // the next frame's events see it; the game does the same (the A press at the frame the
    // focus moved to `cortex` still went to `abilityselector`).
    for (let n = 0; this.queue.length && n < 256; n++) { const q = this.queue.shift()!; this.send(q.o, q.type, q.index); }
  }

  reset(): void { this.root = undefined; this.running.length = 0; this.queue.length = 0; this.wantedFocus.clear(); }
}
