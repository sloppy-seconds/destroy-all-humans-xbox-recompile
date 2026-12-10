// The player's focus (`player` table, dispatcher 0x083A50): which of its two bodies
// the player controls. The player object holds the focused body at +0x30, the ship
// at +0x34 and the character at +0x38.
//
// * GetFocus (0x9474A2AA): !(focus == ship) (0x082550), so 0 means the ship and 1 the
//   character.
// * SetFocusShip (0xC885A010, 0x085280) and SetFocusCharacter (0x310FC9FC,
//   0x085410) move the focus. Both also move the body that takes over, and can start
//   a transition; this engine has no bodies, so here they only set the focus.
// * GetPos (0x81F68F5F) pushes the focused body's position (its vtable's first
//   method, +0x18 object, returns x, y, z floats). This engine has no bodies: the
//   position is whatever its owner sets (the viewer's stand-in player), else 0 0 0.
// * Until a script sets the focus this engine answers 0 (the ship), as the stubs did.
//   On every level entry traced so far the scripts set it first, so that answer is
//   never read.
import type { Impl, System } from "../system.ts";

export const FOCUS_SHIP = 0, FOCUS_CHARACTER = 1;

export class Player implements System {
  readonly name = "player";
  focus = FOCUS_SHIP;
  /** game coordinates, z up */
  pos: [number, number, number] = [0, 0, 0];

  bindings(): Record<string, Impl> {
    return {
      "player.GetFocus": () => [this.focus],
      "player.GetPos": () => this.pos.map(Math.fround),
      "player.SetFocusShip": () => { this.focus = FOCUS_SHIP; return []; },
      "player.SetFocusCharacter": () => { this.focus = FOCUS_CHARACTER; return []; },
    };
  }

  reset(): void { this.focus = FOCUS_SHIP; }
}
