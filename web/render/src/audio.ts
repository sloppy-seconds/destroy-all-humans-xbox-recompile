// The game's sounds, from the player's disc: the audio group's cues (web/assets/src/
// audio.ts), played through Web Audio. The group's directory and its two small packages
// are read whole; the long sounds, each a raw block of the 480 MB soundstr.pkg, are read
// a block at a time by byte range.
//
// What plays them is the viewer's (src/main.ts): the cinematics' sound events and the
// level scripts' sound calls. Not done: positions (every sound plays as if unattached),
// the sound categories' pause/volume masks, the music's state machine.

import { Group } from "../../assets/src/group.ts";
import { Pointers } from "../../assets/src/reloc.ts";
import { readCues, decodeXboxAdpcm, T_WAVE, type Cue, type Sound } from "../../assets/src/audio.ts";
import type { Entry } from "../../assets/src/dir.ts";
import type { Disc } from "./disc.ts";
import { GameRng, cuePick, type Played } from "../../headless/src/pick.ts";

const BASE = "blocks/audio/e/";

export interface Playing {
  stop(): void;
  readonly done: Promise<void>;
}

export class GameAudio {
  readonly ctx = new AudioContext();
  readonly out = this.ctx.createGain();
  private readonly buffers = new Map<number, Promise<AudioBuffer | null>>();
  private readonly playing = new Set<Playing>();
  /** each cue's pick state (the game's +0x00 and +0x0C), and the generator */
  private readonly picks = new Map<number, Played>();
  private readonly rng = new GameRng();
  /** sounds started, and cues asked for that could not play (unknown, unreadable) */
  readonly stats = { started: 0, failed: 0 };

  private readonly disc: Disc;
  private readonly g: Group;
  readonly cues: ReadonlyMap<number, Cue>;
  private readonly waves: ReadonlyMap<number, Entry>;

  private constructor(disc: Disc, g: Group, cues: ReadonlyMap<number, Cue>, waves: ReadonlyMap<number, Entry>) {
    this.disc = disc; this.g = g; this.cues = cues; this.waves = waves;
    this.out.gain.value = 0.8;
    this.out.connect(this.ctx.destination);
    // browsers start an AudioContext suspended until the page is used
    const wake = () => { if (this.ctx.state === "suspended") void this.ctx.resume(); };
    addEventListener("keydown", wake);
    addEventListener("pointerdown", wake);
  }

  static async open(disc: Disc): Promise<GameAudio | null> {
    try {
      const dirBytes = await disc.read(BASE + "e.dir");
      const pk = new Map<string, Uint8Array>();
      for (const n of ["resident", "discard"]) pk.set(n, await disc.read(BASE + n + ".pkg"));
      const g = new Group(dirBytes, pk);
      const waves = new Map<number, Entry>();
      for (const e of g.dir.entries) if (e.type >>> 0 === T_WAVE) waves.set(e.name >>> 0, e);
      return new GameAudio(disc, g, readCues(g, new Pointers(g)), waves);
    } catch {
      return null;
    }
  }

  /** a sound's samples, decoded once */
  private buffer(s: Sound): Promise<AudioBuffer | null> {
    let b = this.buffers.get(s.wave);
    if (b) return b;
    b = (async () => {
      const w = this.waves.get(s.wave);
      if (!w) return null;
      const blk = this.g.dir.blocks[w.block];
      const raw = this.g.dir.packages[blk.pkg] === "soundstr"
        ? await this.disc.range(BASE + "soundstr.pkg", blk.offset + w.offset, w.size)
        : this.g.bytes(w);
      const pcm = decodeXboxAdpcm(raw, s.channels);
      if (!pcm[0].length) return null;
      const ab = this.ctx.createBuffer(pcm.length, pcm[0].length, s.rate);
      pcm.forEach((ch, i) => ab.copyToChannel(ch as Float32Array<ArrayBuffer>, i));
      return ab;
    })().catch(() => null);
    this.buffers.set(s.wave, b);
    return b;
  }

  /** Start the cue named by `crc`: one of its sounds, picked by the cue's mode as the
   *  game picks (headless/src/pick.ts). Null when the cue is unknown. */
  play(crc: number, opts: { loop?: boolean; volume?: number } = {}): Playing | null {
    const cue = this.cues.get(crc >>> 0);
    if (!cue || !cue.sounds.length) { this.stats.failed++; return null; }
    let st = this.picks.get(cue.name);
    if (!st) { st = { played: 0, last: 0 }; this.picks.set(cue.name, st); }
    const s = cue.sounds[Math.min(cue.sounds.length - 1, cuePick(st, cue.sounds.length, cue.mode, this.rng))];
    let src: AudioBufferSourceNode | null = null, stopped = false, finish!: () => void;
    const done = new Promise<void>((r) => { finish = r; });
    const p: Playing = {
      stop: () => { stopped = true; try { src?.stop(); } catch { /* not started */ } finish(); },
      done,
    };
    this.playing.add(p);
    void done.then(() => this.playing.delete(p));
    void this.buffer(s).then((ab) => {
      if (!ab) this.stats.failed++;
      if (stopped || !ab) { finish(); return; }
      this.stats.started++;
      const gain = this.ctx.createGain();
      gain.gain.value = s.gain * cue.volume * (opts.volume ?? 1);
      src = this.ctx.createBufferSource();
      src.buffer = ab;
      src.loop = !!opts.loop;
      src.connect(gain).connect(this.out);
      src.onended = () => finish();
      src.start();
    });
    return p;
  }

  stopAll(): void {
    for (const p of [...this.playing]) p.stop();
  }
}
