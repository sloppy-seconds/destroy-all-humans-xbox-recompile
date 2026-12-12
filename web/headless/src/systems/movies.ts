// Full-screen movies (`movie`): FullScreen (0x122AB0), IsPlaying (0x122910), Stop
// (0x122B00). Read from the code (readable C: src/readable/movie.c) and the game's Lua
// trace of the start-up (tools/routes/farm_from_title.txt):
//
// * The player state is two globals: a mode (0x2867F8; FullScreen sets 2) and flags
//   (0x2867F4; bit 0 set when one starts, bit 1 cleared by Stop).
// * FullScreen(path) answers true when a movie is already playing; otherwise it opens
//   the file (0x123180) and answers whether that worked. Here: whether the disc has it.
// * IsPlaying asks the current player. While a full-screen movie plays the game's loop
//   runs once per movie frame: in the trace the scripts polled it true exactly as many
//   times as the movie has frames (300 of 300), then false. So here a movie plays for
//   its frame count in engine frames, the frame it starts on included.
// * Stop ends it; the scripts call it when the pad skips (the trace's first movie
//   stopped two frames after START).
import { str, type Host, type Impl, type System } from "../system.ts";
import { lbool } from "../vm.ts";

export class Movies implements System {
  readonly name = "movie";
  playing: { path: string; frames: number; started: number } | undefined;
  private readonly host: Host;
  /** a movie's frame count by the path the scripts give, or undefined when the disc does not have it */
  framesOf: ((path: string) => number | undefined) | undefined;
  constructor(host: Host) { this.host = host; }

  isPlaying(): boolean {
    const p = this.playing;
    return !!p && this.host.frame - p.started < p.frames;
  }

  bindings(): Record<string, Impl> {
    return {
      "movie.FullScreen": (a) => {
        if (this.isPlaying()) return [lbool(true)];
        const path = str(a[0]) ?? "";
        const frames = this.framesOf?.(path);
        if (frames === undefined) return [lbool(false)];
        this.playing = { path, frames, started: this.host.frame };
        return [lbool(true)];
      },
      "movie.IsPlaying": () => [lbool(this.isPlaying())],
      "movie.Stop": () => { this.playing = undefined; return []; },
    };
  }

  reset(): void { /* the player is engine-side: it outlives a group switch */ }
}

/** A Bink 1 file's frame count, from its header ("BIK", revision, size, frame count). */
export function binkFrameCount(header: Uint8Array): number | undefined {
  if (header.length < 12 || header[0] !== 0x42 || header[1] !== 0x49 || header[2] !== 0x4B) return undefined;
  return new DataView(header.buffer, header.byteOffset, 12).getUint32(8, true);
}
