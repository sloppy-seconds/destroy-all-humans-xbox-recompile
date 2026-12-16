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
// * SetMoveState (0x379016DA, the dispatcher at 0x083A50) and GetMoveState
//   (0x5725AAA2): the character's move state, one of the scripts' MoveState values
//   (common_movement.lua). SetMoveState does not move the character itself: it reaches
//   the movement object (the character's +0x88, vtable 0x229A50) as a request, and for
//   TAKEOFF (150) that is `movement_jump_request` in src/readable/movement.c, which
//   asks the movement state machine for the jump state. So the observable effect here
//   is the state plus a jump request the owner consumes; the motion itself is row 20 of
//   docs/mind-read-fidelity-plan.md and is not the game's code yet.
// * Move (0x3381FB36, 0x083EC0): the per-frame movement request the scripts make from
//   `siteMovement.Update()` — turn, strafe, forward, up, and two more, all read through
//   the GUI port (`gui.input.GetAccess("Game")`, nil while a menu or the alien mode
//   holds it, in which case the scripts pass all zeros). This engine stores them for
//   its owner; the game hands them to the character's movement.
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

/** The scripts' MoveState table (common_movement.lua), as the bindings pass it. */
export const MoveState = {
  UNKNOWN: 0, RESET: 1, FREE_LOOK: 10, IDLE: 20, MOVE: 30, DEATH: 130, HITBYCAR: 140,
  TAKEOFF: 150, SHIP_LANDED_IDLE: 600, SHIP_HOVER_TO_LAND: 850, SCRIPT_CONTROL: 3000,
} as const;

/** `player.Move`'s first four arguments, stored as the scripts pass them. They are
 * positional and mean different things per mode (`site_movement.lua`): the character
 * sends `(left X, 0, left Y, jump)`, the ship sends `(right X / 1.2, left X, left Y, 0)`.
 * So `turn` is the ship's name for slot 1 — a yaw rate there, the character's lateral axis
 * here — and `strafe` is always 0 for the character. Args 6 and 7 are dropped by the
 * binding (`0x083EC0` reads four). */
export interface MoveRequest { turn: number; strafe: number; forward: number; up: number }

/** `firePressAbility`'s index (cfgInput.cortexIndex/brainIndex/hypnoIndex/PKIndex,
 * site_globalsettings.lua) to the input object the alien HUD mode focuses. Index 0 is
 * traced in the game (A under LT focuses `cortex`); the rest follow the script's own
 * names — `fireAbilityBrain` is `gui_site_input_main_alien_brainextractor.lua`, and so
 * on — and are not separately traced. */
const ABILITY_BY_INDEX: Record<number, string> = {
  0: "cortex", 1: "brainextractor", 2: "hypno", 3: "mattermove",
};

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
  /** the character's move state, as SetMoveState last set it (MoveState.*) */
  moveState: number = MoveState.UNKNOWN;
  /** the last `player.Move` request; zeros until the scripts make one, which is what
   *  they pass when the player has no control (a menu, the alien mode). Cleared at the
   *  start of every frame, so a frame with no `player.Move` means no control. */
  move: MoveRequest = { turn: 0, strafe: 0, forward: 0, up: 0 };
  /** whether the scripts called `player.Move` this frame - the observable moment the
   *  native engine grants control, which is when it activates the HUD::Main input
   *  object (the page's engine has no native GUI activator of its own). */
  moveRequested = false;
  /** bumped by SetMoveState(TAKEOFF): the game's jump request (the movement object's
   *  vtable +0x9C, src/readable/movement.c). The owner consumes it, each frame, and
   *  clears it; it is never read as a button. */
  jumpRequests = 0;
  /** the ability the weapon controller currently holds up, by the name its input object
   *  has under `gui.i.main.alien` (`abilityselector`, `cortex`, …); undefined when none
   *  is up. The game keeps this as the input object at `[[player+0x30]+0x138]+0x58` and
   *  the alien HUD mode takes its focus from it (0x063000, vtable 0x22ACD0 +0x14), which
   *  is what makes A fire an ability instead of jumping while LT is held. */
  raisedAbility: string | undefined;

  /** `player.SendWeaponEvent` (0x083A50 / crc 0xB08F9B4D). The scripts send these from
   *  `gui.i.main.alien`: LT press/release as Slot1FirePress/Slot1FireRelease, and each
   *  ability button as firePressAbility with the index from cfgInput. */
  weaponEvent(name: string | undefined, index: number | undefined): void {
    if (name === "Slot1FirePress") this.raisedAbility = "abilityselector";
    else if (name === "Slot1FireRelease") this.raisedAbility = undefined;
    else if (name === "firePressAbility") {
      const n = ABILITY_BY_INDEX[index ?? -1];
      if (n) this.raisedAbility = n;
    }
  }

  bindings(): Record<string, Impl> {
    return {
      "player.GetFocus": () => [this.focus],
      "player.GetPos": () => this.pos.map(Math.fround),
      "player.SetFocusShip": () => { this.focus = FOCUS_SHIP; return []; },
      "player.SetFocusCharacter": () => { this.focus = FOCUS_CHARACTER; return []; },
      "player.SetJetPackEnable": (a) => { this.jetPackEnable = truthy(afterHandle(a)[0]); return []; },
      "player.GetJetPackEnable": () => [lbool(this.jetPackEnable)],
      "player.GetMoveState": () => [this.moveState],
      "player.SetMoveState": (a) => {
        const s = num(afterHandle(a)[0]);
        this.moveState = s;
        if (s === MoveState.TAKEOFF) this.jumpRequests++;
        return [];
      },
      // turn, strafe, forward, up, and two the character's movement does not use here
      "player.Move": (a) => {
        const v = afterHandle(a).map(num);
        this.move = { turn: v[0] ?? 0, strafe: v[1] ?? 0, forward: v[2] ?? 0, up: v[3] ?? 0 };
        this.moveRequested = true;
        return [];
      },
      "player.SendWeaponEvent": (a) => {
        const v = afterHandle(a);
        this.weaponEvent(str(v[0]), num(v[1]));
        return [];
      },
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

  /** the scripts refill the movement request every frame; a frame without one is no
   *  control at all, not the last frame's request */
  beginFrame(): void { this.move = { turn: 0, strafe: 0, forward: 0, up: 0 }; this.moveRequested = false; }

  reset(): void {
    this.focus = FOCUS_SHIP; this.jetPackEnable = true; this.health = null;
    this.moveState = MoveState.UNKNOWN; this.jumpRequests = 0; this.raisedAbility = undefined;
    this.move = { turn: 0, strafe: 0, forward: 0, up: 0 };
  }
}

/** a Lua number, or 0 for anything else (the bindings read integers and floats) */
const num = (v: Value): number => (typeof v === "number" ? v : 0);
const str = (v: Value): string | undefined => (typeof v === "string" ? v : undefined);

/** the arguments after an optional leading object handle (userdata) */
const afterHandle = (a: Value[]): Value[] =>
  typeof a[0] === "object" && a[0] !== null && a[0].kind === "userdata" ? a.slice(1) : a;
