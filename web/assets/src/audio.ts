// The audio group (blocks/audio/e): named cues, the sounds they choose between, and the
// sounds' wave data, Xbox ADPCM.
//
// Entry types, all in the audio group:
//   T_CUE   (0x1520E7AF) a cue, named by the CRC of the name the scripts and the
//           cinematics pass: +0x04 a pointer to its list of sounds (at +0x10),
//           +0x0A a volume percentage (100 in most), +0x0B the count of sounds << 2
//           | how one is picked (0 at random, 1 in order, 2 without repeats, 3 the
//           first: 0x0D17F0; web/headless/src/pick.ts), +0x00 and +0x0C the pick's
//           state at run time.
//   T_SOUND (0xDCC321D2) a sound: +0x04 an i16 gain in hundredths of a dB (-300 is
//           -3 dB; as the XDK's DirectSound volumes count), +0x06 the sample rate,
//           +0x14 the channel count, +0x20 its wave's name CRC, +0x28 the wave's length.
//           The rest is not read.
//   T_WAVE  (0x270248B1) the samples: the small ones in the resident package's block 0,
//           the long ones each a block of their own in soundstr.pkg, stored raw.
//
// Xbox ADPCM is IMA ADPCM in 36-byte blocks per channel: a 4-byte header (i16 first
// sample, u8 step index, u8 unused), then 32 bytes of 4-bit codes, low nibble first;
// 65 samples a block. With two channels the headers come first, then each channel's
// codes alternate in 4-byte runs.

import type { Group } from "./group.ts";
import type { Entry } from "./dir.ts";
import type { Pointers } from "./reloc.ts";

export const T_CUE = 0x1520e7af;
export const T_SOUND = 0xdcc321d2;
export const T_WAVE = 0x270248b1;

export interface Sound {
  readonly name: number;
  readonly rate: number;
  readonly channels: number;
  /** linear gain from the sound's hundredths of a dB */
  readonly gain: number;
  readonly wave: number;
  readonly length: number;
}
export interface Cue {
  readonly name: number;
  readonly volume: number;
  readonly sounds: Sound[];
  /** how a sound is picked: 0 at random, 1 in order, 2 without repeats, 3 the first */
  readonly mode: number;
}

const view = (g: Group, b: number) => { const x = g.block(b); return new DataView(x.buffer, x.byteOffset, x.byteLength); };

export function readSound(g: Group, e: Entry): Sound {
  const v = view(g, e.block), o = e.offset;
  return {
    name: e.name >>> 0,
    rate: v.getUint16(o + 6, true),
    channels: Math.max(1, Math.min(2, v.getUint32(o + 0x14, true))),
    gain: 10 ** (v.getInt16(o + 4, true) / 2000),
    wave: v.getUint32(o + 0x20, true) >>> 0,
    length: v.getUint32(o + 0x28, true),
  };
}

/** every cue by name */
export function readCues(g: Group, p: Pointers): Map<number, Cue> {
  const at = new Map<string, Entry>();
  for (const e of g.dir.entries) if (e.type >>> 0 === T_SOUND) at.set(`${e.block}:${e.offset}`, e);
  const out = new Map<number, Cue>();
  for (const e of g.dir.entries) {
    if (e.type >>> 0 !== T_CUE) continue;
    const v = view(g, e.block);
    const n = v.getUint8(e.offset + 0x0b) >> 2;
    const list = p.at(e.block, e.offset + 4);
    const sounds: Sound[] = [];
    if (list) for (let i = 0; i < n; i++) {
      const s = p.at(list.block, list.offset + 4 * i);
      const se = s && at.get(`${s.block}:${s.offset}`);
      if (se) sounds.push(readSound(g, se));
    }
    out.set(e.name >>> 0, { name: e.name >>> 0, volume: v.getUint8(e.offset + 0x0a) / 100, sounds, mode: v.getUint8(e.offset + 0x0b) & 3 });
  }
  return out;
}

const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
  73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
  598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
  3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
  18500, 20350, 22385, 24623, 27086, 29794, 32767];
const INDEX = [-1, -1, -1, -1, 2, 4, 6, 8];

/** Xbox ADPCM to one Float32Array per channel */
export function decodeXboxAdpcm(data: Uint8Array, channels: number): Float32Array[] {
  const blk = 36 * channels, nb = Math.floor(data.length / blk);
  const out = Array.from({ length: channels }, () => new Float32Array(nb * 65));
  const dv = new DataView(data.buffer, data.byteOffset, data.byteLength);
  for (let b = 0; b < nb; b++) {
    const base = b * blk;
    for (let c = 0; c < channels; c++) {
      const o = out[c];
      let pred = dv.getInt16(base + 4 * c, true), idx = Math.min(88, data[base + 4 * c + 2]);
      let w = b * 65;
      o[w++] = pred / 32768;
      for (let run = 0; run < 8; run++) {
        const ro = base + 4 * channels + (run * channels + c) * 4;
        for (let k = 0; k < 8; k++) {
          const code = (data[ro + (k >> 1)] >> ((k & 1) * 4)) & 15;
          const step = STEP[idx];
          let d = step >> 3;
          if (code & 1) d += step >> 2;
          if (code & 2) d += step >> 1;
          if (code & 4) d += step;
          pred = code & 8 ? Math.max(-32768, pred - d) : Math.min(32767, pred + d);
          idx = Math.max(0, Math.min(88, idx + INDEX[code & 7]));
          o[w++] = pred / 32768;
        }
      }
    }
  }
  return out;
}
