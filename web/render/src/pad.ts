// A pad from the keyboard, with the recompiled game's layout
// (third_party/xboxrecomp/src/input/keyboard.c): buttons set their bit, analog
// buttons read 255, stick keys give full deflection and opposite keys cancel.
//
//   arrows        d-pad              Enter / Backspace   START / BACK
//   W A S D       left stick         I J K L             right stick
//   (keypad 8 4 2 6 also move the left stick)
//   Z X C V       A B X Y            Q / E               White / Black
//   1 / 3         left / right trigger
//   Shift / Ctrl  left / right stick click
//
// Keys are matched by position (KeyboardEvent.code), so the layout holds on any
// keyboard. Keys typed into a form control are left alone.

import type { RawPad } from "../../headless/src/systems/input.ts";

const BUTTON: Record<string, number> = {
  ArrowUp: 0x01, ArrowDown: 0x02, ArrowLeft: 0x04, ArrowRight: 0x08,
  Enter: 0x10, NumpadEnter: 0x10, Backspace: 0x20,
  ShiftLeft: 0x40, ShiftRight: 0x40, ControlLeft: 0x80, ControlRight: 0x80,
};
// slot in the analog bytes: A B X Y Black White LT RT
const ANALOG: Record<string, number> = {
  KeyZ: 0, KeyX: 1, KeyC: 2, KeyV: 3, KeyE: 4, KeyQ: 5, Digit1: 6, Digit3: 7,
};
// [axis LX LY RX RY, sign]; +Y is up
const AXIS: Record<string, [number, number]> = {
  KeyW: [1, 1], Numpad8: [1, 1], KeyS: [1, -1], Numpad2: [1, -1],
  KeyA: [0, -1], Numpad4: [0, -1], KeyD: [0, 1], Numpad6: [0, 1],
  KeyI: [3, 1], KeyK: [3, -1], KeyJ: [2, -1], KeyL: [2, 1],
};

export class KeyboardPad {
  private readonly down = new Set<string>();

  constructor(target: Window = window) {
    const typing = (e: KeyboardEvent) =>
      e.target instanceof HTMLElement && e.target.closest("input, select, textarea") !== null;
    const mine = (c: string) => c in BUTTON || c in ANALOG || c in AXIS;
    target.addEventListener("keydown", (e) => {
      if (typing(e) || !mine(e.code)) return;
      this.down.add(e.code);
      e.preventDefault();
    });
    target.addEventListener("keyup", (e) => { this.down.delete(e.code); });
    target.addEventListener("blur", () => this.down.clear());   // no keys stuck down
  }

  state(): RawPad {
    const p: RawPad = { buttons: 0, analog: [0, 0, 0, 0, 0, 0, 0, 0], sticks: [0, 0, 0, 0] };
    const dir = [0, 0, 0, 0];
    for (const c of this.down) {
      if (c in BUTTON) p.buttons |= BUTTON[c];
      else if (c in ANALOG) p.analog[ANALOG[c]] = 255;
      else if (c in AXIS) { const [a, s] = AXIS[c]; dir[a] |= s > 0 ? 1 : 2; }
    }
    // both directions held cancel (1 | 2 = 3)
    dir.forEach((d, a) => { p.sticks[a] = d === 1 ? 32767 : d === 2 ? -32768 : 0; });
    return p;
  }

  /** what is held, for the panel */
  describe(): string { return [...this.down].sort().join(" ") || "nothing"; }
}

// A pad from a real controller, through the browser's Gamepad API, laid out as the
// recompiled game does (third_party/xboxrecomp/src/input/xinput_device.c): LB is
// Black, RB is White. Only "standard"-mapped pads are read (the browser has
// recognised the layout; every Xbox pad on current Chrome, Edge, Safari and Firefox).
// A browser exposes a pad only after one of its buttons is pressed while the page is
// open (a privacy rule, not ours).
//
//   standard index  0 A  1 B  2 X  3 Y  4 LB  5 RB  6 LT  7 RT  8 View  9 Menu
//                   10 L3  11 R3  12-15 d-pad up down left right
//   axes            0 LX  1 LY (+ down)  2 RX  3 RY (+ down)

const PAD_BUTTON: Record<number, number> = { 12: 0x01, 13: 0x02, 14: 0x04, 15: 0x08, 9: 0x10, 8: 0x20, 10: 0x40, 11: 0x80 };
// standard index -> slot in the analog bytes (A B X Y Black White LT RT)
const PAD_ANALOG: Record<number, number> = { 0: 0, 1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7 };

const stick = (v: number) => Math.max(-32768, Math.min(32767, Math.round(v * (v < 0 ? 32768 : 32767))));

/** the first connected standard pad's state, or undefined */
export function gamepadState(): RawPad | undefined {
  const g = (navigator.getGamepads?.() ?? []).find((p) => p && p.connected && p.mapping === "standard");
  if (!g) return undefined;
  const p: RawPad = { buttons: 0, analog: [0, 0, 0, 0, 0, 0, 0, 0], sticks: [0, 0, 0, 0] };
  g.buttons.forEach((b, i) => {
    if (i in PAD_BUTTON && b.pressed) p.buttons |= PAD_BUTTON[i];
    if (i in PAD_ANALOG) p.analog[PAD_ANALOG[i]] = Math.round(Math.max(b.value, b.pressed ? 1 : 0) * 255);
  });
  const a = g.axes;
  p.sticks = [stick(a[0] ?? 0), stick(-(a[1] ?? 0)), stick(a[2] ?? 0), stick(-(a[3] ?? 0))];
  return p;
}

/** the pad's name, for the panel */
export function gamepadName(): string {
  const all = (navigator.getGamepads?.() ?? []).filter((p) => p && p.connected);
  if (!all.length) return "none (press a button on it)";
  const s = all.find((p) => p!.mapping === "standard");
  return s ? s.id : `${all[0]!.id} (not a standard layout, not read)`;
}

/** the keyboard and a controller together: buttons or'd, the larger of each analog
 *  value, a stick from the controller unless it is near centre (rest drift; the game's
 *  own dead zone is 0.25, input.ts axisValue) */
export function mergePads(k: RawPad, g: RawPad | undefined): RawPad {
  if (!g) return k;
  return {
    buttons: k.buttons | g.buttons,
    analog: k.analog.map((v, i) => Math.max(v, g.analog[i])),
    sticks: k.sticks.map((v, i) => (Math.abs(g.sticks[i]) > 0.15 * 32767 ? g.sticks[i] : v)),
  };
}
