// Cinematics (`cin`): Load (0x112C90), IsReadyToPlay (0x1129F0), Play (0x112A60),
// IsPlaying (0x112AC0), Stop (0x112B30). This engine plays nothing; it keeps the
// state the scripts read and calls back into the handler table they pass.
//
// * Load(name, handler) starts streaming and answers true: the scripts then show the
//   cinematic's screen and poll readiness from its input object's Process (in the
//   game the focus moves to that object right after the title card; with false here
//   it never did). In both traced farm runs IsReadyToPlay
//   answered false 98 frames after Load and true 101 frames after it, so here a
//   cinematic is ready 100 frames after its Load.
// * Play(name, handler) starts it. In both runs the route released A 63 frames into
//   the opening cinematic and Stop followed one frame later: the scripts' own skip
//   handling calls Stop. The engine then calls the handler's Finished(name) from the
//   cinematic update (0x111FF5, the same frame, after the input objects). Unskipped,
//   this engine ends it at its record's length (web/assets/src/cinematic.ts, +0x30;
//   that the game calls Finished then is assumed, not traced), or after
//   FALLBACK_SECONDS when the length is not known, by calling the handler's
//   Finished(name) (the handler's callbacks: FadeIn, FadeOut, Finished, SetSubtitle).
import { str, type Host, type Impl, type System } from "../system.ts";
import type { Value } from "../vm.ts";
import { isFunc, isTable, lbool } from "../vm.ts";

export const READY_FRAMES = 100;
export const FALLBACK_SECONDS = 30;

export class Cinematics implements System {
  readonly name = "cin";
  private readonly loads = new Map<string, number>();     // name -> frame of Load
  playing: { name: string; handler: Value; started: number } | undefined;
  /** stopped or ended this frame: Finished is called from the update */
  private finishing: { name: string; handler: Value }[] = [];
  private readonly host: Host;
  /** a cinematic's length in seconds, when the level data is at hand */
  lengthOf: ((name: string) => number | undefined) | undefined;
  constructor(host: Host) { this.host = host; }

  bindings(): Record<string, Impl> {
    const name = (a: Value[]) => (str(a[0]) ?? "").toLowerCase();
    const ready = (n: string) => {
      const at = this.loads.get(n);
      return at !== undefined && this.host.frame - at >= READY_FRAMES;
    };
    return {
      "cin.Load": (a) => {
        const n = name(a);
        if (!this.loads.has(n)) this.loads.set(n, this.host.frame);
        return [lbool(true)];
      },
      "cin.IsReadyToPlay": (a) => [lbool(ready(name(a)))],
      "cin.Play": (a) => {
        this.playing = { name: name(a), handler: a[1], started: this.host.time };
        return [];
      },
      "cin.IsPlaying": (a) => [lbool(this.playing?.name === name(a))],
      "cin.Stop": (a) => {
        const p = this.playing;
        if (p && p.name === name(a)) { this.playing = undefined; this.finishing.push(p); }
        this.loads.delete(name(a));
        return [];
      },
    };
  }

  tick(): void {
    const p = this.playing;
    if (p && this.host.time - p.started >= (this.lengthOf?.(p.name) ?? FALLBACK_SECONDS)) { this.playing = undefined; this.finishing.push(p); }
    const done = this.finishing;
    this.finishing = [];
    for (const d of done) {
      if (!isTable(d.handler)) continue;
      const f = this.host.vm.get(d.handler, "Finished");
      if (isFunc(f)) this.host.callLua(f, [d.name], 0, "cin Finished");
    }
  }

  reset(): void { this.loads.clear(); this.playing = undefined; this.finishing = []; }
}
