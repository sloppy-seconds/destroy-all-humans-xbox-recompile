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
// * SetJetPackEnable (0x47A92D5E, 0x084102) writes the character's (+0x38) byte
//   +0x360: 1 when its argument is not nil, else 0. The argument is the first after
//   an optional object handle (the dispatcher's argument base). GetJetPackEnable
//   (0x0B8E1978, 0x083B8D) pushes that byte as a boolean (1 or nil). The character's
//   constructor (0x07F490) sets it to 1. The one reader (0x05501E, the jump button's
//   handler) lets the jetpack start only while it is set.
import type { Impl, System } from "../system.ts";
import { type Value, lbool, truthy } from "../vm.ts";
import { Health } from "../health.ts";

export const FOCUS_SHIP = 0, FOCUS_CHARACTER = 1;

export class Player implements System {
  readonly name = "player";
  focus = FOCUS_SHIP;
  /** game coordinates, z up */
  pos: [number, number, number] = [0, 0, 0];
  /** the character's +0x360: may the jetpack start */
  jetPackEnable = true;
  /** the character's health (src/health.ts), built from its type record on entering a
   *  group; null without one. The owner's Body updates it */
  health: Health | null = null;

  bindings(): Record<string, Impl> {
    return {
      "player.GetFocus": () => [this.focus],
      "player.GetPos": () => this.pos.map(Math.fround),
      "player.SetFocusShip": () => { this.focus = FOCUS_SHIP; return []; },
      "player.SetFocusCharacter": () => { this.focus = FOCUS_CHARACTER; return []; },
      "player.SetJetPackEnable": (a) => { this.jetPackEnable = truthy(afterHandle(a)[0]); return []; },
      "player.GetJetPackEnable": () => [lbool(this.jetPackEnable)],
      // component 0x0496B0: the damage component's vtable +8 (health) and its fraction
      "playerCharacter.GetHealth": () => [Math.fround(this.character().value)],
      "playerCharacter.GetHealthFrac": () => [Math.fround(this.character().frac)],
      // the dispatcher acts on the player's character whatever is passed; a leading
      // reference is skipped. The fraction is clamped (0x106A80).
      "playerCharacter.SetHealth": (a) => { const f = afterHandle(a)[0]; this.character().setFraction(typeof f === "number" ? f : 0); return []; },
    };
  }

  /** what the dispatcher answers with no character is not read: an error here */
  private character(): Health {
    if (!this.health) throw new Error("playerCharacter: no character (its type record was not given)");
    return this.health;
  }

  reset(): void { this.focus = FOCUS_SHIP; this.jetPackEnable = true; this.health = null; }
}

/** the arguments after an optional leading object handle (userdata) */
const afterHandle = (a: Value[]): Value[] =>
  typeof a[0] === "object" && a[0] !== null && a[0].kind === "userdata" ? a.slice(1) : a;
