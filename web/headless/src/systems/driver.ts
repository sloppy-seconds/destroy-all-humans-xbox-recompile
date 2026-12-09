// The part of `driver` the boot sequence needs (docs/lua-boot-order.md). Component
// 0x0DCF20 (the app's group slots) and 0x0DDA20 (CreateMode, platform queries).
//
// * Load(name) (0xCCB3995F): if no group is pending, picks a free slot and starts
//   loading the group (0x0DB0F0); returns true, or nil when one is already pending.
//   Loading is instant here.
// * LoadAudioBlock(): the same for the audio group (slot 1, 0x0DB3F0).
// * ReadyToSwitch(): a pending group has finished loading (slot state 0x16).
// * Switch(): marks the switch; the frame loop carries it out next frame
//   (0x0DB450: message 0xA4FF6B0C, then 0x4BED1273 -> 0x0DC160).
// * CreateMode(name) (0xD656A60D): app vtable +0x28 (0x05A2A0) builds the game object
//   only for the name whose CRC is 0x23B429B1, which registers the gameplay bindings.
// * SetProcessFunc(f): the current group's per-frame function (+0xBFC), called with no
//   arguments every frame (0x0DB9C0).
// * GetPlatform: the constant "Xbox"; GetBuildType: the constant "release";
//   GetLanguageName: the language's name from the table at 0x250B2C.
import type { Value } from "../vm.ts";
import { isFunc, lbool } from "../vm.ts";
import { stringCrc } from "../crc.ts";
import { str, type Impl, type System } from "../system.ts";

export const GAME_MODE_CRC = 0x23b429b1;
export const LANGUAGES = ["English", "Japanese", "German", "French", "Spanish", "Italian", "Korean", "Chinese", "Portuguese"];

export interface DriverHooks {
  /** the group a Load argument names, or undefined if there is no such group */
  resolveGroup(arg: string): string | undefined;
  /** build the game object: register the gameplay bindings into the current state */
  createGameMode(): void;
}

export class Driver implements System {
  readonly name = "driver";
  pending: string | undefined;
  switchRequested = false;
  loadFailed = false;
  processFunc: Value;
  gameMode = false;
  residentAudio = false;
  language = "English";
  private readonly hooks: DriverHooks;
  constructor(hooks: DriverHooks) { this.hooks = hooks; }

  bindings(): Record<string, Impl> {
    return {
      "driver.Load": (a) => {
        if (this.pending !== undefined) return [lbool(false)];
        const g = this.hooks.resolveGroup(str(a[0]) ?? "");
        if (g === undefined) { this.loadFailed = true; return [lbool(false)]; }
        this.pending = g; this.loadFailed = false;
        return [lbool(true)];
      },
      // LoadAudioBlock (0xD4F158F4 -> 0x0DB3F0): the audio group "blocks\\audio\\<c>" (0x0DB3C0)
      // becomes the pending group, like Load
      "driver.LoadAudioBlock": () => {
        if (this.pending !== undefined) return [lbool(false)];
        const g = this.hooks.resolveGroup("audio/" + this.language[0]);
        if (g === undefined) { this.loadFailed = true; return [lbool(false)]; }
        this.pending = g; this.loadFailed = false;
        return [lbool(true)];
      },
      // resident audio: loading is instant here, so End reports done once Start ran
      // (their components, 0x0DCF20 cases 0x4FDD77DB / 0xC71073E2, were not read further)
      "driver.StartLoadResidentAudio": () => { this.residentAudio = true; return []; },
      "driver.EndLoadResidentAudio": () => [lbool(this.residentAudio)],
      "driver.ReadyToSwitch": () => [lbool(this.pending !== undefined)],
      "driver.LoadFailed": () => [lbool(this.loadFailed)],
      "driver.Switch": () => { if (this.pending !== undefined) this.switchRequested = true; return []; },
      "driver.CreateMode": (a) => {
        const n = str(a[0]);
        if (n !== undefined && stringCrc(n) === GAME_MODE_CRC) { this.gameMode = true; this.hooks.createGameMode(); }
        return [];
      },
      "driver.SetProcessFunc": (a) => { this.processFunc = isFunc(a[0]) ? a[0] : undefined; return []; },
      "driver.GetPlatform": () => ["Xbox"],
      "driver.GetBuildType": () => ["release"],
      "driver.GetLanguageName": () => [this.language],
    };
  }

  /** a new group became current: its state starts without a process function */
  reset(): void { this.processFunc = undefined; this.gameMode = false; }
}
