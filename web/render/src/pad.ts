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
